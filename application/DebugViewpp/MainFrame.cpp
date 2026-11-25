// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include "version.h"
#include <optional>
#include <iostream>
#include <format>
#include <cstdio>

#include "CobaltFusion/StringUtil.h"

#include "CobaltFusion/AtlWinExt.h"
#include "CobaltFusion/scope_guard.h"
#include "CobaltFusion/stringbuilder.h"
#include "CobaltFusion/dbgstream.h"
#include "CobaltFusion/hstream.h"
#include "CobaltFusion/Math.h"
#include "CobaltFusion/GuiExecutor.h"
#include "CobaltFusion/fusionassert.h"
#include "Win32/Registry.h"
#include "DebugViewppLib/ProcessReader.h"
#include "DebugViewppLib/DbgviewReader.h"
#include "DebugViewppLib/SocketReader.h"
#include "DebugViewppLib/FileReader.h"
#include "DebugViewppLib/FileIO.h"
#include "DebugViewppLib/LogFilter.h"
#include "DebugViewppLib/SessionConfig.h"

#include "resource.h"
#include "RunDlg.h"
#include "HistoryDlg.h"
#include "FilterDlg.h"
#include "SourcesDlg.h"
#include "AboutDlg.h"
#include "FileDialogs.h"
#include "FontPickerDlg.h"
#include "DarkMessageBox.h"
#include "LogView.h"
#include "MainFrame.h"
#include "WhatsNewDlg.h"
#include "ToolbarIconNames.h"
#include "IconSetNameDlg.h"
#include "DebugViewppLib/IconSetImporter.h"
#include <atomic>
#include <thread>
#include <uxtheme.h>
#include <shlobj.h>
#include <knownfolders.h>

namespace fusion {
namespace debugviewpp {

using namespace std::chrono_literals;

namespace {
HMENU FindPopupContaining(HMENU menu, UINT commandId);

struct ResourceData
{
    const char* pData;
    DWORD size;
};

std::optional<ResourceData> GetResourceData(int resourceId)
{
    HRSRC hRes = FindResource(NULL, MAKEINTRESOURCE(resourceId), RT_RCDATA);
    if (!hRes)
    {
        return std::nullopt;
    }

    HGLOBAL hLoadedRes = LoadResource(NULL, hRes);
    if (!hLoadedRes)
    {
        return std::nullopt;
    }

    void* pLockedRes = LockResource(hLoadedRes);
    if (!pLockedRes)
    {
        return std::nullopt;
    }

    return ResourceData{static_cast<const char*>(pLockedRes), SizeofResource(NULL, hRes)};
}

bool FileMatchesData(const std::string& path, const char* pData, DWORD size)
{
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || ec)
    {
        return false;
    }

    const auto fileSize = std::filesystem::file_size(path, ec);
    if (ec || fileSize != size)
    {
        return false;
    }

    std::ifstream file(path, std::ios::binary);
    if (!file)
    {
        return false;
    }

    std::array<char, 4096> buffer = {};
    size_t offset = 0;
    while (offset < size)
    {
        const size_t bytesToRead = std::min(buffer.size(), static_cast<size_t>(size - offset));
        file.read(buffer.data(), static_cast<std::streamsize>(bytesToRead));
        if (file.gcount() != static_cast<std::streamsize>(bytesToRead))
        {
            return false;
        }
        if (std::memcmp(buffer.data(), pData + offset, bytesToRead) != 0)
        {
            return false;
        }
        offset += bytesToRead;
    }

    return true;
}

} // namespace

std::wstring GetPersonalPath()
{
    std::wstring path;
    wchar_t szPath[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPath(nullptr, CSIDL_PERSONAL, nullptr, 0, szPath)))
    {
        path = szPath;
    }
    return path;
}

std::wstring FormatUnits(int n, const std::wstring& unit)
{
    if (n == 0)
    {
        return L"";
    }
    if (n == 1)
    {
        return wstringbuilder() << n << " " << unit;
    }
    return wstringbuilder() << n << " " << unit << "s";
}

std::wstring FormatDuration(double seconds)
{
    int minutes = FloorTo<int>(seconds / 60);
    seconds -= 60.0 * minutes;

    int hours = minutes / 60;
    minutes -= 60 * hours;

    int days = hours / 24;
    hours -= 24 * days;

    if (days > 0)
    {
        return wstringbuilder() << FormatUnits(days, L"day") << L" " << FormatUnits(hours, L"hour");
    }

    if (hours > 0)
    {
        return wstringbuilder() << FormatUnits(hours, L"hour") << L" " << FormatUnits(minutes, L"minute");
    }

    if (minutes > 0)
    {
        return wstringbuilder() << FormatUnits(minutes, L"minute") << L" " << FormatUnits(FloorTo<int>(seconds), L"second");
    }

    static const wchar_t* units[] = {L"s", L"ms", L"\u03BCs", L"ns", nullptr}; // visualstudio is apparently unable to display the “μs” (microseconds) in UTF-8 encoded files
    const wchar_t** unit = units;
    while (*unit != nullptr && seconds > 0 && seconds < 1)
    {
        seconds *= 1e3;
        ++unit;
    }

    return wstringbuilder() << std::fixed << std::setprecision(3) << seconds << L" " << *unit;
}

BEGIN_MSG_MAP2(CMainFrame)
    MSG_WM_CREATE(OnCreate)
    MSG_WM_DPICHANGED(OnDpiChanged)
    MSG_WM_CLOSE(OnClose)
    MSG_WM_QUERYENDSESSION(OnQueryEndSession)
    MSG_WM_ENDSESSION(OnEndSession)
    MSG_WM_TIMER(OnTimer)
    MSG_WM_MOUSEWHEEL(OnMouseWheel)
    MSG_WM_CONTEXTMENU(OnContextMenu)
    MSG_WM_SYSCOMMAND(OnSysCommand)
    MSG_WM_SIZE(OnSize)
    MSG_WM_SHOWWINDOW(OnShowWindow)
    MESSAGE_HANDLER_EX(WM_SYSTEMTRAYICON, OnSystemTrayIcon)
    COMMAND_ID_HANDLER_EX(SC_RESTORE, OnScRestore)
    COMMAND_ID_HANDLER_EX(SC_CLOSE, OnScClose)
    COMMAND_ID_HANDLER_EX(ID_FILE_NEWVIEW, OnFileNewTab)
    COMMAND_ID_HANDLER_EX(ID_FILE_OPEN, OnFileOpen)
    COMMAND_ID_HANDLER_EX(ID_FILE_RUN, OnFileRun)
    COMMAND_ID_HANDLER_EX(ID_FILE_SAVE_LOG, OnFileSaveLog)
    COMMAND_ID_HANDLER_EX(ID_APP_EXIT, OnFileExit)
    COMMAND_ID_HANDLER_EX(ID_FILE_SAVE_VIEW, OnFileSaveView)
    COMMAND_ID_HANDLER_EX(ID_FILE_SAVE_VIEW_SELECTION, OnFileSaveViewSelection)
    COMMAND_ID_HANDLER_EX(ID_FILE_LOAD_CONFIGURATION, OnFileLoadConfiguration)
    COMMAND_ID_HANDLER_EX(ID_FILE_SAVE_CONFIGURATION, OnFileSaveConfiguration)
    COMMAND_ID_HANDLER_EX(ID_LOG_CLEAR, OnLogClear)
    COMMAND_ID_HANDLER_EX(ID_LOG_CROP, OnLogCrop)
    COMMAND_ID_HANDLER_EX(ID_LOG_PAUSE, OnLogPause)
    COMMAND_ID_HANDLER_EX(ID_LOG_DISPLAY_PAUSE, OnLogDisplayPause)
    COMMAND_ID_HANDLER_EX(ID_LOG_GLOBAL, OnLogGlobal)
    COMMAND_ID_HANDLER_EX(ID_LOG_KERNEL, OnLogKernel)
    COMMAND_ID_HANDLER_EX(ID_LOG_KERNEL_VERBOSE, OnLogKernelVerbose)
    COMMAND_ID_HANDLER_EX(ID_LOG_KERNEL_PASSTHROUGH, OnLogKernelPassThrough)
    COMMAND_ID_HANDLER_EX(ID_LOG_HISTORY, OnLogHistory)
    COMMAND_ID_HANDLER_EX(ID_LOG_DEBUGVIEW_AGENT, OnLogDebugviewAgent)
    COMMAND_ID_HANDLER_EX(ID_VIEW_FIND, OnViewFind)
    COMMAND_ID_HANDLER_EX(ID_VIEW_FILTER, OnViewFilter)
    COMMAND_ID_HANDLER_EX(ID_VIEW_CLOSE, OnViewClose)
    COMMAND_ID_HANDLER_EX(ID_VIEW_DUPLICATE, OnViewDuplicate)
    COMMAND_ID_HANDLER_EX(ID_LOG_SOURCES, OnSources)
    COMMAND_ID_HANDLER_EX(ID_OPTIONS_LINKVIEWS, OnLinkViews)
    COMMAND_ID_HANDLER_EX(ID_OPTIONS_AUTONEWLINE, OnAutoNewline)
    COMMAND_ID_HANDLER_EX(ID_OPTIONS_PROCESS_PREFIX, OnProcessPrefix)
    COMMAND_ID_HANDLER_EX(ID_OPTIONS_FONT, OnViewFont)
    COMMAND_ID_HANDLER_EX(ID_OPTIONS_ALWAYSONTOP, OnAlwaysOnTop)
    COMMAND_ID_HANDLER_EX(ID_OPTIONS_HIDE, OnHide)
    COMMAND_ID_HANDLER_EX(ID_APP_ABOUT, OnAppAbout)
    COMMAND_ID_HANDLER_EX(ID_HELP_WHATSNEW, OnHelpWhatsNew)
    NOTIFY_CODE_HANDLER_EX(CTCN_BEGINITEMDRAG, OnBeginTabDrag)
    NOTIFY_CODE_HANDLER_EX(CTCN_SELCHANGING, OnSelChanging)
    NOTIFY_CODE_HANDLER_EX(CTCN_SELCHANGE, OnChangeTab)
    NOTIFY_CODE_HANDLER_EX(CTCN_CLOSE, OnCloseTab)
    NOTIFY_CODE_HANDLER_EX(CTCN_DELETEITEM, OnDeleteTab)
    COMMAND_ID_HANDLER_EX(ID_OPTIONS_THEME_AUTO,  OnOptionsThemeAuto)
    COMMAND_ID_HANDLER_EX(ID_OPTIONS_THEME_DARK,  OnOptionsThemeDark)
    COMMAND_ID_HANDLER_EX(ID_OPTIONS_THEME_LIGHT, OnOptionsThemeLight)
    MESSAGE_HANDLER(WM_INITMENUPOPUP, OnInitMenuPopup)
    COMMAND_ID_HANDLER_EX(ID_ICONSET_DEFAULT, OnIconSetDefault)
    COMMAND_ID_HANDLER_EX(ID_ICONSET_ADD_ARCHIVE, OnIconSetAddArchive)
    MESSAGE_HANDLER(WM_ICONSET_IMPORTED, OnIconSetImported)
    COMMAND_RANGE_HANDLER_EX(ID_ICONSET_FIRST, ID_ICONSET_LAST, OnIconSetRange)
    MSG_WM_DESTROY(OnDestroy)
    MSG_WM_SETTINGCHANGE(OnSettingChange)
    MSG_WM_THEMECHANGED(OnThemeChanged)
    MSG_WM_SYSCOLORCHANGE(OnSysColorChange)
    MSG_WM_ACTIVATEAPP(OnActivateApp)
    MSG_WM_DRAWITEM(OnDrawItem)
    MESSAGE_HANDLER(WM_APP_THEME_REFRESH, OnThemeRefresh)
    MESSAGE_HANDLER(GetActivateInstanceMessage(), OnActivateInstance)

    if (uMsg == EM_REPLACESEL)
    {
        m_logSources.AddMessage(static_cast<DWORD>(wParam), "SendMessage", Str(reinterpret_cast<wchar_t*>(lParam)));
    }

    // forward WM_COMMANDs directly to the active LogView, otherwise TabbedFrame forwards WM_COMMANDs to the Splitter
    // which has FORWARD_NOTIFICATIONS() and sends it back the the CMainFrame causing an infinite loop
    if (uMsg == WM_COMMAND)
    {
        if (GetViewCount() > 0)
        {
            GetView().SendMessage(uMsg, wParam, lParam);
        }
        return TRUE;
    }
    CHAIN_MSG_MAP(TabbedFrame)
    CHAIN_MSG_MAP(CUpdateUI<CMainFrame>)
    REFLECT_NOTIFICATIONS()
END_MSG_MAP()

LOGFONT& GetDefaultLogFont()
{
    static LOGFONT lf;
    [[maybe_unused]] static int initialized = GetObjectW(AtlGetDefaultGuiFont(), sizeof(lf), &lf);
    return lf;
}

CMainFrame::CMainFrame() :
    m_findDlg(*this),
    m_filterBar(*this),
    m_tryGlobal(ShouldAddGlobalDBWinReader()),
    m_logFileName(L"DebugView++.dblog"),
    m_txtFileName(L"Messages.dblog"),
    m_configFileName(L"DebugView++.dbconf"),
    m_initialPrivateBytes(ProcessInfo::GetPrivateBytes()),
    m_logfont(GetDefaultLogFont()),
    m_GuiExecutorClient(std::make_unique<GuiExecutorClient>()),
    m_logSources(*m_GuiExecutorClient)
{
    m_notifyIconData.cbSize = 0;
}

CMainFrame::~CMainFrame()
{
}

void CMainFrame::SetLogging()
{
    m_logWriter = std::make_unique<FileWriter>(L"debugview.dblog", m_logFile);
}

void CMainFrame::OnException()
{
    DarkMessageBox::Show(*this, L"No additional information available", L"Exception occurred", MB_ICONERROR | MB_OK);
}

void CMainFrame::OnException(const std::exception& ex)
{
    DarkMessageBox::Show(*this, WStr(std::string(ex.what())), L"Exception occurred", MB_ICONERROR | MB_OK);
}

BOOL CMainFrame::PreTranslateMessage(MSG* pMsg)
{
    return TabbedFrame::PreTranslateMessage(pMsg);
}

BOOL CMainFrame::OnIdle()
{
    UpdateUI();
    UIUpdateToolBar();
    UIUpdateStatusBar();
    return FALSE;
}

