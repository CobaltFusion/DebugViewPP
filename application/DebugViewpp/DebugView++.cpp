// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#include "MainFrame.h"

#include "CobaltFusion/StringUtil.h"
#include "CobaltFusion/scope_guard.h"
#include "CobaltFusion/hstream.h"
#include "CobaltFusion/fusionassert.h"
#include "DebugViewppLib/DBWinWriter.h"
#include "Win32/Com.h"
#include <dwmapi.h>

#include "atleverything.h"

#include <filesystem>
#include <cstdlib> // for std::getenv

// #define ENABLE_CRASHPAD
#ifdef ENABLE_CRASHPAD
#include "crashpad.h"
#endif

CAppModule _Module;

namespace fusion {
namespace debugviewpp {

class CAppModuleInitialization
{
public:
    CAppModuleInitialization(CAppModule& module, HINSTANCE hInstance) :
        m_module(module)
    {
        HRESULT hr = m_module.Init(nullptr, hInstance);
        if (FAILED(hr))
        {
            Win32::ThrowWin32Error(hr, "CAppModule::Init");
        }
    }

    ~CAppModuleInitialization()
    {
        m_module.Term();
    }

private:
    CAppModule& m_module;
};

class MessageLoop
{
public:
    explicit MessageLoop(CAppModule& module) :
        m_module(module)
    {
        module.AddMessageLoop(&m_loop);
    }

    ~MessageLoop()
    {
        m_module.RemoveMessageLoop();
    }

    int Run()
    {
        return m_loop.Run();
    }

private:
    CAppModule& m_module;
    CMessageLoop m_loop;
};

int ForwardMessagesFromPipe(HANDLE hPipe)
{
    DBWinWriter dbwin;
    DWORD pid = Win32::GetParentProcessId();

    hstream pipe(hPipe);
    std::string line;
    while (std::getline(pipe, line))
    {
        line += "\n";
        dbwin.Write(pid, line);
    }

    return 0;
}

class DebugConsole
{
public:
    DebugConsole()
    {
        ::AllocConsole();
        ::freopen_s(&standardOut, "CONOUT$", "wb", stdout);
        std::cout.clear();
    }

