// application/DebugViewpp/ThemeManager.cpp
#include "ThemeManager.h"
#include "DebugViewppLib/Colors.h"
#include <commctrl.h>
#include <uxtheme.h>

namespace fusion {
namespace debugviewpp {

namespace {

bool IsTooltip(HWND hwnd)
{
    wchar_t className[32] = {};
    return ::GetClassNameW(hwnd, className, static_cast<int>(std::size(className))) > 0 && _wcsicmp(className, TOOLTIPS_CLASSW) == 0;
}

void ApplyTooltipTheme(HWND tooltip)
{
    ::SetWindowTheme(tooltip, ThemeManager::Get().IsDark() ? L"DarkMode_Explorer" : nullptr, nullptr);
}

// The tooltips (toolbar, tabs, list of messages) are created by the controls themselves: each one gets the theme when it is created.
LRESULT CALLBACK TooltipHookProc(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HC_ACTION)
    {
        const auto* message = reinterpret_cast<const CWPRETSTRUCT*>(lParam);
        if (message->message == WM_CREATE && IsTooltip(message->hwnd))
            ApplyTooltipTheme(message->hwnd);
    }
    return ::CallNextHookEx(nullptr, code, wParam, lParam);
}

// The ones that exist when the theme changes keep the theme they were created with: they follow it too.
void ApplyTooltipThemes()
{
    ::EnumThreadWindows(::GetCurrentThreadId(), [](HWND hwnd, LPARAM) -> BOOL {
        if (IsTooltip(hwnd))
            ApplyTooltipTheme(hwnd);
        return TRUE;
    }, 0);
}

} // namespace

ThemeManager& ThemeManager::Get()
{
    static ThemeManager instance;
    return instance;
}

ThemeEnvironment ThemeManager::ReadEnvironment() const
{
    ThemeEnvironment env;

    // High Contrast
    HIGHCONTRAST hc = {};
    hc.cbSize = sizeof(hc);
    if (SystemParametersInfo(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0))
        env.highContrast = (hc.dwFlags & HCF_HIGHCONTRASTON) != 0;

    // Thème système
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        0, KEY_READ, &hKey) == ERROR_SUCCESS)
    {
        DWORD value = 1; DWORD size = sizeof(value);
        RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, nullptr,
            reinterpret_cast<LPBYTE>(&value), &size);
        RegCloseKey(hKey);
        env.systemDark = (value == 0);
    }
    return env;
}

void ThemeManager::InitializeBeforeMainWindowCreate(ThemeOverride loadedOverride)
{
    m_preference  = loadedOverride;
    m_environment = ReadEnvironment();
    m_kind        = ResolveThemeKind(m_preference, m_environment);
    m_processMode = ResolveNativeProcessMode(m_preference, m_environment);

    m_compat.InitializeProcess(m_processMode);
    static HHOOK tooltipHook = ::SetWindowsHookExW(WH_CALLWNDPROCRET, TooltipHookProc, nullptr, ::GetCurrentThreadId()); // once, for the UI thread
    (void)tooltipHook;
    Colors::Refresh(m_kind); // palette initialisée avant toute peinture
}

void ThemeManager::Attach(HWND hwnd)
{
    m_mainHwnd = hwnd;
    m_compat.SetTitleBarDark(hwnd, m_kind == ThemeKind::Dark);
    // Déclencher le premier refresh UI pour SetWindowTheme sur les contrôles
    RequestRefresh(ThemeRefreshReason::Initialization);
}

void ThemeManager::Detach(HWND hwnd)
{
    if (m_mainHwnd == hwnd)
    {
        m_mainHwnd       = nullptr;
        m_pending        = false;
        m_pendingReasons = ThemeRefreshReason::None;
    }
}

void ThemeManager::RegisterThemeWindow(HWND hwnd)
{
    m_windows.Add(hwnd);
}

void ThemeManager::UnregisterThemeWindow(HWND hwnd)
{
    m_windows.Remove(hwnd);
}

void ThemeManager::BroadcastThemeRefresh()
{
    for (HWND hwnd : m_windows.Snapshot())
    {
        ::PostMessage(hwnd, WM_APP_THEME_REFRESH_DIALOG, 0, 0);
    }
}

void ThemeManager::SetOverride(ThemeOverride value)
{
    if (m_preference == value) return;
    m_preference = value;
    RequestRefresh(ThemeRefreshReason::UserOverrideChanged);
}

ThemeOverride ThemeManager::GetOverride() const { return m_preference; }
ThemeKind     ThemeManager::Kind() const          { return m_kind; }
bool          ThemeManager::IsDark() const        { return m_kind == ThemeKind::Dark; }
bool          ThemeManager::IsHighContrast() const { return m_kind == ThemeKind::HighContrast; }

void ThemeManager::RequestRefresh(ThemeRefreshReason reasons)
{
    m_pendingReasons |= reasons;

    // Refresh immédiat sans HWND (phase Initialization)
    if (!m_mainHwnd)
    {
        m_environment = ReadEnvironment();
        ThemeRefreshDecision decision = ResolveThemeRefresh(m_preference, m_kind, m_environment, m_pendingReasons);

        if (decision.mode != m_processMode) { m_processMode = decision.mode; m_compat.UpdateProcessMode(decision.mode); }
        m_kind = decision.kind;
        if (decision.needsPalette) Colors::Refresh(m_kind);
        m_pendingReasons = ThemeRefreshReason::None;
        return;
    }

    // Avec HWND : poster un seul message (coalescence)
    if (!m_pending)
    {
        m_pending = true;
        if (!PostMessage(m_mainHwnd, WM_APP_THEME_REFRESH, 0, 0))
        {
            m_pending = false;
            // Journaliser sans bloquer
            OutputDebugStringW(L"ThemeManager: PostMessage WM_APP_THEME_REFRESH failed\n");
        }
    }
}

bool ThemeManager::ConsumeRefresh()
{
    ThemeRefreshReason consumed = m_pendingReasons;
    m_pendingReasons = ThemeRefreshReason::None;
    m_pending = false;

    // Resoudre le nouvel etat
    m_environment = ReadEnvironment();
    ThemeRefreshDecision decision = ResolveThemeRefresh(m_preference, m_kind, m_environment, consumed);

    bool processModeChanged = (decision.mode != m_processMode);
    if (processModeChanged)
    {
        m_processMode = decision.mode;
        m_compat.UpdateProcessMode(decision.mode);
    }
    m_kind = decision.kind;
    if (decision.needsPalette) Colors::Refresh(m_kind);

    bool changed = decision.needsPalette || processModeChanged;
    if (changed && m_mainHwnd && IsWindow(m_mainHwnd))
        m_compat.SetTitleBarDark(m_mainHwnd, m_kind == ThemeKind::Dark);
    if (changed)
        ApplyTooltipThemes();

    // ActivationProbe seul (aucun autre indicateur) et rien n'a change : l'appelant
    // (OnThemeRefresh) peut sauter le refresh complet des vues + le redraw.
    return changed;
}

} // namespace debugviewpp
} // namespace fusion