LRESULT CMainFrame::OnCreate(const CREATESTRUCT* /*pCreate*/)
{
    // Repositionner/redimensionner la fenetre AVANT de creer le moindre controle
    // enfant : sinon le ReBar/toolbar/vue sont d'abord disposes selon la taille
    // CW_USEDEFAULT de creation, puis re-disposes une seconde fois lorsque
    // LoadSettings() (plus bas, une fois les enfants crees) appelle
    // SetWindowPlacement — ce second relayout peut etre visible (fenetre/vue qui
    // "saute" a sa position) si le dessin a deja commence a ce moment-la.
    LoadWindowPlacement();

    m_dpi = Win32::GetDpiForWindow(*this);
    m_notifyIconData.cbSize = 0;

    HWND hWndCmdBar = m_cmdBar.Create(*this, rcDefault, nullptr, ATL_SIMPLE_CMDBAR_PANE_STYLE);
    m_cmdBar.AttachMenu(GetMenu());
    m_iconSetMenu = FindPopupContaining(GetMenu(), ID_ICONSET_DEFAULT);
    m_cmdBar.LoadImages(IDR_MAINFRAME);
    m_cmdBar.m_onMenuPopup = [this](HMENU menu) { ApplyMenuIcons(menu); };
    SetMenu(nullptr); // disable second menu bar

    CreateSimpleReBar(ATL_SIMPLE_REBAR_NOBORDER_STYLE);
    CReBarCtrl rebar(m_hWndToolBar);

    AddSimpleReBarBand(hWndCmdBar);

    HWND hWndToolBar =
        CreateSimpleToolBarCtrl(rebar, IDR_MAINFRAME, 0, ATL_SIMPLE_TOOLBAR_PANE_STYLE); // DrMemory: LEAK 1696 direct bytes
    m_hWndMainToolBar = hWndToolBar;
    m_builtinImages = reinterpret_cast<HIMAGELIST>(::SendMessage(hWndToolBar, TB_GETIMAGELIST, 0, 0));
    AddSimpleReBarBand(hWndToolBar, nullptr, 1);
    UIAddToolBar(hWndToolBar);

    m_findDlg.Create(rebar);
    AddSimpleReBarBand(m_findDlg, L"Find: ", 0, MulDiv(414, static_cast<int>(m_dpi), 96));  // the dialog is as wide as the band, its edit gets the rest: ~270 px at 96 DPI (1.5 x the previous 179)

    m_filterBar.Create(rebar);
    AddSimpleReBarBand(m_filterBar, L"Filter: ", 0, MulDiv(712, static_cast<int>(m_dpi), 96));  // the dialog is as wide as the band, its edit gets the rest: ~405 px at 96 DPI (1.5 x the new find edit)
    SizeSimpleReBarBands();

    rebar.LockBands(true);
    m_rebarSubclass.SubclassWindow(m_hWndToolBar);
    rebar.SetNotifyWnd(*this);

    m_hWndStatusBar = m_statusBar.Create(*this);
    int paneIds[] = {ID_DEFAULT_PANE, ID_SELECTION_PANE, ID_VIEW_PANE, ID_LOGFILE_PANE, ID_MEMORY_PANE};
    m_statusBar.SetPanes(paneIds, 5, false);
    UIAddStatusBar(m_hWndStatusBar);

    // Balloon tooltip flottant pour le résumé de reprise
    LoadLibraryW(L"Riched20.dll"); // requis pour RichEdit20W dans IDD_WHATSNEW

    m_floatTip.Create(*this, rcDefault, nullptr,
        WS_POPUP | TTS_BALLOON | TTS_NOPREFIX | TTS_ALWAYSTIP);
    if (m_floatTip.IsWindow())
    {
        m_floatTip.SetMaxTipWidth(300);
        TOOLINFO ti = {};
        ti.cbSize = sizeof(TOOLINFO);
        ti.uFlags = TTF_TRACK | TTF_ABSOLUTE;
        ti.hwnd = m_hWnd;
        ti.uId = kResumeTooltipTimer;
        ti.lpszText = LPSTR_TEXTCALLBACK;
        m_floatTip.SendMessage(TTM_ADDTOOL, 0, reinterpret_cast<LPARAM>(&ti));
    }

    CreateTabWindow(*this, rcDefault, CTCS_CLOSEBUTTON | CTCS_DRAGREARRANGE);
    AddFilterView(L"View");
    // Tab control always visible — do NOT call HideTabControl()

    ThemeManager::Get().Attach(m_hWnd);

    SetLogFont();
    LoadSettings();

    // Jeu d'icones demande : en cas d'echec le jeu embarque reste en place (sans message), le nom demande
    // et la valeur du registre sont conserves. try/catch local : une exception ici ne doit pas sauter la fin de OnCreate.
    try
    {
        LoadIconSetSetting();
        if (m_requestedIconSet.empty() || !ApplyIconSet(m_requestedIconSet))
            ApplyDefaultIconSet(); // aussi le jeu embarque : il est mis a la taille du DPI
    }
    catch (...)
    {
        m_appliedIconSet.clear();
    }

    // Premier refresh du theme ICI, avant le premier ShowWindow de Main() : le message
    // poste par Attach() ne serait traite qu'apres, d'ou un flash blanc au demarrage.
    // Tous les controles existent. ConsumeRefresh() remet m_pending a false : le message
    // deja poste devient un no-op (ConsumeRefresh renvoie false, aucune raison en attente).
    {
        BOOL handled = TRUE;
        OnThemeRefresh(WM_APP_THEME_REFRESH, 0, 0, handled);
    }

    // Ouvrir "What's New" après que la fenêtre principale soit visible
    if (m_showWhatsNew)
        SetTimer(kWhatsNewTimer, 500);

    // register object for message filtering and idle updates
    CMessageLoop* pLoop = _Module.GetMessageLoop();
    ATLASSERT(pLoop != nullptr);
    pLoop->AddMessageFilter(this);
    pLoop->AddIdleHandler(this);

    m_logSources.SubscribeToUpdate([this] { return OnUpdate(); });

    // The fonts and the heights of the menu bar, the rebar, the status bar and the tabs come from the system settings, which are the
    // ones of the system DPI: on a monitor with another scaling they are the ones of the window that have to be used.
    if (m_dpi != Win32::GetDpiForWindow(nullptr))
        ApplyDpiToChrome(m_dpi, false);

    // Resume can throw if a second debugview is running
    // so do not rely on any commands executed afterwards
    Resume();
    return 0;
}

void CMainFrame::OnClose()
{
    SaveSettings();
    DestroyWindow();

    if (m_notifyIconData.cbSize != 0u)
    {
        Shell_NotifyIcon(NIM_DELETE, &m_notifyIconData);
        m_notifyIconData.cbSize = 0;
    }
}

void CMainFrame::OnDestroy()
{
    if (m_importJob)
        m_importJob->cancel = true; // never joined: the worker owns its state and must not block closing
    DestroyIconSetImages();
    if (m_rebarSubclass.IsWindow())
        m_rebarSubclass.UnsubclassWindow();
    if (m_statusBarBrush) { DeleteObject(m_statusBarBrush); m_statusBarBrush = nullptr; }
    ThemeManager::Get().Detach(m_hWnd);
    // Conserver le traitement WTL de base (CTabbedFrameImpl::OnDestroy detruit la tab window)
    SetMsgHandled(FALSE);
}

LRESULT CMainFrame::OnQueryEndSession(WPARAM /*unused*/, LPARAM /*unused*/)
{
    // MSDN:
    // The WM_QUERYENDSESSION message is sent when the user chooses to end the session or when an application calls one of the system
    // shutdown functions When an application returns TRUE for this message, it receives the WM_ENDSESSION message. Each application should
    // return TRUE or FALSE immediately upon receiving this message, and defer any cleanup operations until it receives the WM_ENDSESSION
    // message.
    return TRUE;
}

LRESULT CMainFrame::OnEndSession(WPARAM /*unused*/, LPARAM /*unused*/)
{
    OnClose();
    return TRUE;
}

void CMainFrame::UpdateUI()
{
    UpdateStatusBar();

    UISetCheck(ID_VIEW_TIME, GetView().GetClockTime());
    UISetCheck(ID_VIEW_PROCESSCOLORS, GetView().GetViewProcessColors());
    UISetCheck(ID_VIEW_SCROLL, GetView().GetAutoScroll());
    UISetCheck(ID_VIEW_SCROLL_STOP, GetView().GetAutoScrollStop());
    UISetCheck(ID_VIEW_BOOKMARK, GetView().GetBookmark());

    for (int id = ID_VIEW_COLUMN_FIRST; id <= ID_VIEW_COLUMN_LAST; ++id)
    {
        UISetCheck(id, GetView().IsColumnViewed(id));
    }

    UISetCheck(ID_OPTIONS_LINKVIEWS, m_linkViews);
    UIEnable(ID_OPTIONS_LINKVIEWS, static_cast<BOOL>(GetTabCtrl().GetItemCount() > 1));
    UISetCheck(ID_OPTIONS_AUTONEWLINE, m_logSources.GetAutoNewLine());
    UISetCheck(ID_OPTIONS_PROCESS_PREFIX, m_logSources.GetProcessPrefix());
    UISetCheck(ID_OPTIONS_ALWAYSONTOP, GetAlwaysOnTop());
    UISetCheck(ID_OPTIONS_HIDE, m_hide);
    UISetCheck(ID_LOG_PAUSE, !m_pLocalReader);
    UISetCheck(ID_LOG_DISPLAY_PAUSE, m_displayPaused);
    UIEnable(ID_HELP_WHATSNEW, TRUE);
    UIEnable(ID_LOG_GLOBAL, !!m_pLocalReader);
    UISetCheck(ID_LOG_GLOBAL, m_tryGlobal);
    UISetCheck(ID_LOG_KERNEL, m_tryKernel);
    UIEnable(ID_LOG_KERNEL_VERBOSE, !!m_pKernelReader);
    UIEnable(ID_LOG_KERNEL_PASSTHROUGH, !!m_pKernelReader);
    UISetCheck(ID_LOG_KERNEL_VERBOSE, m_verboseKernelMessage);
    UISetCheck(ID_LOG_KERNEL_PASSTHROUGH, m_passthroughMode);

    auto ov = ThemeManager::Get().GetOverride();
    UISetCheck(ID_OPTIONS_THEME_AUTO,  ov == ThemeOverride::Auto);
    UISetCheck(ID_OPTIONS_THEME_DARK,  ov == ThemeOverride::ForceDark);
    UISetCheck(ID_OPTIONS_THEME_LIGHT, ov == ThemeOverride::ForceLight);
}

std::wstring FormatDateTime(const SYSTEMTIME& systemTime)
{
    int size = GetTimeFormat(LOCALE_USER_DEFAULT, 0, &systemTime, nullptr, nullptr, 0);
    size += GetDateFormat(LOCALE_USER_DEFAULT, 0, &systemTime, nullptr, nullptr, 0);
    std::vector<wchar_t> buf(size);

    int offset = GetDateFormat(LOCALE_USER_DEFAULT, 0, &systemTime, nullptr, buf.data(), size);
    buf[offset - 1] = ' ';
    GetTimeFormat(LOCALE_USER_DEFAULT, 0, &systemTime, nullptr, buf.data() + offset, size);
    return std::wstring(buf.data(), size - 1);
}

std::wstring FormatDateTime(const FILETIME& fileTime)
{
    return FormatDateTime(Win32::FileTimeToSystemTime(Win32::FileTimeToLocalFileTime(fileTime)));
}

std::wstring FormatBytes(size_t size)
{
    static const wchar_t* units[] = {L"bytes", L"kB", L"MB", L"GB", L"TB", L"PB", L"EB", nullptr};
    const wchar_t** unit = units;
    const int kb = 1024;
    while (size / kb > 0 && unit[1] != nullptr)
    {
        size = size / kb;
        ++unit;
    }

    return wstringbuilder() << size << L" " << *unit;
}

std::wstring CMainFrame::GetSelectionInfoText(const std::wstring& label, const SelectionInfo& selection) const
{
    if (selection.count == 0)
    {
        return std::wstring();
    }

    if (selection.count == 1)
    {
        return label + L": " + FormatDateTime(m_logFile[selection.beginLine].systemTime);
    }

    double dt = m_logFile[selection.endLine].time - m_logFile[selection.beginLine].time;
    return wstringbuilder() << label << L": " << FormatDuration(dt) << L" (" << selection.count << " lines)";
}

SelectionInfo CMainFrame::GetLogFileRange() const
{
    if (m_logFile.Empty())
    {
        return SelectionInfo();
    }

    return SelectionInfo(m_logFile.BeginIndex(), m_logFile.EndIndex() - 1, m_logFile.Count());
}

void CMainFrame::UpdateStatusBar()
{
    auto isearch = GetView().GetHighlightText();
    if (m_searchStatus.empty() || isearch != m_searchStatusHighlight)
    {
        // no search result to show, or the highlighted text was changed by something else
        m_searchStatus.clear();
        if (m_importing)
        {
            SetStatusBarPaneText(ID_DEFAULT_PANE, L"Importing icon set...");
        }
        else if (isearch.empty())
        {
            SetStatusBarPaneText(ID_DEFAULT_PANE, m_pLocalReader != nullptr ? L"Ready" : L"Paused");
        }
        else
        {
            std::wstring search = wstringbuilder() << L"Searching: \"" << isearch << L"\"";
            SetStatusBarPaneText(ID_DEFAULT_PANE, search);
        }
    }
    else
    {
        SetStatusBarPaneText(ID_DEFAULT_PANE, m_searchStatus);
    }
    SetStatusBarPaneText(ID_SELECTION_PANE, GetSelectionInfoText(L"Selected", GetView().GetSelectedRange()));
    SetStatusBarPaneText(ID_VIEW_PANE, GetSelectionInfoText(L"View", GetView().GetViewRange()));
    SetStatusBarPaneText(ID_LOGFILE_PANE, GetSelectionInfoText(L"Log", GetLogFileRange()));

    auto currentUsage = ProcessInfo::GetPrivateBytes();
    auto memoryUsage = currentUsage > m_initialPrivateBytes ? currentUsage - m_initialPrivateBytes : 0;
    SetStatusBarPaneText(ID_MEMORY_PANE, FormatBytes(memoryUsage));
}

void CMainFrame::ProcessLines(const Lines& lines)
{
    if (lines.empty())
    {
        return;
    }

    // design decision: filtering is done on the UI thread, see CLogView::Add
    // changing this would introduces extra thread and thus complexity. Do that only if it solves a problem.

    int views = GetViewCount();
    for (int i = 0; i < views; ++i)
    {
        GetView(i).BeginUpdate();
    }

    if (m_logSources.GetProcessPrefix())
    {
        for (auto& line : lines)
        {
            AddMessage(Message(line.time, line.systemTime, line.pid, line.processName, "[" + std::to_string(line.pid) + "] " + line.message));
        }
    }
    else
    {
        for (auto& line : lines)
        {
            AddMessage(Message(line.time, line.systemTime, line.pid, line.processName, line.message));
        }
    }

    for (int i = 0; i < views; ++i)
    {
        GetView(i).EndUpdate();
    }
}

bool CMainFrame::OnUpdate()
{
    Lines bucket;
    auto lines = m_logSources.GetLines();
    int count = 0;
    for (auto&& line : lines)
    {
        ++count;
        bucket.emplace_back(std::move(line));
        if (count == 5000)
        {
            count = 0;
            m_incomingMessages.emplace_back(std::move(bucket));
            bucket = Lines();
        }
    }
    if (!bucket.empty())
    {
        m_incomingMessages.emplace_back(std::move(bucket));
    }

    if (m_incomingMessages.empty())
    {
        return false;
    }

    if (m_displayPaused)
    {
        // Lignes bufferisées — on continue à drainer la source mais sans dispatcher aux vues.
        // Plafonne le backlog pour éviter une croissance mémoire illimitée si la pause dure
        // sous fort volume de logs : au-delà de la limite, les buckets les plus anciens
        // (déjà bufferisés, pas encore affichés) sont abandonnés.
        constexpr size_t kMaxPausedBuckets = 200;
        while (m_incomingMessages.size() > kMaxPausedBuckets)
            m_incomingMessages.pop_front();
        // same single follow-up as below: every call made by the throttle of the sources would otherwise start one more endless chain
        if (!m_incomingMessages.empty() && !m_updateContinuationPending)
        {
            m_updateContinuationPending = true;
            m_GuiExecutorClient->CallAfter(100ms, [this] {
                m_updateContinuationPending = false;
                OnUpdate();
            });
        }
        return true;
    }

    auto linesbucket = std::move(m_incomingMessages.front());
    m_incomingMessages.pop_front();
    ProcessLines(linesbucket);
    // At most one follow-up may be scheduled. OnUpdate is also called by the throttle of the log sources, and every call that found more
    // lines waiting would otherwise start another chain of follow-ups that never ends while lines keep coming. After a few seconds of
    // heavy output the GUI thread would spend all its time in OnUpdate.
    if (!m_incomingMessages.empty() && !m_updateContinuationPending)
    {
        m_updateContinuationPending = true;
        m_GuiExecutorClient->CallAfter(20ms, [this] {
            m_updateContinuationPending = false;
            OnUpdate();
        });
    }

    return true;
}

