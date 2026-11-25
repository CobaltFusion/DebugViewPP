// application/DebugViewpp/FileDialogs.h
#pragma once
#include "atleverything.h"
#include <shobjidl.h>
#include <dwmapi.h>
#include <iterator>
#include <cwchar>
#include "ThemeManager.h"
#include <filesystem>
#include <string>
#include <vector>
#include "FileDialogFilter.h"

namespace fusion {
namespace debugviewpp {

// The open and save dialogs of the application: the common item dialogs (IFileDialog), that follow the dark theme of the process,
// instead of the CFileDialog of WTL (GetOpenFileName), that stays light.
struct FileDialogOptions
{
    const wchar_t* title = nullptr;
    const wchar_t* filter = nullptr;           // the OPENFILENAME format: "Name\0*.ext\0...\0\0"
    const wchar_t* defaultExtension = nullptr; // with or without the leading dot
    std::wstring initialPath;                  // a file name, or a path: its folder is where the dialog opens
};

struct FileDialogResult
{
    std::wstring path;      // empty when the dialog was cancelled or could not be shown
    bool keepOpen = false;  // the state of the check box (see keepOpenLabel)
};

// The item dialog shows its light content for a few frames before it follows the dark theme (white flash in the fade-in). While it
// opens, its window is cloaked and without transition, and shown again after a short delay. The hook lives only during Show.
namespace detail {

inline HWND& CloakedDialog()
{
    static HWND hwnd = nullptr;
    return hwnd;
}

// Set when the first dialog was cloaked: the later windows of the same call (overwrite confirmation, message boxes) are light system
// windows and must not be cloaked, nor the file dialog again when it is activated back.
inline bool& CloakSpent()
{
    static bool spent = false;
    return spent;
}

inline void Uncloak()
{
    if (CloakedDialog() != nullptr && ::IsWindow(CloakedDialog()))
    {
        const BOOL cloak = FALSE;
        ::DwmSetWindowAttribute(CloakedDialog(), DWMWA_CLOAK, &cloak, sizeof(cloak));
    }
    CloakedDialog() = nullptr;
}

// A cloaked window still renders: PrintWindow shows when the content (the file list) is dark, i.e. when the shell has applied the theme.
inline bool ContentIsDark(HWND hwnd)
{
    RECT rc;
    ::GetClientRect(hwnd, &rc);
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0)
        return false;
    HDC screen = ::GetDC(nullptr);
    HDC dc = ::CreateCompatibleDC(screen);
    HBITMAP bitmap = ::CreateCompatibleBitmap(screen, w, h);
    HGDIOBJ old = ::SelectObject(dc, bitmap);
    ::PrintWindow(hwnd, dc, PW_CLIENTONLY | 2 /* PW_RENDERFULLCONTENT */);
    int sum = 0;
    int count = 0;
    int bright = 0;
    for (int x = 30; x <= 95; x += 4)
    {
        for (int y = 15; y <= 75; y += 3)
        {
            const COLORREF c = ::GetPixel(dc, w * x / 100, h * y / 100);
            const int luma = (GetRValue(c) + GetGValue(c) + GetBValue(c)) / 3;
            sum += luma;
            bright += luma > 140 ? 1 : 0;
            ++count;
        }
    }
    // the search box (top) and the file name box (bottom) are painted last
    int editSum = 0;
    int editCount = 0;
    for (int x = 20; x <= 70; x += 5)
    {
        for (const int y : {7, 88, 91})
        {
            const COLORREF c = ::GetPixel(dc, w * x / 100, h * y / 100);
            editSum += (GetRValue(c) + GetGValue(c) + GetBValue(c)) / 3;
            ++editCount;
        }
    }
    ::SelectObject(dc, old);
    ::DeleteObject(bitmap);
    ::DeleteDC(dc);
    ::ReleaseDC(nullptr, screen);
    // dark on average, and not the empty dark window of the first frame: the text of the list is there
    return sum / count < 100 && bright >= 3 && editSum / editCount < 110;
}

inline void CALLBACK PollTimer(HWND, UINT, UINT_PTR id, DWORD time)
{
    static DWORD start = 0;
    if (start == 0)
        start = time;
    // 3 s at most: never leave a dialog invisible
    if (CloakedDialog() == nullptr || !::IsWindow(CloakedDialog()) || time - start > 3000 || ContentIsDark(CloakedDialog()))
    {
        ::KillTimer(nullptr, id);
        Uncloak();
        start = 0;
    }
}

inline LRESULT CALLBACK DialogCbtProc(int code, WPARAM wParam, LPARAM lParam)
{
    // at the creation the window is not known to DWM yet: it is cloaked when it is activated, before its first frame
    if (code == HCBT_ACTIVATE && CloakedDialog() == nullptr && !CloakSpent())
    {
        const auto hwnd = reinterpret_cast<HWND>(wParam);
        wchar_t className[16] = {};
        ::GetClassNameW(hwnd, className, static_cast<int>(std::size(className)));
        if (wcscmp(className, L"#32770") == 0)
        {
            const BOOL on = TRUE;
            ::DwmSetWindowAttribute(hwnd, DWMWA_CLOAK, &on, sizeof(on));
            ::DwmSetWindowAttribute(hwnd, DWMWA_TRANSITIONS_FORCEDISABLED, &on, sizeof(on));
            CloakedDialog() = hwnd;
            CloakSpent() = true;
            ::SetTimer(nullptr, 0, 30, PollTimer);
        }
    }
    return ::CallNextHookEx(nullptr, code, wParam, lParam);
}

class ScopedDialogHook
{
public:
    ScopedDialogHook() :
        m_hook(ThemeManager::Get().IsDark() ? ::SetWindowsHookExW(WH_CBT, DialogCbtProc, nullptr, ::GetCurrentThreadId()) : nullptr)
    {
        CloakSpent() = false; // one cloak per call, see CloakSpent
    }
    ~ScopedDialogHook()
    {
        if (m_hook != nullptr)
            ::UnhookWindowsHookEx(m_hook);
    }
    ScopedDialogHook(const ScopedDialogHook&) = delete;
    ScopedDialogHook& operator=(const ScopedDialogHook&) = delete;

private:
    HHOOK m_hook;
};

} // namespace detail

// keepOpenLabel: a check box with this label is added to the dialog (open dialog), its state is returned in keepOpen.
inline FileDialogResult ShowFileDialog(bool save, HWND owner, const FileDialogOptions& options, const wchar_t* keepOpenLabel = nullptr)
{
    FileDialogResult result;
    CComPtr<IFileDialog> dialog;
    if (FAILED(dialog.CoCreateInstance(save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog)))
        return result;

    DWORD flags = 0;
    dialog->GetOptions(&flags);
    flags |= FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | (save ? FOS_OVERWRITEPROMPT : FOS_FILEMUSTEXIST);
    dialog->SetOptions(flags);

    if (options.title != nullptr)
        dialog->SetTitle(options.title);

    const auto entries = ParseFilterString(options.filter); // keeps the strings alive during Show
    std::vector<COMDLG_FILTERSPEC> specs;
    specs.reserve(entries.size());
    for (const auto& entry : entries)
        specs.push_back({entry.name.c_str(), entry.pattern.c_str()});
    if (!specs.empty())
    {
        dialog->SetFileTypes(static_cast<UINT>(specs.size()), specs.data());
        dialog->SetFileTypeIndex(1);
    }

    if (options.defaultExtension != nullptr)
        dialog->SetDefaultExtension(options.defaultExtension[0] == L'.' ? options.defaultExtension + 1 : options.defaultExtension);

    if (!options.initialPath.empty())
    {
        const std::filesystem::path initial(options.initialPath);
        std::error_code ec;
        if (initial.has_parent_path() && std::filesystem::is_directory(initial.parent_path(), ec))
        {
            CComPtr<IShellItem> folder;
            if (SUCCEEDED(::SHCreateItemFromParsingName(initial.parent_path().c_str(), nullptr, IID_PPV_ARGS(&folder))))
                dialog->SetFolder(folder);
        }
        if (initial.has_filename())
            dialog->SetFileName(initial.filename().c_str());
    }

    constexpr DWORD keepOpenId = 1000;
    CComQIPtr<IFileDialogCustomize> custom(dialog);
    if (keepOpenLabel != nullptr && custom)
        custom->AddCheckButton(keepOpenId, keepOpenLabel, FALSE);

    detail::ScopedDialogHook hook;
    if (FAILED(dialog->Show(owner))) // also when cancelled (HRESULT_FROM_WIN32(ERROR_CANCELLED))
        return result;

    CComPtr<IShellItem> item;
    if (FAILED(dialog->GetResult(&item)))
        return result;
    PWSTR path = nullptr;
    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
    {
        result.path = path;
        ::CoTaskMemFree(path);
    }
    if (keepOpenLabel != nullptr && custom)
    {
        BOOL checked = FALSE;
        custom->GetCheckButtonState(keepOpenId, &checked);
        result.keepOpen = checked != FALSE;
    }
    return result;
}

inline std::wstring OpenFileName(HWND owner, const FileDialogOptions& options)
{
    return ShowFileDialog(false, owner, options).path;
}

inline std::wstring SaveFileName(HWND owner, const FileDialogOptions& options)
{
    return ShowFileDialog(true, owner, options).path;
}

} // namespace debugviewpp
} // namespace fusion
