// application/DebugViewpp/ThemeManager.cpp
#include "ThemeManager.h"
#include "DebugViewppLib/Colors.h"
#include <dwmapi.h>

namespace fusion {
namespace debugviewpp {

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
        ThemeKind newKind = ResolveThemeKind(m_preference, m_environment);
        NativeProcessMode newMode = ResolveNativeProcessMode(m_preference, m_environment);

        bool needsPalette = (newKind != m_kind)
            || HasFlag(reasons, ThemeRefreshReason::SystemColorsChanged)
            || HasFlag(reasons, ThemeRefreshReason::HighContrastChanged)
            || HasFlag(reasons, ThemeRefreshReason::Initialization);

        if (newMode != m_processMode) { m_processMode = newMode; m_compat.UpdateProcessMode(newMode); }
        m_kind = newKind;
        if (needsPalette) Colors::Refresh(m_kind);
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
    ThemeKind newKind     = ResolveThemeKind(m_preference, m_environment);
    NativeProcessMode newMode = ResolveNativeProcessMode(m_preference, m_environment);

    bool needsPalette = (newKind != m_kind)
        || HasFlag(consumed, ThemeRefreshReason::SystemColorsChanged)
        || HasFlag(consumed, ThemeRefreshReason::HighContrastChanged)
        || HasFlag(consumed, ThemeRefreshReason::Initialization);

    bool processModeChanged = (newMode != m_processMode);
    if (processModeChanged)
    {
        m_processMode = newMode;
        m_compat.UpdateProcessMode(newMode);
    }
    m_kind = newKind;
    if (needsPalette) Colors::Refresh(m_kind);

    bool changed = needsPalette || processModeChanged;
    if (changed && m_mainHwnd && IsWindow(m_mainHwnd))
        m_compat.SetTitleBarDark(m_mainHwnd, m_kind == ThemeKind::Dark);

    // ActivationProbe seul (aucun autre indicateur) et rien n'a change : l'appelant
    // (OnThemeRefresh) peut sauter le refresh complet des vues + le redraw.
    return changed;
}

} // namespace debugviewpp
} // namespace fusion