bool CMainFrame::OnMouseWheel(UINT nFlags, short zDelta, CPoint /*pt*/)
{
    if ((nFlags & MK_CONTROL) == 0)
    {
        return false;
    }

    int size = static_cast<int>(LogFontSizeToPointSize(m_logfont.lfHeight) * std::pow(1.15, zDelta / WHEEL_DELTA) + 0.5);
    size = std::max(size, 4);
    size = std::min(size, 24);
    m_logfont.lfHeight = LogFontSizeFromPointSize(size);
    SetLogFont();
    return true;
}

void CMainFrame::OnContextMenu(HWND hWnd, CPoint pt)
{
    if (hWnd != m_TabCtrl)
    {
        SetMsgHandled(win32::False);
        return;
    }

    CTCHITTESTINFO hit;
    hit.pt = pt;
    m_TabCtrl.ScreenToClient(&hit.pt);
    int item = m_TabCtrl.HitTest(&hit);

    CMenu menuContext;
    menuContext.LoadMenu(IDR_TAB_CONTEXTMENU);
    CMenuHandle menuPopup(menuContext.GetSubMenu(0));

    if (item < 0)
    {
        menuPopup.EnableMenuItem(ID_VIEW_FILTER, MF_BYCOMMAND | MF_GRAYED);
        menuPopup.EnableMenuItem(ID_VIEW_CLEAR, MF_BYCOMMAND | MF_GRAYED);
    }
    if (item < 0 || GetViewCount() <= 1) // see CloseView
    {
        menuPopup.EnableMenuItem(ID_VIEW_CLOSE, MF_BYCOMMAND | MF_GRAYED);
    }

    ApplyMenuIcons(menuPopup);
    menuPopup.TrackPopupMenu(TPM_LEFTALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, *this);
}

void CMainFrame::HandleDroppedFile(const std::wstring& file)
{
    SetTitle(file);
    auto ext = std::filesystem::path(file).extension().wstring();
    if (IEquals(ext, L".exe") || IEquals(ext, L".cmd") || IEquals(ext, L".bat"))
    {
        Run(file); // asks for confirmation, a dropped script must not start by itself
    }
    else
    {
        if (IsBinaryFileType(IdentifyFile(file)))
        {
            m_logSources.AddBinaryFileReader(file, true);
        }
        else
        {
            m_logSources.AddAnyFileReader(file, true);
        }
    }
}

void CMainFrame::OnDropped(const std::wstring uri)
{
    if (std::filesystem::is_regular_file(uri))
    {
        HandleDroppedFile(uri);
    }
    else
    {
        std::wstring httpmonitor = wstringbuilder() << Win32::GetExecutionPath() << "\\debugview++plugins\\HttpMonitor.exe";
        if (std::filesystem::exists(httpmonitor))
        {
            if (m_httpMonitorHandle)
            {
                ::TerminateProcess(m_httpMonitorHandle.get(), 0);
            }

            Win32::Process process(httpmonitor, uri);
            m_httpMonitorHandle = Win32::DuplicateHandle(process.GetProcessHandle());
            m_jobs.AddProcessByHandle(m_httpMonitorHandle.get());
        }
        else
        {
            m_logSources.AddMessage(stringbuilder() << httpmonitor << " missing, dropped url ignored\n");
        }
    }
}

LRESULT CMainFrame::OnSysCommand(UINT nCommand, CPoint /*unused*/)
{
    switch (nCommand)
    {
    case SC_MINIMIZE:
        if (!m_hide)
        {
            break;
        }

        if (m_notifyIconData.cbSize == 0u)
        {
            m_notifyIconData.cbSize = sizeof(m_notifyIconData);
            m_notifyIconData.hWnd = *this;
            m_notifyIconData.uID = 1;
            m_notifyIconData.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
            m_notifyIconData.uCallbackMessage = WM_SYSTEMTRAYICON;
            m_notifyIconData.hIcon = m_appIconSmall != nullptr
                ? m_appIconSmall
                : AtlLoadIconImage(IDR_MAINFRAME, LR_DEFAULTCOLOR, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON));
            CString sWindowText;
            GetWindowText(sWindowText);
            _tcscpy_s(m_notifyIconData.szTip, sWindowText);
            if (!Shell_NotifyIcon(NIM_ADD, &m_notifyIconData))
            {
                break;
            }
        }
        ShowWindow(SW_HIDE);
        return 0;
    case SC_RESTORE:
        ArmViewsDarkFill();
        break;
    default:
        break;
    }

    SetMsgHandled(win32::False);
    return 0;
}

// A window restored from the taskbar (or shown again from the notification area) has no content on its surface until it is painted.
void CMainFrame::OnSize(UINT type, CSize /*size*/)
{
    SetMsgHandled(win32::False); // the base class lays the window out
    if (type == SIZE_MINIMIZED)
    {
        m_wasMinimized = true;
    }
    else if (m_wasMinimized)
    {
        m_wasMinimized = false;
        ArmViewsDarkFill();
    }
}

void CMainFrame::OnShowWindow(BOOL show, UINT status)
{
    SetMsgHandled(win32::False);
    if (show && status == 0)
    {
        ArmViewsDarkFill();
    }
}

void CMainFrame::ArmViewsDarkFill()
{
    for (int i = 0; i < GetViewCount(); ++i)
    {
        GetView(i).ArmDarkFill();
    }
}

LRESULT CMainFrame::OnSystemTrayIcon(UINT /*unused*/, WPARAM /*unused*/, LPARAM lParam)
{
    switch (lParam)
    {
    case WM_LBUTTONDBLCLK: SendMessage(WM_COMMAND, SC_RESTORE); break;
    case WM_RBUTTONUP: {
        SetForegroundWindow(m_hWnd);
        CMenuHandle menu = GetSystemMenu(0);
        menu.EnableMenuItem(SC_RESTORE, MF_BYCOMMAND | MF_ENABLED);
        menu.EnableMenuItem(SC_MOVE, MF_BYCOMMAND | MF_GRAYED);
        menu.EnableMenuItem(SC_SIZE, MF_BYCOMMAND | MF_GRAYED);
        menu.EnableMenuItem(SC_MINIMIZE, MF_BYCOMMAND | MF_GRAYED);
        menu.EnableMenuItem(SC_MAXIMIZE, MF_BYCOMMAND | MF_GRAYED);
        menu.EnableMenuItem(SC_CLOSE, MF_BYCOMMAND | MF_ENABLED);
        POINT position = Win32::GetCursorPos();
        menu.TrackPopupMenu(TPM_LEFTALIGN | TPM_BOTTOMALIGN, position.x, position.y, m_hWnd);
        break;
    }
    default:
        break;
    }
    return 0;
}

LRESULT CMainFrame::OnScRestore(UINT /*unused*/, INT /*unused*/, HWND /*unused*/)
{
    if (m_notifyIconData.cbSize != 0u)
    {
        Shell_NotifyIcon(NIM_DELETE, &m_notifyIconData);
        m_notifyIconData.cbSize = 0;
    }
    ShowWindow(SW_SHOW);
    BringWindowToTop();
    return 0;
}

LRESULT CMainFrame::OnActivateInstance(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled)
{
    bHandled = TRUE;
    if (m_notifyIconData.cbSize != 0u)
    {
        SendMessage(WM_COMMAND, SC_RESTORE); // un-hide from tray, see OnScRestore
    }
    else if (IsIconic())
    {
        ShowWindow(SW_RESTORE);
    }
    SetForegroundWindow(m_hWnd);
    return 0;
}

LRESULT CMainFrame::OnScClose(UINT /*unused*/, INT /*unused*/, HWND /*unused*/)
{
    PostMessage(WM_COMMAND, ID_APP_EXIT);
    return 0;
}

const wchar_t* RegistryPath = L"Software\\Cobalt Fusion\\DebugView++";

int CMainFrame::LogFontSizeFromPointSize(int fontSize)
{
    return -MulDiv(fontSize, static_cast<int>(m_dpi), 72);
}

int CMainFrame::LogFontSizeToPointSize(int logFontSize)
{
    return -MulDiv(logFontSize, 72, static_cast<int>(m_dpi));
}

// The window was moved to a monitor with another scaling (or the scaling was changed). The size of everything that is not scaled
// by the system has to be changed: the font (a font size is in points, so its height in pixels changes), the columns, and the
// window itself to the size that the system suggests.
void CMainFrame::OnDpiChanged(UINT dpiX, UINT /*dpiY*/, PRECT pRect)
{
    // Sent from OnCreate while the placement of the window is restored (the window moves to a monitor with another scaling): the
    // controls do not exist yet and m_dpi is read from the window once they are created. Handling it would also scale the
    // restored size by the suggested rectangle.
    if (m_hWndToolBar == nullptr)
        return;
    const UINT oldDpi = m_dpi;
    m_dpi = dpiX;
    if (oldDpi == m_dpi)
    {
        return;
    }

    SetWindowPos(nullptr, pRect->left, pRect->top, pRect->right - pRect->left, pRect->bottom - pRect->top, SWP_NOZORDER | SWP_NOACTIVATE);

    m_logfont.lfHeight = Win32::ScaleBetweenDpi(m_logfont.lfHeight, oldDpi, m_dpi);
    SetLogFont();
    ReapplyIconSet(); // the icons are loaded at the size of the DPI
    ApplyDpiToChrome(oldDpi);
    // last: the views have their final size, the header is laid out for it
    const int views = GetViewCount();
    for (int i = 0; i < views; ++i)
    {
        GetView(i).OnDpiChanged(oldDpi, m_dpi);
    }
}

void CMainFrame::LoadWindowPlacement()
{
    auto mutex = Win32::CreateMutex(nullptr, false, L"Local\\DebugView++");
    Win32::MutexLock lock(mutex.get());

    DWORD x = 0;
    DWORD y = 0;
    DWORD cx = 0;
    DWORD cy = 0;
    CRegKey reg;
    reg.Create(HKEY_CURRENT_USER, RegistryPath);

    if (reg.QueryDWORDValue(L"X", x) == ERROR_SUCCESS &&
        reg.QueryDWORDValue(L"Y", y) == ERROR_SUCCESS &&
        reg.QueryDWORDValue(L"Width", cx) == ERROR_SUCCESS &&
        reg.QueryDWORDValue(L"Height", cy) == ERROR_SUCCESS)
    {
        WINDOWPLACEMENT placement = {};
        placement.length = sizeof(placement);

        placement.rcNormalPosition.left = x;
        placement.rcNormalPosition.top = y;
        placement.rcNormalPosition.right = x + cx;
        placement.rcNormalPosition.bottom = y + cy;

        if (reg.QueryDWORDValue(L"MaxX", x) == ERROR_SUCCESS &&
            reg.QueryDWORDValue(L"MaxY", y) == ERROR_SUCCESS)
        {
            placement.ptMaxPosition.x = x;
            placement.ptMaxPosition.y = y;
        }

        // A saved rectangle can straddle two monitors, or be larger than its monitor (a window saved by a version that doubled its size
        // on a monitor with a high scaling): its DPI is then the one of the monitor that has most of it, while the menus open at the
        // DPI of the monitor where they appear. Keep it inside the work area of the monitor that has most of it.
        {
            RECT& rc = placement.rcNormalPosition;
            MONITORINFO monitor = {sizeof(monitor)};
            if (::GetMonitorInfoW(::MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST), &monitor))
            {
                const RECT& work = monitor.rcWork;
                const LONG width = (std::min)(rc.right - rc.left, work.right - work.left);
                const LONG height = (std::min)(rc.bottom - rc.top, work.bottom - work.top);
                const LONG left = (std::max)(work.left, (std::min)(rc.left, work.right - width));
                const LONG top = (std::max)(work.top, (std::min)(rc.top, work.bottom - height));
                rc = {left, top, left + width, top + height};
            }
        }

        // This is tricky: we should _not_ use the show command corresponding
        // to the actual initial window state in WINDOWPLACEMENT because doing
        // this loses the normal geometry, i.e. if we pass SW_SHOWMAXIMIZED to
        // SetWindowPlacement(), the window appears maximized initially, but
        // restoring it doesn't restore its previous rectangle.
        //
        // Instead, we always use SW_SHOWNORMAL here, but use the appropriate
        // show command for the ShowWindow() call in Main(), as this ensures
        // both that the window starts initially maximized, if it was closed in
        // this state, and that it can be restored to its last normal position.
        DWORD on = FALSE;
        if (reg.QueryDWORDValue(L"Maximized", on) == ERROR_SUCCESS && on)
            m_showCmd = SW_SHOWMAXIMIZED;
        else if (reg.QueryDWORDValue(L"Minimized", on) == ERROR_SUCCESS && on)
            m_showCmd = SW_SHOWMINIMIZED;

        // SW_HIDE (not SW_SHOWNORMAL): this runs in OnCreate, before the child
        // controls exist, and SW_SHOWNORMAL would make the frame visible (white
        // background, controls appearing one by one). The real first show is Main()'s
        // ShowWindow(GetShowCommand()).
        placement.showCmd = SW_HIDE;

        // Ignore errors, the worst that can happen is that the window doesn't
        // appear at the correct position, but this is not the end of the world.
        ::SetWindowPlacement(*this, &placement);
    }
}