    ~DebugConsole()
    {
        fclose(standardOut);
        fclose(stdout);
        FreeConsole();
    }

private:
    FILE* standardOut = nullptr;
};

int Main(HINSTANCE hInstance, HINSTANCE /*hPrevInstance*/, LPWSTR /*lpstrCmdLine*/, int cmdShow)
{
    // Named mutex survives for the process lifetime (released by Windows on exit);
    // a second launch sees ERROR_ALREADY_EXISTS and just activates the first one.
    HANDLE hSingleInstanceMutex = ::CreateMutexW(nullptr, FALSE, kSingleInstanceMutexName);
    if ((hSingleInstanceMutex != nullptr) && (::GetLastError() == ERROR_ALREADY_EXISTS))
    {
        // The running instance calls SetForegroundWindow on itself from OnActivateInstance,
        // but Windows only honors that from the process that currently holds (or last
        // received input for) the foreground — which is this newly-launched process, not
        // the existing one. Without this, the existing window would just flash in the
        // taskbar instead of actually coming to the front.
        ::AllowSetForegroundWindow(ASFW_ANY);
        ::PostMessage(HWND_BROADCAST, GetActivateInstanceMessage(), 0, 0);
        ::CloseHandle(hSingleInstanceMutex);
        return 0;
    }

    Win32::SetPrivilege(SE_DEBUG_NAME, true);
    Win32::SetPrivilege(SE_CREATE_GLOBAL_NAME, true);
    Win32::SetPrivilege(SE_LOAD_DRIVER_NAME, true);

    Win32::ComInitialization com;

    // this resolves ATL window thunking problem when Microsoft Layer for Unicode (MSLU) is used
    ::DefWindowProc(nullptr, 0, 0, 0L);

    AtlInitCommonControls(ICC_BAR_CLASSES); // add flags to support other controls

    std::unique_ptr<DebugConsole> debugConsole;
    if (std::getenv("DEBUGVIEWPP_CONSOLE_DEBUG") != nullptr)
    {
        debugConsole = std::make_unique<DebugConsole>();
    }

    CAppModuleInitialization moduleInit(_Module, hInstance);

    HANDLE hStdIn = GetStdHandle(STD_INPUT_HANDLE);
    HANDLE hFile = nullptr;
    HANDLE hPipe = nullptr;
    switch (GetFileType(hStdIn))
    {
    case FILE_TYPE_DISK: hFile = hStdIn; break;
    case FILE_TYPE_PIPE: hPipe = hStdIn; break;
    default: break;
    }

    if ((hPipe != nullptr) && IsDBWinViewerActive())
    {
        return ForwardMessagesFromPipe(hPipe);
    }

    CMainFrame wndMain;
    MessageLoop theLoop(_Module);

    auto args = Win32::GetCommandLineArguments();
    std::wstring fileName;
    std::wstring selectTabName;
    std::chrono::milliseconds delay{0};

    for (size_t i = 1; i < args.size(); ++i)
    {
        if (IEquals(args[i], L"/min"))
        {
            cmdShow = SW_MINIMIZE;
        }
        else if (IEquals(args[i], L"/log"))
        {
            // wndMain.SetLogging();        // todo: implement: FileWriter needs to concurrently access m_logfile, it now causes a crash if DbgMsgSrc -1 is run
            //  this should be replaced by the new streaming-to-disk feature we discussed.
        }
        else if (IContains(args[i], L"/tab:"))
        {
            selectTabName = args[i].substr(5);
        }
        else if (IStartsWith(args[i], L"/delay:"))
        {
            // delay the processes that call OutputDebugString(), in milliseconds
            try
            {
                delay = std::chrono::milliseconds(std::stoll(args[i].substr(7)));
            }
            catch (std::exception&)
            {
                throw std::runtime_error("invalid value for /delay:<milliseconds>");
            }
        }
        else if (args[i][0] != '/')
        {
            if (!fileName.empty())
            {
                throw std::runtime_error("multiple filenames specified on commandline");
            }
            fileName = args[i];
        }
    }

    ThemeOverride loadedOverride = wndMain.LoadThemeOverride();
    ThemeManager::Get().InitializeBeforeMainWindowCreate(loadedOverride);

    if (wndMain.CreateEx() == nullptr)
    {
        Win32::ThrowLastError(L"Main window creation failed!");
    }

    wndMain.SetDelay(delay);
    const int showCmd = cmdShow == SW_SHOWDEFAULT ? wndMain.GetShowCommand() : cmdShow;
    // Show cloaked and force the first paint synchronously: otherwise the erase with the
    // (white) class brushes is visible until the message loop paints (white flash in dark theme).
    BOOL cloaked = TRUE;
    DwmSetWindowAttribute(wndMain, DWMWA_CLOAK, &cloaked, sizeof(cloaked));
    // The first ShowWindow() of a process is overridden by STARTUPINFO.wShowWindow (set when
    // launched from Explorer/a shortcut), which would lose the saved maximized/minimized state.
    // Burn it on a plain show (invisible, cloaked), as the former SW_SHOWNORMAL placement did.
    wndMain.ShowWindow(SW_SHOWNORMAL);
    wndMain.ShowWindow(showCmd);
    wndMain.RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    cloaked = FALSE;
    DwmSetWindowAttribute(wndMain, DWMWA_CLOAK, &cloaked, sizeof(cloaked));

    if (IEndsWith(fileName, ".dbconf"))
    {
        wndMain.LoadConfiguration(fileName);
    }
    else if (!fileName.empty())
    {
        wndMain.Load(fileName, false);
    }
    else if (hFile != nullptr)
    {
        wndMain.Load(hFile);
    }
    else if (hPipe != nullptr)
    {
        wndMain.CapturePipe(hPipe);
    }

    if (!selectTabName.empty())
    {
        wndMain.SetSelectTabByName(selectTabName);
    }

    return theLoop.Run();
}

} // namespace debugviewpp
} // namespace fusion


int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpstrCmdLine, int nCmdShow)
try
{
#ifdef ENABLE_CRASHPAD
    initializeCrashPad();
#endif
    return fusion::debugviewpp::Main(hInstance, hPrevInstance, lpstrCmdLine, nCmdShow);
}
catch (std::exception& ex)
{
    fusion::errormessage(ex.what(), "Debugview++ Error");
    return EXIT_FAILURE;
}