bool CMainFrame::LoadSettings()
{
    auto mutex = Win32::CreateMutex(nullptr, false, L"Local\\DebugView++");
    Win32::MutexLock lock(mutex.get());

    CRegKey reg;
    reg.Create(HKEY_CURRENT_USER, RegistryPath);

    // Détection de mise à jour pour "What's New"
    {
        auto lastVer = Win32::RegGetStringValue(reg, L"LastVersion", L"0.0.0.0");
        std::wstring curVer(VERSION_STR, &VERSION_STR[strlen(VERSION_STR)]);
        auto parseVer = [](const std::wstring& v) {
            std::array<int, 4> p = {};
            int i = 0;
            std::wistringstream ss(v);
            std::wstring tok;
            while (std::getline(ss, tok, L'.') && i < 4)
                try { p[i++] = std::stoi(tok); } catch (...) {}
            return p;
        };
        // Comparer uniquement MAJOR.MINOR.PATCH (les 3 premiers chiffres)
        // Le 4e chiffre (build) ne déclenche pas la boîte de dialogue
        auto curParts  = parseVer(curVer);
        auto lastParts = parseVer(lastVer);
        std::array<int,3> cur3  = { curParts[0],  curParts[1],  curParts[2] };
        std::array<int,3> last3 = { lastParts[0], lastParts[1], lastParts[2] };
        m_showWhatsNew = (cur3 > last3);
    }

    m_linkViews = Win32::RegGetDWORDValue(reg, L"LinkViews", 0) != 0;
    m_logSources.SetAutoNewLine(Win32::RegGetDWORDValue(reg, L"AutoNewLine", 1) != 0);
    SetAlwaysOnTop(Win32::RegGetDWORDValue(reg, L"AlwaysOnTop", 0) != 0);

    m_applicationName = Win32::RegGetStringValue(reg, L"ApplicationName", L"DebugView++");
    {
        // Append build version from version.h — updated at each cmake configure
        std::string v = VERSION_STR;
        m_applicationName += L" v" + std::wstring(v.begin(), v.end());
    }
    SetTitle();

    m_hide = Win32::RegGetDWORDValue(reg, L"Hide", 0) != 0;
    m_logFile.SetHistorySize(static_cast<int>(Win32::RegGetDWORDValue(reg, L"HistorySize", 0))); // 0 is unlimited

    auto fontName = Win32::RegGetStringValue(reg, L"FontName", L"").substr(0, LF_FACESIZE - 1);
    int fontSize = Win32::RegGetDWORDValue(reg, L"FontSize", 8);
    if (!fontName.empty())
    {
        LOGFONT lf = {};
        m_logfont = lf;
        std::copy(fontName.begin(), fontName.end(), m_logfont.lfFaceName);
        m_logfont.lfHeight = LogFontSizeFromPointSize(fontSize);
        SetLogFont();
    }

    CRegKey regViews;
    if (regViews.Open(reg, L"Views") == ERROR_SUCCESS)
    {
        for (size_t i = 0;; ++i)
        {
            CRegKey regView;
            if (regView.Open(regViews, WStr(wstringbuilder() << L"View" << i)) != ERROR_SUCCESS)
            {
                break;
            }

            auto name = Win32::RegGetStringValue(regView);
            if (i == 0)
            {
                GetTabCtrl().GetItem(0)->SetText(name.c_str());
            }
            else
            {
                AddFilterView(name);
            }
            GetView().LoadSettings(regView);
        }
        GetTabCtrl().SetCurSel(Win32::RegGetDWORDValue(regViews, L"Current", 0));
        GetTabCtrl().UpdateLayout();
        GetTabCtrl().Invalidate();
    }

    // Sync FilterBar after tab restoration (SetCurSel may not fire CTCN_SELCHANGE)
    SyncFilterBarFromCurrentView();

    CRegKey regColors;
    if (regColors.Open(reg, L"Colors") == ERROR_SUCCESS)
    {
        auto colors = ColorDialog::GetCustomColors();
        for (int i = 0; i < 16; ++i)
        {
            colors[i] = Win32::RegGetDWORDValue(regColors, WStr(wstringbuilder() << L"Color" << i));
        }
    }

    return true;
}

void CMainFrame::SaveSettings()
{
    auto mutex = Win32::CreateMutex(nullptr, false, L"Local\\DebugView++");
    Win32::MutexLock lock(mutex.get());

    auto placement = Win32::GetWindowPlacement(*this);

    CRegKey reg;
    reg.Create(HKEY_CURRENT_USER, RegistryPath);
    reg.SetDWORDValue(L"X", placement.rcNormalPosition.left);
    reg.SetDWORDValue(L"Y", placement.rcNormalPosition.top);
    reg.SetDWORDValue(L"Width", placement.rcNormalPosition.right - placement.rcNormalPosition.left);
    reg.SetDWORDValue(L"Height", placement.rcNormalPosition.bottom - placement.rcNormalPosition.top);

    reg.SetDWORDValue(L"Maximized", placement.showCmd == SW_SHOWMAXIMIZED);
    reg.SetDWORDValue(L"Minimized", placement.showCmd == SW_SHOWMINIMIZED);

    reg.SetDWORDValue(L"MaxX", placement.ptMaxPosition.x);
    reg.SetDWORDValue(L"MaxY", placement.ptMaxPosition.y);

    reg.SetDWORDValue(L"LinkViews", static_cast<DWORD>(m_linkViews));
    reg.SetDWORDValue(L"AutoNewLine", static_cast<DWORD>(m_logSources.GetAutoNewLine()));
    reg.SetDWORDValue(L"AlwaysOnTop", static_cast<DWORD>(GetAlwaysOnTop()));
    reg.SetDWORDValue(L"Hide", static_cast<DWORD>(m_hide));
    reg.SetDWORDValue(L"HistorySize", static_cast<DWORD>(m_logFile.GetHistorySize()));

    reg.SetStringValue(L"FontName", m_logfont.lfFaceName);
    reg.SetDWORDValue(L"FontSize", LogFontSizeToPointSize(m_logfont.lfHeight));
    reg.SetStringValue(L"LastVersion", WStr(VERSION_STR));

    reg.RecurseDeleteKey(L"Views");

    CRegKey regViews;
    regViews.Create(reg, L"Views");
    regViews.SetDWORDValue(L"Current", GetTabCtrl().GetCurSel());

    int views = GetViewCount();
    for (int i = 0; i < views; ++i)
    {
        CRegKey regView;
        regView.Create(regViews, WStr(wstringbuilder() << L"View" << i));
        regView.SetStringValue(L"", GetView(i).GetName().c_str());
        GetView(i).SaveSettings(regView);
    }

    CRegKey regColors;
    regColors.Create(reg, L"Colors");
    auto colors = ColorDialog::GetCustomColors();
    for (int i = 0; i < 16; ++i)
    {
        regColors.SetDWORDValue(WStr(wstringbuilder() << L"Color" << i), colors[i]);
    }
}

ThemeOverride CMainFrame::LoadThemeOverride() const
{
    DWORD raw = 0;
    DWORD legacy = 0;
    std::optional<std::uint32_t> stored;
    std::optional<std::uint32_t> legacyDarkTheme; // written by v1.30, see ResolveStoredThemeOverride
    CRegKey reg;
    if (reg.Open(HKEY_CURRENT_USER, RegistryPath, KEY_READ) == ERROR_SUCCESS)
    {
        if (reg.QueryDWORDValue(L"DarkModeOverride", raw) == ERROR_SUCCESS)
            stored = raw;
        if (reg.QueryDWORDValue(L"DarkTheme", legacy) == ERROR_SUCCESS)
            legacyDarkTheme = legacy;
    }
    return ResolveStoredThemeOverride(stored, legacyDarkTheme);
}

void CMainFrame::SaveThemeOverride(ThemeOverride value)
{
    CRegKey reg;
    if (reg.Create(HKEY_CURRENT_USER, RegistryPath) == ERROR_SUCCESS)
        reg.SetDWORDValue(L"DarkModeOverride", static_cast<DWORD>(value));
}

namespace {

HMENU FindPopupContaining(HMENU menu, UINT commandId)
{
    if (menu == nullptr)
        return nullptr;
    const int count = GetMenuItemCount(menu);
    for (int i = 0; i < count; ++i)
    {
        if (GetMenuItemID(menu, i) == commandId)
            return menu;
        if (HMENU sub = GetSubMenu(menu, i))
        {
            if (HMENU found = FindPopupContaining(sub, commandId))
                return found;
        }
    }
    return nullptr;
}

} // namespace

ToolbarIconSet::Roots CMainFrame::GetIconSetRoots() const
{
    ToolbarIconSet::Roots roots;
    std::vector<wchar_t> buffer(MAX_PATH);
    for (;;)
    {
        const DWORD n = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (n == 0)
            break;
        if (n < buffer.size())
        {
            roots.push_back(std::filesystem::path(buffer.data(), buffer.data() + n).parent_path() / L"res");
            break;
        }
        if (buffer.size() >= 32768)
            break;
        buffer.resize(buffer.size() * 2);
    }
    PWSTR localAppData = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localAppData)))
        roots.push_back(std::filesystem::path(localAppData) / L"DebugView++" / L"res");
    CoTaskMemFree(localAppData);
    return roots;
}

namespace {

constexpr wchar_t kShippedIconSet[] = L"Flat Mono Duo"; // folder of the icon set copied next to the exe by the build and the installers

} // namespace

void CMainFrame::LoadIconSetSetting()
{
    // The icon set shipped next to the exe is used until the user chooses: no value = never chosen, an empty value = "Default (built-in)" chosen.
    // When the shipped set is missing (exe copied alone) the start falls back to the built-in icons, see OnCreate.
    m_requestedIconSet = kShippedIconSet;
    CRegKey reg;
    if (reg.Open(HKEY_CURRENT_USER, RegistryPath, KEY_READ) != ERROR_SUCCESS)
        return;
    wchar_t value[MAX_PATH] = {};
    ULONG size = MAX_PATH;
    if (reg.QueryStringValue(L"IconSet", value, &size) == ERROR_SUCCESS)
        m_requestedIconSet = value;
}

void CMainFrame::SaveIconSetSetting()
{
    CRegKey reg;
    if (reg.Create(HKEY_CURRENT_USER, RegistryPath) != ERROR_SUCCESS)
        return;
    reg.SetStringValue(L"IconSet", m_requestedIconSet.c_str()); // empty = "Default (built-in)" chosen, kept apart from "never chosen"
}

namespace {

struct IconDeleter
{
    void operator()(HICON icon) const { DestroyIcon(icon); }
};
using IconPtr = std::unique_ptr<std::remove_pointer_t<HICON>, IconDeleter>;

} // namespace

int CMainFrame::IconPixelSize() const
{
    return Win32::GetSmallIconSize(m_dpi);
}

// The size of the icons follows the DPI: after a size change the toolbar buttons and the band of the rebar that holds them
// must be resized, or the buttons are clipped.
void CMainFrame::FitToolbarBand()
{
    ::SendMessage(m_hWndMainToolBar, TB_AUTOSIZE, 0, 0);
    FitRebarBands();
}

// The toolbars (the menu bar and the buttons) are as high as their buttons, which follow the DPI: the band keeps the height it was
// given for the old one otherwise and the buttons are clipped (or the band is too high).
void CMainFrame::FitRebarBands()
{
    CReBarCtrl rebar(m_hWndToolBar);
    for (UINT i = 0; i < rebar.GetBandCount(); ++i)
    {
        REBARBANDINFO band = {};
        band.cbSize = sizeof(band);
        band.fMask = RBBIM_CHILD | RBBIM_CHILDSIZE;
        if (!rebar.GetBandInfo(i, &band) || band.hwndChild == nullptr)
            continue;
        if (band.hwndChild != m_hWndMainToolBar && band.hwndChild != m_cmdBar.m_hWnd)
            continue;
        const int height = static_cast<int>(HIWORD(::SendMessage(band.hwndChild, TB_GETBUTTONSIZE, 0, 0)));
        if (height <= 0)
            continue;
        band.fMask = RBBIM_CHILDSIZE;
        band.cyMinChild = height;
        band.cyChild = height;
        rebar.SetBandInfo(i, &band);
    }
    UpdateLayout();
}

// The widths and heights of the bands were given in pixels of the old DPI (the children of the bands that are not toolbars, the
// dialogs, are resized to the height of their band).
void CMainFrame::ScaleRebarBands(UINT oldDpi, UINT newDpi)
{
    CReBarCtrl rebar(m_hWndToolBar);
    for (UINT i = 0; i < rebar.GetBandCount(); ++i)
    {
        REBARBANDINFO band = {};
        band.cbSize = sizeof(band);
        band.fMask = RBBIM_SIZE | RBBIM_IDEALSIZE | RBBIM_CHILDSIZE;
        if (!rebar.GetBandInfo(i, &band))
            continue;
        band.cx = Win32::ScaleBetweenDpi(band.cx, oldDpi, newDpi);
        band.cxIdeal = Win32::ScaleBetweenDpi(band.cxIdeal, oldDpi, newDpi);
        band.cxMinChild = Win32::ScaleBetweenDpi(band.cxMinChild, oldDpi, newDpi);
        band.cyMinChild = Win32::ScaleBetweenDpi(band.cyMinChild, oldDpi, newDpi);
        band.cyChild = Win32::ScaleBetweenDpi(band.cyChild, oldDpi, newDpi);
        rebar.SetBandInfo(i, &band);
    }
}

// The size of everything that is not drawn by the system follows the DPI of the window: the fonts of the rebar and the status bar,
// the controls of the dialogs in the rebar. The fonts are the ones of the DPI of the window, not of the system (see
// Win32::GetNonClientMetricsForDpi).
void CMainFrame::ApplyDpiToChrome(UINT oldDpi, bool rescaleBands)
{
    NONCLIENTMETRICSW metrics = {};
    if (Win32::GetNonClientMetricsForDpi(m_dpi, metrics))
    {
        CFont font;
        font.CreateFontIndirectW(&metrics.lfStatusFont);
        if (!font.IsNull())
        {
            ::SendMessage(m_hWndToolBar, WM_SETFONT, reinterpret_cast<WPARAM>(font.m_hFont), TRUE);
            ::SendMessage(m_hWndStatusBar, WM_SETFONT, reinterpret_cast<WPARAM>(font.m_hFont), TRUE); // its height follows the font at the next layout
            if (!m_uiFont.IsNull())
                m_uiFont.DeleteObject();
            m_uiFont.Attach(font.Detach());
        }
    }
    if (rescaleBands) // not at the creation: the bands, the dialogs are created at the DPI of the window
    {
        ScaleRebarBands(oldDpi, m_dpi); // first: the rebar resizes the children to the heights of its bands when a band changes
        m_findDlg.OnDpiChanged(oldDpi, m_dpi);
        m_filterBar.OnDpiChanged(oldDpi, m_dpi);
    }
    m_cmdBar.SetDpi(m_dpi);
    FitToolbarBand(); // the buttons first, then the height of every band
    GetTabCtrl().SetDpi(m_dpi);
    CalcTabAreaHeight(); // from the font of the tabs
}

// Builds, at the size of the DPI, the image list of the toolbar (one image per non-separator button, at index iBitmap) and
// the bitmaps of the menus, from the icons of iconDir (nullopt = built-in icons only), and installs them. The icon file of a
// command that has none gives the built-in icon of the command, when it has one. Nothing is modified on failure.
bool CMainFrame::BuildIcons(const std::optional<std::filesystem::path>& iconDir)
{
    HIMAGELIST himl = nullptr;
    std::map<UINT, HBITMAP> bitmaps;
    try
    {
        if (!::IsWindow(m_hWndMainToolBar) || m_builtinImages == nullptr)
            return false;
        const int size = IconPixelSize();

        // iBitmap -> command id, separators excluded (their iBitmap is a width, not an image index)
        std::map<int, UINT> commandByImage;
        std::map<UINT, int> imageByCommand;
        const int buttonCount = static_cast<int>(::SendMessage(m_hWndMainToolBar, TB_BUTTONCOUNT, 0, 0));
        for (int i = 0; i < buttonCount; ++i)
        {
            TBBUTTON button = {};
            if (!::SendMessage(m_hWndMainToolBar, TB_GETBUTTON, i, reinterpret_cast<LPARAM>(&button)))
                continue;
            if ((button.fsStyle & TBSTYLE_SEP) != 0)
                continue;
            commandByImage[button.iBitmap] = static_cast<UINT>(button.idCommand);
            imageByCommand[static_cast<UINT>(button.idCommand)] = button.iBitmap;
        }
        if (commandByImage.empty())
            return false;
        const int imageCount = commandByImage.rbegin()->first + 1;

        // built-in icons are 16 px, masked (no alpha): converted to ARGB, then stretched to the size
        auto builtinIcon = [&](int index) -> IconPtr { return IconPtr(Win32::MaskedImageToArgbIcon(m_builtinImages, index, size)); };
        auto commandIcon = [&](UINT id) -> IconPtr {
            if (iconDir)
            {
                if (const wchar_t* iconName = IconNameForCommand(id))
                {
                    if (const auto path = ToolbarIconSet::ResolveIcon(*iconDir, iconName))
                    {
                        IconPtr icon(static_cast<HICON>(LoadImageW(nullptr, path->c_str(), IMAGE_ICON, size, size, LR_LOADFROMFILE)));
                        if (icon)
                            return icon;
                    }
                }
            }
            const auto it = imageByCommand.find(id);
            return it != imageByCommand.end() ? builtinIcon(it->second) : IconPtr();
        };

        himl = ImageList_Create(size, size, ILC_COLOR32, imageCount, 0);
        if (himl == nullptr)
            return false;
        for (int index = 0; index < imageCount; ++index)
        {
            const auto it = commandByImage.find(index);
            IconPtr icon = it != commandByImage.end() ? commandIcon(it->second) : builtinIcon(index);
            if (!icon || ImageList_AddIcon(himl, icon.get()) < 0)
            {
                ImageList_Destroy(himl);
                return false;
            }
        }

        for (const auto* commands : {&GetIconCommands(), &GetMenuIconCommands()})
        {
            for (const auto& command : *commands)
            {
                if (const IconPtr icon = commandIcon(command.id))
                {
                    if (HBITMAP bitmap = Win32::IconToArgbBitmap(icon.get(), size))
                        bitmaps[command.id] = bitmap;
                }
            }
        }

        ::SendMessage(m_hWndMainToolBar, TB_SETBITMAPSIZE, 0, MAKELPARAM(size, size));
        ::SendMessage(m_hWndMainToolBar, TB_SETIMAGELIST, 0, reinterpret_cast<LPARAM>(himl));
        if (m_customImages != nullptr)
            ImageList_Destroy(m_customImages); // only after the new list is installed
        m_customImages = himl;
        himl = nullptr;
        DestroyMenuBitmaps();
        m_menuBitmaps = std::move(bitmaps);
        bitmaps.clear();
        FitToolbarBand();
        ::InvalidateRect(m_hWndMainToolBar, nullptr, TRUE);
        return true;
    }
    catch (...)
    {
        if (himl != nullptr)
            ImageList_Destroy(himl);
        for (const auto& bitmap : bitmaps)
            DeleteObject(bitmap.second);
        return false;
    }
}

bool CMainFrame::ApplyIconSet(const std::wstring& name)
{
    try
    {
        const auto setDir = ToolbarIconSet::ResolveSetDir(GetIconSetRoots(), name);
        if (!setDir)
            return false;
        // Jeu double (dark/light) : variante du mode courant ; sans variante (ou en High Contrast) = icones embarquees.
        const ThemeKind kind = ThemeManager::Get().Kind();
        const auto iconDir = ToolbarIconSet::ResolveVariantDir(*setDir, kind);
        if (!BuildIcons(iconDir))
            return false;
        m_appliedIconSet = name;
        m_iconSetKind = kind;
        ApplyApplicationIcon(iconDir);
        return true;
    }
    catch (...)
    {
        return false;
    }
}

void CMainFrame::ApplyDefaultIconSet()
{
    BuildIcons(std::nullopt);
    m_appliedIconSet.clear();
    ApplyApplicationIcon(std::nullopt);
}

// The application icon (window, taskbar, Alt+Tab, tray): IDR_MAINFRAME.ico of the icon set in place, else of the res directory next to
// the exe (then of the user profile), else the embedded icon. A missing or unreadable file is not an error.
void CMainFrame::ApplyApplicationIcon(const std::optional<std::filesystem::path>& iconDir)
{
    try
    {
        const UINT dpi = Win32::GetDpiForWindow(*this);
        std::optional<std::filesystem::path> file;
        if (iconDir)
            file = ToolbarIconSet::ResolveIcon(*iconDir, kApplicationIconName);
        for (const auto& root : GetIconSetRoots())
        {
            if (!file)
                file = ToolbarIconSet::ResolveIcon(root, kApplicationIconName);
        }
        auto load = [&](int size) -> HICON {
            HICON icon = nullptr;
            if (file)
                icon = static_cast<HICON>(LoadImageW(nullptr, file->c_str(), IMAGE_ICON, size, size, LR_LOADFROMFILE));
            if (icon == nullptr)
                icon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDR_MAINFRAME), IMAGE_ICON, size, size, LR_DEFAULTCOLOR));
            return icon;
        };
        // 32 and 16 pixels at 96 DPI (SM_CXICON, SM_CXSMICON), scaled to the DPI of the window
        HICON bigIcon = load(MulDiv(32, static_cast<int>(dpi), 96));
        HICON smallIcon = load(MulDiv(16, static_cast<int>(dpi), 96));
        if (bigIcon == nullptr || smallIcon == nullptr)
        {
            if (bigIcon != nullptr)
                DestroyIcon(bigIcon);
            if (smallIcon != nullptr)
                DestroyIcon(smallIcon);
            return;
        }
        SetIcon(bigIcon, TRUE);
        SetIcon(smallIcon, FALSE);
        if (m_notifyIconData.cbSize != 0u)
        {
            m_notifyIconData.hIcon = smallIcon;
            Shell_NotifyIcon(NIM_MODIFY, &m_notifyIconData);
        }
        DestroyApplicationIcons(); // the window and the tray use the new ones now
        m_appIconBig = bigIcon;
        m_appIconSmall = smallIcon;
    }
    catch (...)
    {
    }
}

void CMainFrame::DestroyApplicationIcons()
{
    if (m_appIconBig != nullptr)
        DestroyIcon(m_appIconBig);
    if (m_appIconSmall != nullptr)
        DestroyIcon(m_appIconSmall);
    m_appIconBig = nullptr;
    m_appIconSmall = nullptr;
}

// The DPI changed: same set, same variant, new size. A set that cannot be loaded anymore gives way to the built-in icons.
void CMainFrame::ReapplyIconSet()
{
    if (m_appliedIconSet.empty() || !ApplyIconSet(m_appliedIconSet))
        ApplyDefaultIconSet();
}

void CMainFrame::DestroyMenuBitmaps()
{
    for (const auto& bitmap : m_menuBitmaps)
        DeleteObject(bitmap.second);
    m_menuBitmaps.clear();
}

// Sets the cached bitmap of every item whose command has one, in the menu and recursively in its submenus. The other items are
// left as they are.
void CMainFrame::ApplyMenuIcons(HMENU menu) const
{
    if (menu == nullptr || m_menuBitmaps.empty())
        return;
    const int count = ::GetMenuItemCount(menu);
    for (int i = 0; i < count; ++i)
    {
        if (HMENU submenu = ::GetSubMenu(menu, i))
            ApplyMenuIcons(submenu);
        const auto it = m_menuBitmaps.find(::GetMenuItemID(menu, i));
        if (it == m_menuBitmaps.end())
            continue;
        MENUITEMINFOW info = {};
        info.cbSize = sizeof(info);
        info.fMask = MIIM_BITMAP;
        info.hbmpItem = it->second;
        ::SetMenuItemInfoW(menu, static_cast<UINT>(i), TRUE, &info);
    }
}

// Called from OnDestroy: the toolbar child still exists, so detach the lists before destroying them.
void CMainFrame::DestroyIconSetImages()
{
    if (::IsWindow(m_hWndMainToolBar))
        ::SendMessage(m_hWndMainToolBar, TB_SETIMAGELIST, 0, 0);
    if (m_customImages != nullptr)
    {
        ImageList_Destroy(m_customImages);
        m_customImages = nullptr;
    }
    if (m_builtinImages != nullptr)
    {
        ImageList_Destroy(m_builtinImages);
        m_builtinImages = nullptr;
    }
    DestroyMenuBitmaps();
    DestroyApplicationIcons();
}
// Rebuilds the "Icon Set" submenu each time it opens. Always lets the message through: CUpdateUI and the command bar
// rely on it to refresh the checks and grays of every other menu.
LRESULT CMainFrame::OnInitMenuPopup(UINT /*uMsg*/, WPARAM wParam, LPARAM /*lParam*/, BOOL& bHandled)
{
    bHandled = FALSE;
    if (m_iconSetMenu == nullptr || reinterpret_cast<HMENU>(wParam) != m_iconSetMenu)
        return 0;
    try
    {
        CMenuHandle menu(m_iconSetMenu);
        while (menu.GetMenuItemCount() > 0)
            menu.RemoveMenu(0, MF_BYPOSITION);

        const UINT state = m_importing ? MF_GRAYED : MF_ENABLED;
        menu.AppendMenu(MF_STRING | state, ID_ICONSET_DEFAULT, L"Default (built-in)");
        m_menuIconSets = ToolbarIconSet::ListSets(GetIconSetRoots());
        UINT checked = ID_ICONSET_DEFAULT;
        for (size_t i = 0; i < m_menuIconSets.size(); ++i)
        {
            const UINT id = ID_ICONSET_FIRST + static_cast<UINT>(i);
            menu.AppendMenu(MF_STRING | state, id, m_menuIconSets[i].c_str());
            if (!m_appliedIconSet.empty() && _wcsicmp(m_menuIconSets[i].c_str(), m_appliedIconSet.c_str()) == 0)
                checked = id;
        }
        menu.CheckMenuRadioItem(ID_ICONSET_DEFAULT, ID_ICONSET_LAST, checked, MF_BYCOMMAND);
        menu.AppendMenu(MF_SEPARATOR);
        menu.AppendMenu(MF_STRING | state, ID_ICONSET_ADD_ARCHIVE, L"Add from archive...");
    }
    catch (...)
    {
    }
    return 0;
}

void CMainFrame::OnIconSetDefault(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    ApplyDefaultIconSet();
    m_requestedIconSet.clear();
    SaveIconSetSetting();
}

void CMainFrame::OnIconSetRange(UINT /*uNotifyCode*/, int nID, CWindow /*wndCtl*/)
{
    const size_t index = static_cast<size_t>(nID - ID_ICONSET_FIRST);
    if (index >= m_menuIconSets.size() || m_importing)
        return;
    const std::wstring name = m_menuIconSets[index];
    if (ApplyIconSet(name))
    {
        m_requestedIconSet = name;
        SaveIconSetSetting();
    }
    else
    {
        DarkMessageBox::Show(*this, L"This icon set could not be loaded.", L"DebugView++", MB_ICONWARNING | MB_OK);
    }
}

namespace {

// Posted by the worker thread; the receiving window owns it.
struct IconSetImportOutcome
{
    ImportResult result;
    std::wstring name;
};

} // namespace

void CMainFrame::OnIconSetAddArchive(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    if (m_importing)
        return;
    try
    {
        FileDialogOptions options;
        options.filter = L"Icon set archives (*.zip;*.7z)\0*.zip;*.7z\0All files (*.*)\0*.*\0\0";
        const std::wstring archiveFile = OpenFileName(m_hWnd, options);
        if (archiveFile.empty())
            return;

        const auto roots = GetIconSetRoots();
        std::filesystem::path archive(archiveFile);
        std::wstring name = archive.stem().wstring();
        while (ToolbarIconSet::ValidateNewSetName(name, roots) != ToolbarIconSet::NameCheck::Ok)
        {
            CIconSetNameDlg nameDlg(name, roots);
            if (nameDlg.DoModal(m_hWnd) != IDOK)
                return;
            name = nameDlg.GetName();
        }

        auto job = std::make_shared<IconSetImportJob>();
        job->archive = std::move(archive);
        job->roots = roots;
        job->name = name;
        for (const auto& command : GetIconCommands())
            job->expected.push_back(command.name);
        for (const auto& command : GetMenuIconCommands())
            job->optional.push_back(command.name);
        job->optional.push_back(kApplicationIconName);
        job->hwnd = m_hWnd;
        m_importJob = job;
        m_importing = true;

        std::thread([job] {
            auto* outcome = new IconSetImportOutcome;
            outcome->name = job->name;
            try
            {
                outcome->result = ImportArchive(job->archive, job->roots, job->name, job->expected, job->cancel, job->optional);
            }
            catch (...)
            {
                outcome->result = ImportResult{};
                outcome->result.error = L"Unexpected error while importing the archive.";
            }
            if (!::IsWindow(job->hwnd) || !::PostMessageW(job->hwnd, WM_ICONSET_IMPORTED, 0, reinterpret_cast<LPARAM>(outcome)))
                delete outcome; // nobody will receive it
        }).detach();
    }
    catch (...)
    {
        m_importing = false;
        m_importJob.reset();
        DarkMessageBox::Show(*this, L"The import could not be started.", L"DebugView++", MB_ICONWARNING | MB_OK);
    }
}

LRESULT CMainFrame::OnIconSetImported(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM lParam, BOOL& /*bHandled*/)
{
    std::unique_ptr<IconSetImportOutcome> outcome(reinterpret_cast<IconSetImportOutcome*>(lParam));
    m_importing = false;
    m_importJob.reset();
    if (!outcome)
        return 0;

    const auto& result = outcome->result;
    if (!result.ok)
    {
        DarkMessageBox::Show(*this, (L"The icon set could not be imported: " + result.error).c_str(), L"DebugView++", MB_ICONWARNING | MB_OK);
        return 0;
    }

    std::wstring message;
    if (ApplyIconSet(outcome->name))
    {
        m_requestedIconSet = outcome->name;
        SaveIconSetSetting();
        const auto roots = GetIconSetRoots();
        const bool nextToExe = !roots.empty() && result.rootUsed == roots.front();
        message = L"Icon set '" + outcome->name + L"' installed " + (nextToExe ? L"next to the executable." : L"in your user profile.");
    }
    else
    {
        message = L"Icon set '" + outcome->name + L"' was imported but could not be applied.";
    }
    if (!result.missing.empty())
    {
        message += L"\n\n" + std::to_wstring(result.imported - result.importedOptional) + L" of " + std::to_wstring(result.imported - result.importedOptional + result.missing.size()) +
                   L" icons imported; the others use the built-in icons.";
    }
    DarkMessageBox::Show(*this, message.c_str(), L"DebugView++", MB_ICONINFORMATION | MB_OK);
    return 0;
}

bool CMainFrame::FindNext(const std::wstring& text)
{
    if (text.empty())
    {
        // Empty text: clear highlight silently (no beep)
        if (GetViewCount() > 0)
            GetView().SetHighlightText(L"");
        return false;
    }
    bool found = GetView().FindNext(text);
    if (!found)
    {
        MessageBeep(MB_ICONASTERISK);
    }
    return found;
}

bool CMainFrame::FindPrevious(const std::wstring& text)
{
    bool found = GetView().FindPrevious(text);
    if (!found)
    {
        MessageBeep(MB_ICONASTERISK);
    }
    return found;
}

void CMainFrame::OnQuickFilterChanged()
{
    if (GetViewCount() > 0)
        GetView().SetQuickFilter(m_filterBar.GetState());
}

void CMainFrame::SyncFilterBarFromCurrentView()
{
    if (GetViewCount() > 0)
    {
        m_filterBar.Enable(true);
        m_filterBar.SetState(GetView().GetQuickFilter());
    }
    else
    {
        m_filterBar.SetState(QuickFilterState{});
        m_filterBar.Enable(false);
    }
}

bool CMainFrame::SendEnterToProcesses()
{
    return m_logSources.SendEnterToProcessReaders() > 0;
}

void CMainFrame::SetSearchStatus(const wchar_t* state, const std::wstring& text)
{
    m_searchStatus = wstringbuilder() << state << L": \"" << text << L"\"";
    m_searchStatusHighlight = GetView().GetHighlightText();
    SetStatusBarPaneText(ID_DEFAULT_PANE, m_searchStatus);
    m_statusBar.UpdateWindow(); // a search blocks the message loop, so make sure it is painted now
}

void CMainFrame::AddFilterView()
{
    ++m_filterNr;
    CFilterDlg dlg(wstringbuilder() << L"View " << m_filterNr);
    if (dlg.DoModal() != IDOK)
    {
        return;
    }

    AddFilterView(dlg.GetName(), dlg.GetFilters());
    SaveSettings();
}

void CMainFrame::AddFilterView(const std::wstring& name, const LogFilter& filter)
{
    AddFilterView(std::make_shared<CLogView>(name, *this, m_logFile, filter));
}

void CMainFrame::AddFilterView(std::shared_ptr<CLogView> logview)
{
    auto pTabItem = std::make_unique<SelectedTabItem>();
    pTabItem->Create(*this);

    logview->Create(pTabItem->GetLogViewParent(), rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN);
    if (logview && logview->IsWindow())
        logview->RefreshThemeResources();
    logview->SetFont(m_hFont.get());

    pTabItem->SetText(logview->GetName().c_str());
    pTabItem->SetView(logview);

    // Insert before the "+" sentinel (or at end if not yet added)
    int newIndex = GetViewCount();

    // notice: InsertItem takes ownership of the raw pointer, DeleteItem calls delete
    GetTabCtrl().InsertItem(newIndex, pTabItem.release());
    GetTabCtrl().SetCurSel(newIndex);
    ShowTabControl();

    if (!m_plusTabAdded)
        AddPlusTab();
}

LRESULT CMainFrame::OnBeginTabDrag(NMHDR* pnmh)
{
    auto& nmhdr = *reinterpret_cast<NMCTCITEM*>(pnmh);

    return static_cast<LRESULT>(nmhdr.iItem >= GetViewCount());
}

LRESULT CMainFrame::OnChangeTab(NMHDR* pnmh)
{
    SetMsgHandled(win32::False);

    auto& nmhdr = *reinterpret_cast<NMCTC2ITEMS*>(pnmh);

    // Sync FilterBar BEFORE the m_linkViews early return so it always updates
    SyncFilterBarFromCurrentView();

    if (!m_linkViews || nmhdr.iItem1 == nmhdr.iItem2 || nmhdr.iItem1 < 0 || nmhdr.iItem1 >= GetViewCount() || nmhdr.iItem2 < 0 ||
        nmhdr.iItem2 >= GetViewCount())
    {
        return 0;
    }

    int line = GetView(nmhdr.iItem1).GetFocusLine();
    GetView(nmhdr.iItem2).SetFocusLine(line);

    return 0;
}

LRESULT CMainFrame::OnCloseTab(NMHDR* pnmh)
{
    auto& nmhdr = *reinterpret_cast<NMCTCITEM*>(pnmh);
    CloseView(nmhdr.iItem);
    SyncFilterBarFromCurrentView();
    return 0;
}

LRESULT CMainFrame::OnDeleteTab(NMHDR* pnmh)
{
    auto& nmhdr = *reinterpret_cast<NMCTCITEM*>(pnmh);

    if (nmhdr.iItem >= 0 && nmhdr.iItem < GetViewCount())
    {
        GetView(nmhdr.iItem).DestroyWindow();
    }

    return FALSE;
}

void CMainFrame::OnFileNewTab(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    AddFilterView();
}

void CMainFrame::SaveLogFile(const std::wstring& filename)
{
    UISetText(0, WStr(wstringbuilder() << "Saving " << filename));
    Win32::ScopedCursor cursor(::LoadCursor(nullptr, IDC_WAIT));

    std::ofstream fs;
    OpenLogFile(fs, filename);
    int count = m_logFile.EndIndex();
    for (int i = m_logFile.BeginIndex(); i < count; ++i)
    {
        auto msg = m_logFile[i];
        WriteLogFileMessage(fs, msg.time, msg.systemTime, msg.processId, msg.processName, msg.text);
    }
    fs.close();
    if (!fs)
    {
        Win32::ThrowLastError(filename);
    }

    m_logFileName = filename;
    UpdateStatusBar();
}

void CMainFrame::SaveViewFile(const std::wstring& filename)
{
    UISetText(0, WStr(wstringbuilder() << "Saving view to " << filename));
    Win32::ScopedCursor cursor(::LoadCursor(nullptr, IDC_WAIT));
    GetView().Save(filename);
    m_txtFileName = filename;
    UpdateStatusBar();
}

void CMainFrame::SaveViewSelection(const std::wstring& filename)
{
    UISetText(0, WStr(wstringbuilder() << "Saving selection to " << filename));
    Win32::ScopedCursor cursor(::LoadCursor(nullptr, IDC_WAIT));
    GetView().SaveSelection(filename);
    m_txtFileName = filename;
    UpdateStatusBar();
}
void CMainFrame::LoadConfiguration(const std::wstring& fileName)
{
    SessionConfig config;
    try
    {
        std::string message;
        config = LoadSessionFile(std::filesystem::path(fileName), message);
        if (!message.empty())
        {
            m_logSources.AddMessage(message);
        }
    }
    catch (const std::exception& ex)
    {
        DarkMessageBox::Show(*this, WStr(std::string(ex.what())), L"Load View Configuration", MB_ICONERROR | MB_OK);
        return;
    }

    m_logSources.SetAutoNewLine(config.autoNewline);
    m_linkViews = config.linkViews;

    const auto& views = config.views;
    for (int i = 0; i < static_cast<int>(views.size()); ++i)
    {
        if (i >= GetViewCount())
        {
            AddFilterView(WStr(views[i].name), views[i].filters);
        }
        else
        {
            GetView(i).SetFilters(views[i].filters);
        }

        auto& logView = GetView(i);
        logView.SetClockTime(views[i].clockTime);
        logView.SetViewProcessColors(views[i].processColors);
        if (views[i].columns)
        {
            logView.ReadColumns(*views[i].columns, config.dpi ? static_cast<UINT>(*config.dpi) : 0);
        }
    }

    // a file without views leaves the views as they are
    int i = GetViewCount();
    auto size = static_cast<int>(views.size());
    while (i > size && size > 0)
    {
        --i;
        CloseView(i);
    }

    std::vector<SourceInfo> sourceInfos;
    for (const auto& source : config.sources)
    {
        SourceInfo sourceInfo(WStr(source.description), source.type);
        sourceInfo.address = WStr(source.address).str();
        sourceInfo.port = source.port;
        sourceInfo.enabled = source.enabled;
        sourceInfos.push_back(sourceInfo);
    }
    UpdateLogSources(sourceInfos);
    m_sourceInfos = sourceInfos;
}

void CMainFrame::SaveConfiguration(const std::wstring& fileName)
{
    SessionConfig config;
    config.autoNewline = m_logSources.GetAutoNewLine();
    config.linkViews = m_linkViews;
    config.dpi = static_cast<int>(m_dpi); // the widths of the columns are in pixels

    int views = GetViewCount();
    for (int i = 0; i < views; ++i)
    {
        auto& logView = GetView(i);
        ViewConfig view;
        view.name = Str(logView.GetName()).str();
        view.clockTime = logView.GetClockTime();
        view.processColors = logView.GetViewProcessColors();
        view.filters = logView.GetFilters();
        view.columns = MakeColumnConfigs(logView.GetColumns());
        config.views.push_back(std::move(view));
    }

    for (const auto& sourceInfo : m_sourceInfos)
    {
        SourceConfig source;
        source.enabled = sourceInfo.enabled;
        source.description = Str(sourceInfo.description).str();
        source.type = sourceInfo.type;
        source.address = Str(sourceInfo.address).str();
        source.port = sourceInfo.port;
        config.sources.push_back(std::move(source));
    }

    try
    {
        SaveSessionFile(std::filesystem::path(fileName), config);
    }
    catch (const std::exception& ex)
    {
        DarkMessageBox::Show(*this, WStr(std::string(ex.what())), L"Save View Configuration", MB_ICONERROR | MB_OK);
    }
}

void CMainFrame::OnFileOpen(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    FileDialogOptions options;
    options.title = L"Load Log File";
    options.defaultExtension = L".dblog";
    options.initialPath = m_logFileName;
    options.filter =
        L"DebugView++ Log Files (*.dblog)\0*.dblog\0"
        L"DebugView Log Files (*.log)\0*.log\0"
        L"All Files (*.*)\0*.*\0\0";
    const auto result = ShowFileDialog(false, m_hWnd, options, L"Keep file open");
    if (!result.path.empty())
    {
        Load(result.path, result.keepOpen);
    }
}

void CMainFrame::Run(const std::wstring& pathName)
{
    if (!pathName.empty())
    {
        m_runDlg.SetPathName(pathName);
    }

    if (m_runDlg.DoModal() == IDOK)
    {
        m_logSources.AddProcessReader(m_runDlg.GetPathName(), m_runDlg.GetArguments());
    }
}

void CMainFrame::OnFileRun(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    Run();
}

void CMainFrame::Load(const std::wstring& filename, bool keeptailing)
{
    SetTitle(filename);
    ClearLog();
    m_logSources.AddAnyFileReader(WStr(std::filesystem::path(filename).filename().string()), keeptailing);
}

void CMainFrame::SetTitle(const std::wstring& title)
{
    std::wstring windowText = title.empty() ? m_applicationName : L"[" + title + L"] - " + m_applicationName;
    SetWindowText(windowText.c_str());
}

void CMainFrame::Load(HANDLE hFile)
{
    hstream file(hFile);
    FILETIME ft = Win32::GetSystemTimeAsFileTime();
    Load(file, "", ft);
}

void CMainFrame::Load(std::istream& file, const std::string& name, FILETIME fileTime)
{
    Win32::ScopedCursor cursor(::LoadCursor(nullptr, IDC_WAIT));

    ClearLog();

    Line line(0.0);
    line.processName = name;
    line.systemTime = fileTime;
    while (ReadLogFileMessage(file, line))
    {
        AddMessage(Message(line.time, line.systemTime, line.pid, line.processName, line.message));
    }
}

// Delays every process that calls OutputDebugString() by the given time, see DBWinReader::SetDelay
void CMainFrame::SetDelay(std::chrono::milliseconds delay)
{
    m_delay = delay;
    if (m_pLocalReader != nullptr)
    {
        m_pLocalReader->SetDelay(delay);
    }
    if (m_pGlobalReader != nullptr)
    {
        m_pGlobalReader->SetDelay(delay);
    }
}

void CMainFrame::SetSelectTabByName(const std::wstring& tabName)
{
    const int views = GetViewCount();
    for (int i = 0; i < views; ++i)
    {
        if (GetView(i).GetName() == tabName)
        {
            GetTabCtrl().SetCurSel(i);
            break;
        }
    }
}

void CMainFrame::CapturePipe(HANDLE hPipe)
{
    m_logSources.AddPipeReader(Win32::GetParentProcessId(), hPipe);
}

void CMainFrame::OnFileExit(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    PostMessage(WM_CLOSE);
}

void CMainFrame::OnFileSaveLog(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    FileDialogOptions options;
    options.title = L"Save all messages in memory buffer";
    options.defaultExtension = L".dblog";
    options.initialPath = m_logFileName;
    options.filter =
        L"DebugView++ Log Files (*.dblog)\0*.dblog\0"
        L"All Files (*.*)\0*.*\0\0";
    const std::wstring fileName = SaveFileName(m_hWnd, options);
    if (!fileName.empty())
    {
        SaveLogFile(fileName);
    }
}

void CMainFrame::OnFileSaveView(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    FileDialogOptions options;
    options.title = L"Save the messages in the current view";
    options.defaultExtension = L".dblog";
    options.initialPath = m_txtFileName;
    options.filter =
        L"DebugView++ Log Files (*.dblog)\0*.dblog\0"
        L"All Files (*.*)\0*.*\0\0";
    const std::wstring fileName = SaveFileName(m_hWnd, options);
    if (!fileName.empty())
    {
        SaveViewFile(fileName);
    }
}

void CMainFrame::OnFileSaveViewSelection(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    FileDialogOptions options;
    options.title = L"Save the messages selected in the current view";
    options.defaultExtension = L".dblog";
    options.initialPath = m_txtFileName;
    options.filter =
        L"DebugView++ Log Files (*.dblog)\0*.dblog\0"
        L"All Files (*.*)\0*.*\0\0";
    const std::wstring fileName = SaveFileName(m_hWnd, options);
    if (!fileName.empty())
    {
        SaveViewSelection(fileName);
    }
}

void CMainFrame::OnFileLoadConfiguration(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    FileDialogOptions options;
    options.title = L"Load View Configuration";
    options.defaultExtension = L".dbconf";
    options.initialPath = m_configFileName;
    options.filter = L"DebugView++ Configuration Files (*.dbconf)\0*.dbconf\0\0";
    const std::wstring fileName = OpenFileName(m_hWnd, options);
    if (!fileName.empty())
    {
        LoadConfiguration(fileName);
    }
}

void CMainFrame::OnFileSaveConfiguration(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    FileDialogOptions options;
    options.title = L"Save View Configuration";
    options.defaultExtension = L".dbconf";
    options.initialPath = m_configFileName;
    options.filter = L"DebugView++ Configuration Files (*.dbconf)\0*.dbconf\0\0";
    const std::wstring fileName = SaveFileName(m_hWnd, options);
    if (!fileName.empty())
    {
        SaveConfiguration(fileName);
    }
}

void CMainFrame::ClearLog()
{
    m_logFile.Clear();
    m_logSources.ResetTimer();
    int views = GetViewCount();
    for (int i = 0; i < views; ++i)
    {
        GetView(i).Clear();
    }
    UpdateStatusBar();
}

void CMainFrame::OnLogClear(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    ClearLog();
}

void CMainFrame::OnLogCrop(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    auto selection = GetView().GetSelectedRange();
    if (selection.count < 2)
    {
        return;
    }

    LogFile temp;
    temp.Append(m_logFile, selection.beginLine, selection.endLine);
    std::swap(temp, m_logFile);

    m_logSources.ResetTimer();
    int views = GetViewCount();
    for (int i = 0; i < views; ++i)
    {
        auto& view = GetView(i);
        view.Clear();
        view.ResetToLine(0);
    }
    UpdateStatusBar();
}

void CMainFrame::OnLinkViews(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    m_linkViews = !m_linkViews;
}

void CMainFrame::OnAutoNewline(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    m_logSources.SetAutoNewLine(!m_logSources.GetAutoNewLine());
}

void CMainFrame::OnProcessPrefix(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    m_logSources.SetProcessPrefix(!m_logSources.GetProcessPrefix());
}

void CMainFrame::OnHide(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    m_hide = !m_hide;
}

bool CMainFrame::GetAlwaysOnTop() const
{
    return (GetWindowLong(GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
}

void CMainFrame::SetAlwaysOnTop(bool value)
{
    SetWindowPos(value ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
}

void CMainFrame::OnAlwaysOnTop(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    SetAlwaysOnTop(!GetAlwaysOnTop());
}

void CMainFrame::OnOptionsThemeAuto(UINT, int, CWindow)
{
    ThemeManager::Get().SetOverride(ThemeOverride::Auto);
    SaveThemeOverride(ThemeOverride::Auto);
}

void CMainFrame::OnOptionsThemeDark(UINT, int, CWindow)
{
    ThemeManager::Get().SetOverride(ThemeOverride::ForceDark);
    SaveThemeOverride(ThemeOverride::ForceDark);
}

void CMainFrame::OnOptionsThemeLight(UINT, int, CWindow)
{
    ThemeManager::Get().SetOverride(ThemeOverride::ForceLight);
    SaveThemeOverride(ThemeOverride::ForceLight);
}

void CMainFrame::OnSettingChange(UINT uFlags, LPCTSTR lpszSection)
{
    bool isHCChange = (uFlags == SPI_SETHIGHCONTRAST);
    bool isExplicitTheme = (lpszSection != nullptr)
        && ((wcscmp(lpszSection, L"ImmersiveColorSet") == 0)
         || (wcscmp(lpszSection, L"WindowsThemeElement") == 0));

    ThemeRefreshReason reason = isHCChange
        ? ThemeRefreshReason::HighContrastChanged
        : isExplicitTheme
            ? ThemeRefreshReason::SystemThemeChanged
            : ThemeRefreshReason::None; // nullptr et autres : pas de refresh inutile

    if (reason != ThemeRefreshReason::None)
        ThemeManager::Get().RequestRefresh(reason);
    // Conserver le traitement WTL de base
    SetMsgHandled(FALSE);
}

void CMainFrame::OnThemeChanged()
{
    ThemeManager::Get().RequestRefresh(ThemeRefreshReason::NativeThemeChanged);
    SetMsgHandled(FALSE);
}

void CMainFrame::OnSysColorChange()
{
    ThemeManager::Get().RequestRefresh(ThemeRefreshReason::SystemColorsChanged);
    // Transmettre aux contrôles communs (après vérification IsWindow) — Windows ne
    // transmet WM_SYSCOLORCHANGE qu'aux fenetres de haut niveau, chaque controle
    // commun enfant doit le recevoir explicitement.
    for (int i = 0; i < GetViewCount(); ++i)
        if (GetView(i).IsWindow()) GetView(i).SendMessage(WM_SYSCOLORCHANGE);
    if (m_filterBar.IsWindow()) m_filterBar.SendMessage(WM_SYSCOLORCHANGE);
    if (m_findDlg.IsWindow())   m_findDlg.SendMessage(WM_SYSCOLORCHANGE);
    if (m_cmdBar.IsWindow())    m_cmdBar.SendMessage(WM_SYSCOLORCHANGE);
    if (m_statusBar.IsWindow()) m_statusBar.SendMessage(WM_SYSCOLORCHANGE);
    if (GetTabCtrl().IsWindow()) GetTabCtrl().SendMessage(WM_SYSCOLORCHANGE);
    SetMsgHandled(FALSE);
}

void CMainFrame::OnActivateApp(BOOL fActivate, DWORD)
{
    if (fActivate)
        ThemeManager::Get().RequestRefresh(ThemeRefreshReason::ActivationProbe);
    SetMsgHandled(FALSE);
}

void CMainFrame::ApplyRebarTheme()
{
    if (!::IsWindow(m_hWndToolBar))
        return;

    const bool dark = ThemeManager::Get().IsDark();
    const COLORREF bkColor = dark ? Colors::ChromeBackground() : ::GetSysColor(COLOR_WINDOW);
    const COLORREF textColor = dark ? Colors::Text() : ::GetSysColor(COLOR_BTNTEXT);

    // RB_SETBKCOLOR est ignoré lorsque le ReBar utilise les styles visuels (doc
    // Microsoft RB_SETBKCOLOR) — le style visuel du ReBar lui-même reste donc
    // désactivé en permanence (Dark ET Light), pour un fond de chrome uniforme
    // avec le reste de l'appli plutôt que le gris/lavande natif Windows visible
    // en Light. Sans impact sur les boutons/cases à cocher : ce sont des HWND
    // enfants séparés qui gèrent leur propre style visuel indépendamment du ReBar.
    ::SetWindowTheme(m_hWndToolBar, L"", L"");
    ::SendMessage(m_hWndToolBar, RB_SETBKCOLOR, 0, static_cast<LPARAM>(bkColor));
    ::SendMessage(m_hWndToolBar, RB_SETTEXTCOLOR, 0, static_cast<LPARAM>(textColor));

    // RB_SETBKCOLOR (doc Microsoft) ne s'applique qu'aux bandes ajoutées APRES son
    // envoi — les bandes "Find: "/"Filter: " sont créées dans OnCreate avant le
    // premier ApplyRebarTheme (déclenché par ThemeManager::Attach), donc leur fond
    // de légende reste figé au blanc d'origine sans ce forçage explicite par bande.
    // Restreint à ces deux bandes précises : contrairement à RB_SETBKCOLOR,
    // RBBIM_COLORS n'est pas ignoré sous les styles visuels — l'appliquer à la
    // bande toolbar (boutons/cases à cocher) désaligne son fond du rendu par
    // style visuel réel des contrôles enfants, visible comme des zones grises
    // entre les cases à cocher et les boutons.
    CReBarCtrl rebar(m_hWndToolBar);
    const int bandCount = rebar.GetBandCount();
    for (int i = 0; i < bandCount; ++i)
    {
        REBARBANDINFO info = {};
        info.cbSize = sizeof(info);
        info.fMask = RBBIM_CHILD;
        rebar.GetBandInfo(i, &info);
        if (info.hwndChild != m_findDlg.m_hWnd && info.hwndChild != m_filterBar.m_hWnd)
            continue;

        REBARBANDINFO rbbi = {};
        rbbi.cbSize = sizeof(rbbi);
        rbbi.fMask = RBBIM_COLORS;
        rbbi.clrFore = textColor;
        rbbi.clrBack = bkColor;
        rebar.SetBandInfo(i, &rbbi);
    }

    // Pas de RedrawWindow ici — l'invalidation est unique et centralisée
    // en fin de CMainFrame::OnThemeRefresh().
}

void CMainFrame::RecreateStatusBarBrush()
{
    if (m_statusBarBrush) { DeleteObject(m_statusBarBrush); m_statusBarBrush = nullptr; }
    if (m_statusBar.IsWindow())
        m_statusBarBrush = CreateSolidBrush(Colors::ChromeBackground());
}

void CMainFrame::SetStatusBarPaneText(int paneIndex, const std::wstring& text)
{
    if (paneIndex < 0 || paneIndex >= static_cast<int>(m_statusBarPaneText.size()))
        return;
    if (!m_hWndStatusBar || !::IsWindow(m_hWndStatusBar))
        return;

    bool dark = ThemeManager::Get().IsDark();

    // UpdateStatusBar() est appele a chaque OnIdle() (donc tres frequemment, surtout en
    // capture active) meme quand rien n'a change — sans cette garde, chaque appel renvoie
    // SB_SETTEXT (et donc un repaint) pour les 5 panes, causant un flicker visible dans les
    // deux themes, independamment du rendu owner-draw. Suivi par pane (pas un bool partage) :
    // sinon le premier pane traite met a jour un flag commun, faisant croire aux panes
    // suivants que leur propre style SBT_OWNERDRAW est deja a jour alors qu'il ne l'a
    // jamais ete — ils restent alors bloques sur l'ancien style apres un changement de theme.
    if (m_statusBarPaneText[paneIndex] == text && m_statusBarPaneOwnerDraw[paneIndex] == dark)
        return;

    m_statusBarPaneText[paneIndex] = text;
    m_statusBarPaneOwnerDraw[paneIndex] = dark;

    UINT style = dark ? SBT_OWNERDRAW : 0;
    ::SendMessage(m_hWndStatusBar, SB_SETTEXT,
                  static_cast<WPARAM>(paneIndex) | style,
                  dark ? static_cast<LPARAM>(paneIndex) : reinterpret_cast<LPARAM>(text.c_str()));
}

void CMainFrame::OnDrawItem(UINT /*nIDCtl*/, LPDRAWITEMSTRUCT lpDrawItemStruct)
{
    // MSG_WM_DRAWITEM force bHandled=TRUE avant cet appel : pour tout WM_DRAWITEM qui ne
    // nous concerne pas (ex. les lignes owner-draw de CLogView), il faut explicitement
    // SetMsgHandled(FALSE) pour laisser le message atteindre REFLECT_NOTIFICATIONS() plus
    // bas dans BEGIN_MSG_MAP2(CMainFrame) — sinon il ne redescend jamais vers CLogView.
    if (lpDrawItemStruct->hwndItem != m_hWndStatusBar)
    {
        SetMsgHandled(FALSE);
        return;
    }

    const int paneIndex = static_cast<int>(lpDrawItemStruct->itemID);
    if (paneIndex < 0 || paneIndex >= static_cast<int>(m_statusBarPaneText.size()))
        return;

    CDCHandle dc(lpDrawItemStruct->hDC);
    CRect rc(lpDrawItemStruct->rcItem);

    if (m_statusBarBrush)
        dc.FillRect(&rc, m_statusBarBrush);

    dc.SetBkMode(TRANSPARENT);
    dc.SetTextColor(Colors::Text());

    rc.left += 4;
    rc.right -= 4;
    dc.DrawText(m_statusBarPaneText[paneIndex].c_str(), -1, &rc,
                DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);
}

LRESULT CMainFrame::OnThemeRefresh(UINT, WPARAM, LPARAM, BOOL& bHandled)
{
    bHandled = TRUE;

    // ConsumeRefresh a deja : relu l'env, resolu ThemeKind, reconstruit la palette si
    // necessaire, mis a jour DWM et le mode processus. Renvoie false si rien de visible
    // n'a change (ex. ActivationProbe sur un simple alt-tab sans changement systeme) :
    // on evite alors un refresh complet + redraw synchrone inutiles a chaque focus.
    if (!ThemeManager::Get().ConsumeRefresh())
        return 0;

    // Jeu d'icones a variantes dark/light : recharger la variante du nouveau mode (no-op si le mode n'a pas change).
    if (!m_appliedIconSet.empty() && ThemeManager::Get().Kind() != m_iconSetKind)
        ApplyIconSet(m_appliedIconSet);

    // Toutes les vues — actives et inactives
    for (int i = 0; i < GetViewCount(); ++i)
        if (GetView(i).IsWindow()) GetView(i).RefreshThemeResources();

    // FilterBar and FindDlg are CDarkDialogImpl: they follow the theme through BroadcastThemeRefresh below.

    // ReBar (fond + légendes de bande) — n'invalide pas elle-même, voir plus bas
    ApplyRebarTheme();

    // Status bar
    if (m_statusBar.IsWindow())
        ThemeManager::Get().Compat().ApplyToControl(m_hWndStatusBar, NativeControlRole::StatusBar, ThemeManager::Get().Kind());
    RecreateStatusBarBrush();
    UpdateStatusBar();

    // CommandBar (m_cmdBar) — fenetre proprietaire des popups menu deroulants
    // (TrackPopupMenuEx, atlctrlw.h:2761). Doit etre explicitement opt-in/opt-out au
    // dark mode par fenetre pour que Windows rende ses popups en sombre/clair — le
    // texte de la barre elle-meme est deja correctement themee (Task 7), ceci ne
    // concerne que le contenu qui se deroule au clic.
    if (m_cmdBar.IsWindow())
        ThemeManager::Get().Compat().ApplyToControl(m_cmdBar.m_hWnd, NativeControlRole::Toolbar, ThemeManager::Get().Kind());
    ThemeManager::Get().Compat().RefreshMenus();

    // Toolbar d'icones (Open/Save/Pause/...) — AllowDarkModeForWindow + SetWindowTheme
    // "DarkMode_Explorer" (essai valide empiriquement : survol/presse rendus en gris
    // fonce par le theme natif, sans halo blanc). ApplyToControl seul ne pose pas ce
    // theme pour le role Toolbar (reserve a m_cmdBar, qui a son propre rendu
    // owner-draw) : on l'applique donc explicitement ici, pour cette toolbar precise.
    if (::IsWindow(m_hWndMainToolBar))
    {
        bool dark = ThemeManager::Get().IsDark();
        ThemeManager::Get().Compat().ApplyToControl(m_hWndMainToolBar, NativeControlRole::Toolbar, ThemeManager::Get().Kind());
        ::SetWindowTheme(m_hWndMainToolBar, dark ? L"DarkMode_Explorer" : nullptr, nullptr);
    }

    // Bande d'onglets de vues
    GetTabCtrl().RefreshThemeColors();

    // Non-client area et enfants (RDW_FRAME pour la barre de titre). Pas de
    // RDW_UPDATENOW : un repaint synchrone immediat de toute la hierarchie (avec une
    // LogView potentiellement tres grande) risque un gel visible ; RDW_INVALIDATE
    // laisse la boucle de messages repeindre normalement.
    //
    // Note : un essai de RDW_UPDATENOW conditionnel (uniquement fenetre pas encore
    // visible, au demarrage) pour tenter de corriger un flash clair pendant
    // l'animation d'ouverture DWM a ete tente puis abandonne — constate
    // empiriquement comme aggravant le probleme (le contenu LogView restait blanc
    // beaucoup plus longtemps avant de basculer au theme sombre, au lieu du flash
    // bref precedent). Cause non comprise ; ne pas reintroduire sans investigation
    // plus poussee du mecanisme exact.
    RedrawWindow(nullptr, nullptr,
        RDW_FRAME | RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);

    // the dialogs that are open follow the new theme
    ThemeManager::Get().BroadcastThemeRefresh();

    return 0;
}

bool CMainFrame::IsPaused() const
{
    return m_pLocalReader == nullptr;
}

void CMainFrame::Pause()
{
    SetTitle(L"Paused");
    if (m_pLocalReader != nullptr)
    {
        m_logSources.Remove(m_pLocalReader);
        m_pLocalReader = nullptr;
    }
    if (m_pGlobalReader != nullptr)
    {
        m_logSources.Remove(m_pGlobalReader);
        m_pGlobalReader = nullptr;
    }
    if (m_pKernelReader != nullptr)
    {
        m_logSources.Remove(m_pKernelReader);
        m_pKernelReader = nullptr;
    }
    m_logSources.AddMessage("<stopped>");
}

void CMainFrame::UpdateTitle()
{
    std::wstring title = L"Paused";
    if ((m_pLocalReader != nullptr) && (m_pGlobalReader != nullptr))
    {
        title = L"Capture Win32 & Global Win32 Messages";
    }
    else if (m_pLocalReader != nullptr)
    {
        title = L"Capture Win32";
    }
    else if (m_pGlobalReader != nullptr)
    {
        title = L"Capture Global Win32";
    }
    SetTitle(title);
}

void CMainFrame::Resume()
{
    SetTitle();

    if (m_pLocalReader == nullptr)
    {
        try
        {
            m_pLocalReader = m_logSources.AddDBWinReader(false);
            m_pLocalReader->SetDelay(m_delay);
        }
        catch (std::exception&)
        {
            DarkMessageBox::Show(*this, L"Unable to capture Win32 Messages.\n"
                       L"\n"
                       L"Another DebugView++ (or similar application) might be running.\n",
                m_applicationName.c_str(), MB_ICONERROR | MB_OK);
            return;
        }
    }

    if (m_tryGlobal && m_pGlobalReader == nullptr)
    {
        try
        {
            m_pGlobalReader = m_logSources.AddDBWinReader(true);
            m_pGlobalReader->SetDelay(m_delay);
        }
        catch (std::exception&)
        {
            DarkMessageBox::Show(*this, L"Unable to capture Global Win32 Messages.\n"
                       L"\n"
                       L"Make sure you have appropriate permissions.\n"
                       L"\n"
                       L"You may need to start this application by right-clicking it and selecting\n"
                       L"'Run As Administator' even if you have administrator rights.",
                m_applicationName.c_str(), MB_ICONERROR | MB_OK);
            m_tryGlobal = false;
        }
    }

    if (m_tryKernel && m_pKernelReader == nullptr)
    {
        try
        {
            m_pKernelReader = m_logSources.AddKernelReader();
        }
        catch (std::exception& e)
        {
            const auto message = std::format("Unable to capture Kernel Messages.\n"
                                             "({})\n\n"
                                             "Make sure you have appropriate permissions.\n"
                                             "\n"
                                             "You may need to start this application by right-clicking it and selecting\n"
                                             "'Run As Administator' even if you have administrator rights.",
                e.what());
            DarkMessageBox::Show(*this, WStr(message), m_applicationName.c_str(), MB_ICONERROR | MB_OK);
            m_tryKernel = false;
        }
    }
    m_logSources.AddMessage("<started>");
    UpdateTitle();
}

void CMainFrame::OnLogPause(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    if (IsPaused())
    {
        Resume();
    }
    else
    {
        Pause();
    }
}

void CMainFrame::OnLogDisplayPause(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    auto flushNow = [this]() {
        // Vider la queue LogSources synchronement pour que le message apparaîsse immédiatement
        auto lines = m_logSources.GetLines();
        Lines bucket;
        for (auto&& line : lines)
            bucket.emplace_back(std::move(line));
        if (!bucket.empty())
            ProcessLines(bucket);
    };

    m_displayPaused = !m_displayPaused;

    if (m_displayPaused)
    {
        m_logSources.AddMessage("<display paused>");
        flushNow(); // dispatch avant de freezer l'affichage
    }
    else
    {
        // Compter les messages en attente AVANT d'ajouter le message de reprise
        size_t count = 0;
        for (auto& b : m_incomingMessages) count += b.size();

        m_logSources.AddMessage("<display resumed>");
        flushNow();

        if (!m_incomingMessages.empty())
            m_GuiExecutorClient->CallAfter(0ms, [this] { OnUpdate(); });

        // Tooltip flottant près du curseur
        if (count > 0 && m_floatTip.IsWindow())
        {
            m_floatTipText = std::format(L"{} message{} chargé{}",
                count, count > 1 ? L"s" : L"", count > 1 ? L"s" : L"");

            TOOLINFO ti = {};
            ti.cbSize = sizeof(TOOLINFO);
            ti.hwnd = m_hWnd;
            ti.uId = kResumeTooltipTimer;
            ti.lpszText = const_cast<LPWSTR>(m_floatTipText.c_str());

            m_floatTip.SendMessage(TTM_UPDATETIPTEXT, 0, reinterpret_cast<LPARAM>(&ti));

            POINT pt;
            GetCursorPos(&pt);
            m_floatTip.SendMessage(TTM_TRACKPOSITION, 0, MAKELPARAM(pt.x + 12, pt.y + 12));
            m_floatTip.SendMessage(TTM_TRACKACTIVATE, TRUE, reinterpret_cast<LPARAM>(&ti));
            SetTimer(kResumeTooltipTimer, 3000);
        }
    }
}

void CMainFrame::OnTimer(UINT_PTR nIDEvent)
{
    if (nIDEvent == kResumeTooltipTimer)
    {
        KillTimer(kResumeTooltipTimer);
        if (m_floatTip.IsWindow())
        {
            TOOLINFO ti = {};
            ti.cbSize = sizeof(TOOLINFO);
            ti.hwnd = m_hWnd;
            ti.uId = kResumeTooltipTimer;
            m_floatTip.SendMessage(TTM_TRACKACTIVATE, FALSE, reinterpret_cast<LPARAM>(&ti));
        }
    }
    else if (nIDEvent == kWhatsNewTimer)
    {
        KillTimer(kWhatsNewTimer);
        CWhatsNewDlg dlg;
        dlg.DoModal(*this);
        // Marquer la version comme vue dès que la boîte est fermée
        SaveSettings();
    }
}

void CMainFrame::OnLogGlobal(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    m_tryGlobal = (m_pGlobalReader == nullptr);

    if (m_tryGlobal)
    {
        Resume();
    }
    else
    {
        m_logSources.Remove(m_pGlobalReader);
        m_pGlobalReader = nullptr;
    }
    UpdateTitle();
}

void CMainFrame::WriteDriverFromResource()
{
    const auto resourceData = GetResourceData(IDR_DBGV_DRIVER);
    if (!resourceData)
    {
        m_logSources.AddMessage("Unable to access embedded kernel messages driver");
        return;
    }

    if (FileMatchesData(m_driverLocation, resourceData->pData, resourceData->size))
    {
        return;
    }

    std::error_code ec;
    if (std::filesystem::exists(m_driverLocation, ec) && !ec)
    {
        std::cout << "Existing kernel messages driver differs from embedded resource, replacing " << m_driverLocation << "\n";
        UninstallKernelMessagesDriver();
        RemoveDriver();
    }

    std::cout << "Write " << m_driverLocation << "\n";
    std::ofstream outFile(m_driverLocation.c_str(), std::ios::binary | std::ios::trunc);
    if (outFile)
    {
        outFile.write(resourceData->pData, resourceData->size);
        outFile.close();
    }

    if (!FileMatchesData(m_driverLocation, resourceData->pData, resourceData->size))
    {
        std::cout << "Could not write embedded kernel messages driver to " << m_driverLocation << "\n";
        m_logSources.AddMessage("Unable to access kernel messages driver");
    }
}

void CMainFrame::RemoveDriver()
{
    std::error_code ec;
    std::filesystem::remove(m_driverLocation, ec);
    if (ec)
    {
        std::cout << "Could not delete " << m_driverLocation << ", error=" << ec.value() << "\n";
    }
}

void CMainFrame::OnLogKernel(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    m_tryKernel = (m_pKernelReader == nullptr);

    if (m_tryKernel)
    {
        WriteDriverFromResource();
        Resume();
    }
    else
    {
        m_logSources.Remove(m_pKernelReader);
        m_pKernelReader = nullptr;
    }
    UpdateTitle();
}

void CMainFrame::OnLogKernelVerbose(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    m_verboseKernelMessage = !m_verboseKernelMessage;
    if (m_pKernelReader)
    {
        m_pKernelReader->SetVerbose(m_verboseKernelMessage);
    }
}

void CMainFrame::OnLogKernelPassThrough(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    m_passthroughMode = !m_passthroughMode;
    if (m_pKernelReader)
    {
        m_pKernelReader->SetPassThrough(m_passthroughMode);
    }
}

void CMainFrame::OnLogHistory(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    CHistoryDlg dlg(m_logFile.GetHistorySize(), m_logFile.GetHistorySize() == 0);
    if (dlg.DoModal() == IDOK)
    {
        m_logFile.SetHistorySize(dlg.GetHistorySize());
        int views = GetViewCount();
        for (int i = 0; i < views; ++i)
        {
            auto& view = GetView(i);
            view.BeginUpdate();
            view.TrimToHistory(m_logFile.BeginIndex());
            view.EndUpdate();
        }
        UpdateStatusBar();
    }
}

std::wstring GetExecutionPath()
{
    auto path = std::filesystem::absolute(Win32::GetModuleFilename());
    return path.remove_filename().c_str();
}

void CMainFrame::OnLogDebugviewAgent(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    if (m_pDbgviewReader == nullptr)
    {
        std::string dbgview = stringbuilder() << Win32::GetExecutionPath() << "\\dbgview.exe";
        if (std::filesystem::exists(dbgview.c_str()))
        {
            std::string cmd = stringbuilder() << "start \"\" " << dbgview << " /a";
            system(cmd.c_str());
        }
        else
        {
            m_logSources.AddMessage("dbgview.exe not found");
        }
        m_pDbgviewReader = m_logSources.AddDbgviewReader("127.0.0.1");
    }
    else
    {
        m_logSources.Remove(m_pDbgviewReader);
        m_pDbgviewReader = nullptr;
    }
}

void CMainFrame::OnViewFilter(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    CFilterDlg dlg(GetView().GetName(), GetView().GetFilters());
    if (dlg.DoModal() != IDOK)
    {
        return;
    }

    int tabIdx = GetTabCtrl().GetCurSel();
    GetTabCtrl().GetItem(tabIdx)->SetText(dlg.GetName().c_str());
    GetTabCtrl().UpdateLayout();
    GetTabCtrl().Invalidate();
    GetView().SetName(dlg.GetName());
    GetView().SetFilters(dlg.GetFilters());
    SaveSettings();
}

void CMainFrame::OnViewClose(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    CloseView(GetTabCtrl().GetCurSel());
}

void CMainFrame::OnViewDuplicate(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    auto name = GetView().GetName() + L" (copy)";
    CFilterDlg dlg(name, GetView().GetFilters());
    if (dlg.DoModal() != IDOK)
    {
        return;
    }

    // The new view has to show the lines of the log buffer that match its filters. Filtering the log buffer takes time, if the
    // filters are not changed in the dialog the lines of the view that is copied are used (#284).
    auto& source = GetView();
    auto copy = std::make_shared<CLogView>(dlg.GetName(), *this, m_logFile, dlg.GetFilters());
    if (SameDefinition(dlg.GetFilters(), source.GetFilters()))
    {
        copy->CopyLinesFrom(source);
    }
    AddFilterView(copy);

    SaveSettings();
}

void CMainFrame::OnSources(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    CSourcesDlg dlg(m_sourceInfos);
    if (dlg.DoModal() != IDOK)
    {
        return;
    }

    auto sourceInfos = dlg.GetSourceInfos();
    UpdateLogSources(sourceInfos);

    m_sourceInfos = sourceInfos;
}

void CMainFrame::UpdateLogSources(const std::vector<SourceInfo>& sources)
{
    m_logSources.RemoveSources([this](LogSource* logsource) {
        if (logsource == m_pLocalReader)
        {
            return false;
        }
        if (logsource == m_pGlobalReader)
        {
            return false;
        }
        return true;
    });

    for (auto& sourceInfo : sources)
    {
        if (sourceInfo.enabled)
        {
            AddLogSource(sourceInfo);
        }
    }
}

void CMainFrame::AddLogSource(const SourceInfo& info)
{
    switch (info.type)
    {
    case SourceType::DebugViewAgent: m_logSources.AddDbgviewReader(Str(info.address)); break;
    case SourceType::Udp: m_logSources.AddUDPReader(info.port); break;
    default:
        // a throw here would leave the sources half replaced (see UpdateLogSources) or abort the start with a hand edited configuration
        m_logSources.AddMessage(stringbuilder() << "Log source '" << Str(info.description).str() << "' is not supported (type " << SourceTypeToString(info.type) << ")");
        break;
    }
}

void CMainFrame::CloseView(int i)
{
    int views = GetViewCount();
    // The last view stays: without it only the "+" tab is left, which has no view, and GetView() would dereference nothing.
    if (views > 1 && i >= 0 && i < views)
    {
        // DeleteItem actually calls delete on the contained item
        GetTabCtrl().DeleteItem(i, false);
        GetTabCtrl().SetCurSel(i == views - 1 ? i - 1 : i);
        // Tab control always visible even with a single view — do not hide
    }
}

void CMainFrame::AddPlusTab()
{
    // Insert a permanent "+" sentinel at the end of the tab strip.
    // This item has no associated CLogView — do NOT call GetView() on it.
    auto pPlusItem = std::make_unique<SelectedTabItem>();
    pPlusItem->Create(*this);
    pPlusItem->SetText(L"\u271A");  // HEAVY GREEK CROSS (echappe, cf. convention deja utilisee dans ce fichier pour mu s) - plus visible que "+" (ASCII) dans l'onglet
    pPlusItem->SetCanClose(false);
    GetTabCtrl().InsertItem(GetTabCtrl().GetItemCount(), pPlusItem.release());
    m_plusTabAdded = true;
}

LRESULT CMainFrame::OnSelChanging(NMHDR* pnmh)
{
    auto& nmhdr = *reinterpret_cast<NMCTC2ITEMS*>(pnmh);
    if (m_plusTabAdded && nmhdr.iItem2 == GetViewCount())
    {
        // User clicked "+" — cancel selection and open a new view
        PostMessage(WM_COMMAND, MAKEWPARAM(ID_FILE_NEWVIEW, 0), 0);
        return TRUE;  // returning TRUE cancels the selection change
    }
    return FALSE;
}

void CMainFrame::OnViewFind(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    m_findDlg.SetFocus();
}

void CMainFrame::OnViewFont(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    CFontPickerDlg dlg(m_logfont, m_dpi);
    if (dlg.DoModal(*this) == IDOK)
    {
        m_logfont = dlg.GetLogFont();
        SetLogFont();
    }
}

void CMainFrame::SetLogFont()
{
    Win32::HFont hFont(CreateFontIndirect(&m_logfont));
    if (!hFont)
    {
        return;
    }

    int views = GetViewCount();
    for (int i = 0; i < views; ++i)
    {
        GetView(i).SetFont(hFont.get());
    }
    m_hFont = std::move(hFont);
}

void CMainFrame::OnHelpWhatsNew(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    CWhatsNewDlg dlg;
    dlg.DoModal(*this);
}

void CMainFrame::OnAppAbout(UINT /*uNotifyCode*/, int /*nID*/, CWindow /*wndCtl*/)
{
    CAboutDlg dlg;
    dlg.DoModal();
}

int CMainFrame::GetViewCount() const
{
    // Exclude the permanent "+" sentinel tab from the real view count
    return m_TabCtrl.GetItemCount() - (m_plusTabAdded ? 1 : 0);
}

CLogView& CMainFrame::GetView(int i)
{
    assert(i >= 0 && i < GetViewCount());
    return GetTabCtrl().GetItem(i)->GetView();
}

CLogView& CMainFrame::GetView()
{
    return GetView(std::max(0, GetTabCtrl().GetCurSel()));
}

bool IsClearBufferMessage(const std::string& message)
{
    return message.find("DBGVIEWCLEAR") == 0;
}

void CMainFrame::AddMessage(const Message& message)
{
    if (IsClearBufferMessage(message.text))
    {
        ClearLog();
        return;
    }

    int index = m_logFile.EndIndex();
    m_logFile.Add(message);
    int beginIndex = m_logFile.BeginIndex(); // the first message that is still available, adding a message can remove old ones (history size)
    int views = GetViewCount();
    for (int i = 0; i < views; ++i)
    {
        GetView(i).Add(beginIndex, index, message);
    }
}

} // namespace debugviewpp
} // namespace fusion
