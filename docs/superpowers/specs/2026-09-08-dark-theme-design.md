# Dark Theme — Design Specification

**Date:** 2026-09-08  
**Version cible:** v1.22.0.0 (Phase 1)  
**Branche:** develop  
**Statut:** En révision — retirer ce statut avant implémentation  
**Révision:** 5 — seuil build arbitraire supprimé (Win11 24H2=26100), m_errorBrush pré-créé corrigé, brosse nulle WM_CTLCOLOREDIT sécurisée, mapping couleurs ancien→nouveau, ThemeManager::ApplyToControl supprimé, ratio contraste corrigé, DragSelection text=blanc pur, LoadThemeOverride appelle ParseThemeOverride, WM_SETTINGCHANGE nullptr ciblé

---

## 1. Périmètre et phases

### Phase 1 — v1.22 (cette spec)

- Barre de titre non-cliente sombre (DWM best effort selon la matrice §10)
- Palette dynamique via `Colors::Refresh(ThemeKind)` mise à jour à chaque changement de thème
- `CLogView::RefreshThemeResources()` — sans relancer les filtres
- `ThemeManager` singleton pur avec état mis en cache (`ThemeState`)
- `DarkModeCompatibility` — isolation de toutes les APIs uxtheme non documentées
- Menu **Options > Dark Mode** avec trois états (Auto / Toujours sombre / Toujours clair)
- `SetWindowTheme` sur ListView et Header (best effort selon §10)
- `WM_CTLCOLOREDIT` sur le champ Edit de FilterBar et FindDlg (fond sombre explicite)
- High Contrast détecté et prioritaire sur tous les overrides
- Persistance de l'override dans `MainFrame::LoadSettings/SaveSettings`

### Phase 2 — v1.23 (hors spec)

- Toolbar, Rebar : fond custom via owner-draw ou `WM_ERASEBKGND`
- Dialogs (FilterDlg, SourcesDlg, RunDlg) : `WM_CTLCOLORDLG` / `WM_CTLCOLORSTATIC`

### Hors périmètre (définitif)

- Menus : `WM_UAHDRAWMENU*` — messages non documentés, exclus
- Couleurs de filtres utilisateur (bgColor/fgColor dans FilterDlg) : non modifiées automatiquement
- `WM_CTLCOLORTOOLBAR` : n'est pas un message Win32 standard

---

## 2. État de thème mis en cache — ThemeState / ThemeKind

### Motivation

`IsDark()` et `IsHighContrast()` ne doivent jamais lire le registre ni appeler `SystemParametersInfo()` pendant un repaint. Tout l'état est résolu une seule fois dans `Refresh()`, mis en cache, et consulté en lecture seule.

### Types

```cpp
// ThemeManager.h

enum class ThemeOverride
{
    Auto      = 0,
    ForceDark  = 1,
    ForceLight = 2,
};

enum class ThemeKind
{
    Light,
    Dark,
    HighContrast,
};

enum class ThemeRefreshReason
{
    Initialization,
    OverrideChanged,
    SystemThemeChanged,
    SystemColorsChanged,
    HighContrastChanged,
};

struct ThemeState
{
    ThemeOverride overrideMode = ThemeOverride::Auto;
    bool systemDark   = false;
    bool highContrast = false;
    bool effectiveDark = false;

    ThemeKind Kind() const noexcept {
        if (highContrast) return ThemeKind::HighContrast;
        return effectiveDark ? ThemeKind::Dark : ThemeKind::Light;
    }
};
```

### Fonction pure testable

```cpp
// ThemeManager.h — déclarée hors classe, testable sans HWND
ThemeState ResolveThemeState(ThemeOverride overrideMode,
                              bool systemDark,
                              bool highContrast) noexcept;
```

Règles de résolution :
- `highContrast == true` → `Kind() == HighContrast`, `effectiveDark = false` (ne jamais forcer du sombre sur un thème HC)
- `ForceDark` → `effectiveDark = true` (sauf si HC)
- `ForceLight` → `effectiveDark = false` (sauf si HC)
- `Auto` → `effectiveDark = systemDark` (sauf si HC)

---

## 3. ThemeManager — Singleton pur

### Fichiers

- `application/DebugViewpp/ThemeManager.h` (nouveau)
- `application/DebugViewpp/ThemeManager.cpp` (nouveau)

`CMainFrame` n'a **pas** de membre `m_themeManager`. Accès exclusivement via `ThemeManager::Get()`.

### Interface publique

```cpp
class ThemeManager
{
public:
    static ThemeManager& Get();

    // Phase 1 : lire l'override puis appeler InitEarly AVANT la création des contrôles
    void InitEarly(ThemeOverride loadedOverride);
    // Phase 2 : attacher la fenêtre principale APRÈS création de l'arborescence UI
    void AttachMainWindow(HWND hwnd);
    // Destruction : évite de conserver un HWND détruit
    void DetachMainWindow(HWND hwnd);

    // Override — ne touche jamais le registre
    void SetOverride(ThemeOverride value);
    ThemeOverride GetOverride() const;

    // Valeurs mises en cache (ne lisent ni le registre ni les API système)
    bool IsDark() const;
    bool IsHighContrast() const;
    ThemeKind Kind() const;

    // Entrée principale pour tous les changements de thème
    void Refresh(ThemeRefreshReason reason);

    // Application DWM à la fenêtre principale
    void ApplyToWindow(HWND hwnd) const;
    // Pour les contrôles : appeler DarkModeCompatibility::ApplyToControl() directement
    // (ThemeManager::ApplyToControl n'est pas exposé — évite une indirection inutile)

    // API publique pour le coalescing (appelé en début de OnThemeRefresh)
    void BeginRefreshDispatch();

private:
    ThemeManager() = default;
    ThemeManager(const ThemeManager&) = delete;
    ThemeManager& operator=(const ThemeManager&) = delete;

    bool ReadSystemDark() const;   // lit le registre AppsUseLightTheme
    bool ReadHighContrast() const; // SystemParametersInfo(SPI_GETHIGHCONTRAST)

    ThemeState m_state;
    HWND m_mainHwnd = nullptr;
    bool m_pendingRefresh = false;
};
```

### Refresh() — snapshot unique

```cpp
void ThemeManager::Refresh(ThemeRefreshReason reason) {
    bool systemDark   = ReadSystemDark();
    bool highContrast = ReadHighContrast();
    ThemeState newState = ResolveThemeState(m_state.overrideMode, systemDark, highContrast);

    bool kindChanged   = (newState.Kind() != m_state.Kind());
    bool colorsChanged = (reason == ThemeRefreshReason::SystemColorsChanged)
                      || (reason == ThemeRefreshReason::HighContrastChanged);

    m_state = newState;

    // Mettre à jour DWM et les APIs uxtheme
    DarkModeCompatibility::ApplyPreferredMode(m_state.overrideMode, m_state.highContrast);
    if (m_mainHwnd && IsWindow(m_mainHwnd))
        ApplyToWindow(m_mainHwnd);

    // Toujours reconstruire la palette si kind ou couleurs système ont changé
    if (kindChanged || colorsChanged)
        Colors::Refresh(m_state.Kind());

    // Poster le message de redraw (coalesced) si la fenêtre est attachée
    if (m_mainHwnd && IsWindow(m_mainHwnd) && !m_pendingRefresh) {
        m_pendingRefresh = true;
        if (!PostMessage(m_mainHwnd, WM_APP_THEME_REFRESH, 0, 0))
            m_pendingRefresh = false;
    }
}
```

Note : `WM_SYSCOLORCHANGE` déclenche `reason=SystemColorsChanged` — les couleurs sont reconstruites même si `effectiveDark` n'a pas changé.

### BeginRefreshDispatch()

```cpp
void ThemeManager::BeginRefreshDispatch() {
    m_pendingRefresh = false;
}
```

`CMainFrame::OnThemeRefresh()` appelle `ThemeManager::Get().BeginRefreshDispatch()` en première instruction. `CMainFrame` n'accède jamais à `m_pendingRefresh` directement.

### ApplyToWindow() — fallback DWM

```cpp
void ThemeManager::ApplyToWindow(HWND hwnd) const {
    if (!hwnd || !IsWindow(hwnd)) return;
    // High Contrast : ne jamais forcer la title bar sombre
    if (m_state.highContrast) {
        BOOL no = FALSE;
        DwmSetWindowAttribute(hwnd, 20, &no, sizeof(no));
        return;
    }
    BOOL useDark = m_state.effectiveDark ? TRUE : FALSE;
    // Attribut 20 : officiel à partir de Windows 11 build 22000
    // Attribut 19 : non documenté, best effort Windows 10
    // Les deux sont essayés en fallback — voir matrice §10
    if (FAILED(DwmSetWindowAttribute(hwnd, 20, &useDark, sizeof(useDark))))
        DwmSetWindowAttribute(hwnd, 19, &useDark, sizeof(useDark));
    // Échec non fatal — titre reste clair
}
```

### DetachMainWindow()

```cpp
void ThemeManager::DetachMainWindow(HWND hwnd) {
    if (m_mainHwnd == hwnd)
        m_mainHwnd = nullptr;
}
```

Appelé dans `CMainFrame::OnClose()` ou `OnDestroy()`.

---

## 4. DarkModeCompatibility — Isolation des APIs privées

### Fichiers

- `application/DebugViewpp/DarkModeCompatibility.h` (nouveau)
- `application/DebugViewpp/DarkModeCompatibility.cpp` (nouveau)

### Principes

- Tous les ordinaux uxtheme (132, 133, 135) et la chaîne `"DarkMode_Explorer"` sont **uniquement** dans ce composant
- `ThemeManager` et `CMainFrame` n'en connaissent pas les détails
- Best effort intégral : aucun crash, aucune exception

### Interface

```cpp
// DarkModeCompatibility.h
namespace DarkModeCompatibility {

enum class ControlKind { ListView, Header, Edit };

void Initialize();  // Appel unique au démarrage

// Best effort process-level preferred mode
// Note : ne jamais utiliser ForceDark(2) au niveau process — cela peut assombrir les menus.
// Utilise AllowDark(1) pour Auto et ForceDark ; Default(0) pour ForceLight et HighContrast.
void ApplyPreferredMode(ThemeOverride override, bool highContrast);

// Apply theme à un contrôle selon sa classe
// SetWindowTheme("DarkMode_Explorer" ou nullptr selon dark et kind)
// HRESULT vérifié, non fatal
void ApplyToControl(HWND hwnd, ControlKind kind, bool dark);

bool IsAvailable();  // true si build ≥ 17763 et ordinals résolus

} // namespace DarkModeCompatibility
```

### Typedefs internes (DarkModeCompatibility.cpp seulement)

```cpp
// Ordinal 133 — AllowDarkModeForWindow (Win10 1809+)
using FnAllowDarkModeForWindow = BOOL(WINAPI*)(HWND, BOOL);

// Ordinal 135 : deux signatures selon le build
using FnSetPreferredAppMode  = int(WINAPI*)(int);   // 1903+
using FnAllowDarkModeForApp  = void(WINAPI*)(BOOL); // 1809 uniquement

// ShouldAppsUseDarkMode (ordinal 132) : NON CHARGÉ — non utilisé
```

### Détection du build et chargement

```cpp
static DWORD s_buildNumber = 0;

void DarkModeCompatibility::Initialize() {
    // Lire le build number via RtlGetVersion (ntdll) ou CurrentBuildNumber (registre)
    // Ne pas utiliser VerifyVersionInfoW (comparaison par inégalité)
    s_buildNumber = ReadWindowsBuildNumber();

    if (s_buildNumber < 17763) return; // pré-1809 : rien à charger

    HMODULE hUxtheme = GetModuleHandleW(L"uxtheme.dll");
    if (!hUxtheme) return;

    s_fnAllowDarkModeForWindow = reinterpret_cast<FnAllowDarkModeForWindow>(
        GetProcAddress(hUxtheme, MAKEINTRESOURCEA(133)));

    if (s_buildNumber >= 18362) { // 1903+
        s_fnSetPreferredAppMode = reinterpret_cast<FnSetPreferredAppMode>(
            GetProcAddress(hUxtheme, MAKEINTRESOURCEA(135)));
    } else if (s_buildNumber >= 17763) { // 1809 uniquement
        s_fnAllowDarkModeForApp = reinterpret_cast<FnAllowDarkModeForApp>(
            GetProcAddress(hUxtheme, MAKEINTRESOURCEA(135)));
    }
    // Un pointeur non nul n'est pas une preuve de comportement correct.
    // NE PAS désactiver sur un seuil arbitraire : Windows 11 24H2 = build 26100 ;
    // un cutoff à 22999 désactiverait TOUTES les APIs privées sur le dernier Windows 11.
    // La robustesse vient du chargement conditionnel par ordinal, pas d'un plafond.
    // Si un build futur casse le comportement, la correction sera un hot-fix ciblé.
}
```

### ApplyPreferredMode()

```cpp
void DarkModeCompatibility::ApplyPreferredMode(ThemeOverride override, bool highContrast) {
    // En High Contrast : revenir au mode Default pour ne pas interférer
    if (highContrast) {
        if (s_fnSetPreferredAppMode) s_fnSetPreferredAppMode(0); // Default
        if (s_fnAllowDarkModeForApp) s_fnAllowDarkModeForApp(FALSE);
        return;
    }
    if (override == ThemeOverride::ForceLight) {
        if (s_fnSetPreferredAppMode) s_fnSetPreferredAppMode(0); // Default
        if (s_fnAllowDarkModeForApp) s_fnAllowDarkModeForApp(FALSE);
        return;
    }
    // Auto et ForceDark → AllowDark(1) — jamais ForceDark(2) au niveau process
    // (ForceDark process-level peut assombrir les menus, qui sont hors périmètre)
    if (s_fnSetPreferredAppMode) s_fnSetPreferredAppMode(1); // AllowDark
    if (s_fnAllowDarkModeForApp) s_fnAllowDarkModeForApp(TRUE);
}
```

### ApplyToControl()

```cpp
void DarkModeCompatibility::ApplyToControl(HWND hwnd, ControlKind kind, bool dark) {
    if (!hwnd || !IsWindow(hwnd)) return;
    if (s_fnAllowDarkModeForWindow)
        s_fnAllowDarkModeForWindow(hwnd, dark ? TRUE : FALSE);
    LPCWSTR theme = dark ? L"DarkMode_Explorer" : nullptr;
    // En mode clair : nullptr restaure le thème par défaut
    // (DebugView++ n'appliquait pas "Explorer" explicitement avant cette fonctionnalité)
    SetWindowTheme(hwnd, theme, nullptr); // HRESULT ignoré, non fatal
}
```

---

## 5. Colors — Palette dynamique

### Colors.h — Modifications

`Colors::Auto` reste **`extern const COLORREF`** — sentinelle immuable.  
Toutes les autres valeurs perdent leur `const`. Initialisées statiquement avec la palette claire valide.

```cpp
namespace Colors {

extern const COLORREF Auto;            // sentinelle — const, jamais modifié

// Couleurs sémantiques — initialisées palette claire, mutables
extern COLORREF WindowBackground;      // fond de la ListView et zone cliente
extern COLORREF Text;                  // texte normal
extern COLORREF SelectionBackground;   // sélection listview (ItemHighlight)
extern COLORREF SelectionText;
extern COLORREF FindBackground;        // surlignage Find (fond)
extern COLORREF FindText;              // surlignage Find (texte)
extern COLORREF DragSelectionBackground;  // sélection par glisser
extern COLORREF DragSelectionText;
extern COLORREF QuickFilterBackground; // FilterBar Quick Highlight (fond)
extern COLORREF QuickFilterText;
extern COLORREF RegexErrorBackground;  // erreur regex FilterBar (fond)
extern COLORREF RegexErrorText;        // erreur regex FilterBar (texte)
extern COLORREF Separator;             // séparateur header

void Refresh(ThemeKind kind);

} // namespace Colors
```

**Mapping des anciens noms vers les nouveaux noms sémantiques** (obligatoire pour l'implémentation) :

| Ancien nom | Nouveau nom | Call sites principaux |
|---|---|---|
| `Colors::BackGround` | `Colors::WindowBackground` | LogView.cpp: DoPaint, DrawItem, GetTextColor |
| `Colors::Text` | `Colors::Text` (même nom, `const` supprimé) | LogView.cpp: GetTextColor, DrawItem |
| `Colors::Highlight` | `Colors::FindBackground` / `Colors::FindText` | LogView.cpp: InsertHighlight (Find surlignage) |
| `Colors::Selection` | `Colors::DragSelectionBackground` / `Colors::DragSelectionText` | LogView.cpp: GetSelectionHighlight |
| `Colors::ItemHighlight` | `Colors::SelectionBackground` | LogView.cpp: DrawItem (ligne sélectionnée) |
| `Colors::ItemHighlightText` | `Colors::SelectionText` | LogView.cpp: DrawItem (texte sélectionné) |

Tous les call sites de LogView.cpp, MainFrame.cpp, FilterBar.cpp sont mis à jour dans la même tâche d'implémentation.

### Colors::Refresh(ThemeKind kind)

```cpp
void Colors::Refresh(ThemeKind kind) {
    if (kind == ThemeKind::HighContrast) {
        // Toutes les couleurs viennent de GetSysColor — aucune valeur RGB codée
        WindowBackground        = GetSysColor(COLOR_WINDOW);
        Text                    = GetSysColor(COLOR_WINDOWTEXT);
        SelectionBackground     = GetSysColor(COLOR_HIGHLIGHT);
        SelectionText           = GetSysColor(COLOR_HIGHLIGHTTEXT);
        FindBackground          = GetSysColor(COLOR_HIGHLIGHT);
        FindText                = GetSysColor(COLOR_HIGHLIGHTTEXT);
        DragSelectionBackground = GetSysColor(COLOR_HIGHLIGHT);
        DragSelectionText       = GetSysColor(COLOR_HIGHLIGHTTEXT);
        QuickFilterBackground   = GetSysColor(COLOR_HIGHLIGHT);
        QuickFilterText         = GetSysColor(COLOR_HIGHLIGHTTEXT);
        RegexErrorBackground    = GetSysColor(COLOR_HIGHLIGHT);
        RegexErrorText          = GetSysColor(COLOR_HIGHLIGHTTEXT);
        Separator               = GetSysColor(COLOR_3DFACE);
        return;
    }

    if (kind == ThemeKind::Dark) {
        WindowBackground         = RGB( 30,  30,  30);
        Text                     = RGB(220, 220, 220);
        SelectionBackground      = RGB( 40,  80, 140);  // lum≈0.08 → ~5.84:1 avec RGB(220,220,220) ✓
        SelectionText            = RGB(220, 220, 220);
        FindBackground           = RGB(160, 140,   0);  // or foncé → texte noir 4.8:1
        FindText                 = RGB( 10,  10,  10);
        DragSelectionBackground  = RGB( 30, 100, 145);  // ~6.4:1 avec blanc pur
        DragSelectionText        = RGB(255, 255, 255);  // blanc pur — marge ≥ 4.5:1 garantie
        QuickFilterBackground    = RGB( 30, 100,  30);  // ~5.4:1 avec blanc
        QuickFilterText          = RGB(220, 220, 220);
        RegexErrorBackground     = RGB(255, 100, 100);  // ~6.84:1 avec noir
        RegexErrorText           = RGB( 10,  10,  10);
        Separator                = RGB( 64,  64,  64);
    } else { // Light
        WindowBackground         = GetSysColor(COLOR_WINDOW);
        Text                     = GetSysColor(COLOR_WINDOWTEXT);
        SelectionBackground      = GetSysColor(COLOR_HIGHLIGHT);
        SelectionText            = GetSysColor(COLOR_HIGHLIGHTTEXT);
        FindBackground           = RGB(255, 255,  55);  // texte noir → contraste ✓
        FindText                 = RGB(  0,   0,   0);
        DragSelectionBackground  = RGB(128, 255, 255);  // texte noir → contraste ✓
        DragSelectionText        = RGB(  0,   0,   0);
        QuickFilterBackground    = RGB(144, 238, 144);  // texte noir → contraste ✓
        QuickFilterText          = RGB(  0,   0,   0);
        RegexErrorBackground     = RGB(255, 100, 100);
        RegexErrorText           = RGB( 10,  10,  10);
        Separator                = RGB(208, 212, 208);
    }
}
```

**Note** : `GetSysColor(COLOR_WINDOW/WINDOWTEXT)` en mode Light renvoie les valeurs du thème Windows courant. En mode ForceDark ou ForceLigh, `GetSysColor` renvoie le thème **système** (qui peut différer). Pour ce motif, les overrides forcés utilisent des palettes hardcodées et ne s'appuient pas sur `GetSysColor`. C'est intentionnel — cette affirmation erronée est supprimée de la spec.

### Fonction testable (sans UI)

```cpp
// ThemePalette.h — structs pour les tests unitaires
struct SystemColors {
    COLORREF window, windowText, highlight, highlightText, face3d;
};

// Construit la palette pour les tests (pas de GetSysColor — reçoit SystemColors en paramètre)
ThemePalette BuildThemePalette(ThemeKind kind, const SystemColors& sysColors);

// Contraste sRGB officiel (formule WCAG 2.1)
double ContrastRatio(COLORREF foreground, COLORREF background);
```

### Initialisation statique

Les variables `Colors::*` ont des valeurs claires valides à la définition statique, avant tout appel à `Colors::Refresh()`. Cela garantit qu'un premier rendu avant `InitEarly()` n'est pas catastrophique.

---

## 6. Ordre d'initialisation — Sans double refresh ni flash

```
[MainFrame::OnCreate() — ORDRE OBLIGATOIRE]

1.  ThemeOverride loadedOverride = LoadThemeOverride();  // lit et valide le registre
2.  DarkModeCompatibility::Initialize();                  // charge les ordinals uxtheme
3.  ThemeManager::Get().InitEarly(loadedOverride);        // résout l'état, Refresh(Init)
                                                          // → Colors::Refresh(kind)
                                                          // → DarkModeCompatibility::ApplyPreferredMode()
4.  // Créer l'arborescence UI (rebar, tabctrl, filterbar, views, findDlg...)
    // Les contrôles naissent avec le bon mode process-level déjà actif.
5.  ThemeManager::Get().AttachMainWindow(m_hWnd);          // attache la fenêtre
                                                          // → ApplyToWindow(DWM)
                                                          // → PostMessage(WM_APP_THEME_REFRESH)
6.  WM_APP_THEME_REFRESH reçu → OnThemeRefresh()
        → SetWindowTheme sur ListView, Header
        → RecreateThemeBrush sur FilterBar, FindDlg
        → RefreshThemeResources sur toutes les vues
```

### LoadThemeOverride()

```cpp
// MainFrame.cpp — méthode privée
ThemeOverride CMainFrame::LoadThemeOverride() const {
    DWORD raw = 0;
    CRegKey reg;
    if (reg.Open(HKEY_CURRENT_USER, GetRegistryPath(), KEY_READ) == ERROR_SUCCESS)
        reg.QueryDWORDValue(L"DarkModeOverride", raw);
    return ParseThemeOverride(raw); // identique au chemin de test unitaire
}
```

### InitEarly()

```cpp
void ThemeManager::InitEarly(ThemeOverride loadedOverride) {
    m_state.overrideMode = loadedOverride;
    Refresh(ThemeRefreshReason::Initialization); // UN SEUL refresh initial
}
```

### AttachMainWindow()

```cpp
void ThemeManager::AttachMainWindow(HWND hwnd) {
    m_mainHwnd = hwnd;
    ApplyToWindow(hwnd);
    if (!m_pendingRefresh) {
        m_pendingRefresh = true;
        if (!PostMessage(hwnd, WM_APP_THEME_REFRESH, 0, 0))
            m_pendingRefresh = false;
    }
}
```

### SaveSettings()

```cpp
reg.SetDWORDValue(L"DarkModeOverride",
    static_cast<DWORD>(ThemeManager::Get().GetOverride()));
```

### Destruction

```cpp
// MainFrame::OnDestroy() ou OnClose()
ThemeManager::Get().DetachMainWindow(m_hWnd);
```

---

## 7. Identifiant du message de rafraîchissement

Placer dans un header C++ dédié (`ThemeMessages.h`) — **pas dans `resource.h`**.

```cpp
// ThemeMessages.h
#pragma once
#include <windows.h>

// WM_FIRST=WM_APP, WM_SYSTEMTRAYICON=WM_APP+1 (vérifié dans MainFrame.h)
inline constexpr UINT WM_APP_THEME_REFRESH = WM_APP + 2;
```

---

## 8. Macros WTL et message map — Vérifiées sur le code réel

### Vérifications effectuées

- `BEGIN_UPDATE_UI_MAP(CMainFrame)` / `UPDATE_ELEMENT(id, flags)` / `END_UPDATE_UI_MAP()` : **confirmés** dans MainFrame.h:64-90
- Handlers commandes existants : `void OnXxx(UINT uNotifyCode, int nID, CWindow wndCtl)` → `COMMAND_ID_HANDLER_EX`
- `UpdateUI()` : méthode existante dans CMainFrame, appelée par `OnIdle()`

### Ajouts au UPDATE_UI_MAP

```cpp
BEGIN_UPDATE_UI_MAP(CMainFrame)
    // ... entrées existantes ...
    UPDATE_ELEMENT(ID_OPTIONS_THEME_AUTO,  UPDUI_MENUPOPUP)
    UPDATE_ELEMENT(ID_OPTIONS_THEME_DARK,  UPDUI_MENUPOPUP)
    UPDATE_ELEMENT(ID_OPTIONS_THEME_LIGHT, UPDUI_MENUPOPUP)
END_UPDATE_UI_MAP()
```

### Mise à jour dans UpdateUI()

```cpp
void CMainFrame::UpdateUI() {
    auto override = ThemeManager::Get().GetOverride();
    UISetCheck(ID_OPTIONS_THEME_AUTO,  override == ThemeOverride::Auto);
    UISetCheck(ID_OPTIONS_THEME_DARK,  override == ThemeOverride::ForceDark);
    UISetCheck(ID_OPTIONS_THEME_LIGHT, override == ThemeOverride::ForceLight);
    // ... appels existants ...
}
```

### Message map — ajouts dans DECLARE_MSG_MAP/BEGIN_MSG_MAP

```cpp
// Commandes thème (même signature que les handlers existants)
COMMAND_ID_HANDLER_EX(ID_OPTIONS_THEME_AUTO,  OnOptionsThemeAuto)
COMMAND_ID_HANDLER_EX(ID_OPTIONS_THEME_DARK,  OnOptionsThemeDark)
COMMAND_ID_HANDLER_EX(ID_OPTIONS_THEME_LIGHT, OnOptionsThemeLight)

// Événements système
MSG_WM_SETTINGCHANGE(OnSettingChange)     // void OnSettingChange(UINT flags, LPCTSTR section)
MSG_WM_THEMECHANGED(OnThemeChanged)       // void OnThemeChanged()
MSG_WM_SYSCOLORCHANGE(OnSysColorChange)   // void OnSysColorChange()
MSG_WM_ACTIVATEAPP(OnActivateApp)         // void OnActivateApp(BOOL fActivate, DWORD dwThreadId)

// Message applicatif
MESSAGE_HANDLER(WM_APP_THEME_REFRESH, OnThemeRefresh)
// → LRESULT OnThemeRefresh(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled)
```

### Handlers — Signatures exactes

```cpp
// Commandes
void OnOptionsThemeAuto (UINT uNotifyCode, int nID, CWindow wndCtl);
void OnOptionsThemeDark (UINT uNotifyCode, int nID, CWindow wndCtl);
void OnOptionsThemeLight(UINT uNotifyCode, int nID, CWindow wndCtl);

// Événements système
void OnSettingChange(UINT uFlags, LPCTSTR lpszSection);
void OnThemeChanged();
void OnSysColorChange();
void OnActivateApp(BOOL fActivate, DWORD dwThreadId);

// Rafraîchissement
LRESULT OnThemeRefresh(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
```

---

## 9. Centralisation des événements de thème

**Règle** : `CMainFrame` ne doit jamais appeler `Colors::Refresh()` ou `PostMessage(WM_APP_THEME_REFRESH)` directement. Tout passe par `ThemeManager::Get().Refresh(reason)`.

```cpp
void CMainFrame::OnSettingChange(UINT uFlags, LPCTSTR lpszSection) {
    // lpszSection == nullptr : Windows demande de recharger TOUS les paramètres
    // (locale, environment, policy...) — ne pas traiter comme un changement de thème
    // (ReadSystemDark inutile sur un changement de locale).
    bool isHCChange = (uFlags == SPI_SETHIGHCONTRAST);
    bool isExplicitThemeChange = (lpszSection != nullptr)
        && ((wcscmp(lpszSection, L"ImmersiveColorSet") == 0)
         || (wcscmp(lpszSection, L"WindowsThemeElement") == 0));
    bool isNullReload = (lpszSection == nullptr);

    ThemeRefreshReason reason = isHCChange            ? ThemeRefreshReason::HighContrastChanged
                              : isExplicitThemeChange ? ThemeRefreshReason::SystemThemeChanged
                              : ThemeRefreshReason::SystemColorsChanged; // nullptr ou inconnu

    ThemeManager::Get().Refresh(reason);
}

void CMainFrame::OnThemeChanged() {
    // Même en mode forcé, Windows peut invalider les handles de thème
    ThemeManager::Get().Refresh(ThemeRefreshReason::SystemThemeChanged);
}

void CMainFrame::OnSysColorChange() {
    // GetSysColor a changé — reconstruire les brushes même si dark/light inchangé
    ThemeManager::Get().Refresh(ThemeRefreshReason::SystemColorsChanged);
    // Propager aux common controls (requis par WTL/Win32 pour scrollbars, etc.)
    m_filterBar.SendMessage(WM_SYSCOLORCHANGE);
    m_findDlg.SendMessage(WM_SYSCOLORCHANGE);
}

void CMainFrame::OnActivateApp(BOOL fActivate, DWORD /*dwThreadId*/) {
    if (fActivate && ThemeManager::Get().GetOverride() == ThemeOverride::Auto)
        ThemeManager::Get().Refresh(ThemeRefreshReason::SystemThemeChanged);
}

void CMainFrame::OnOptionsThemeAuto(UINT, int, CWindow) {
    ThemeManager::Get().SetOverride(ThemeOverride::Auto);
    SaveSettings(); // persistance immédiate
}
void CMainFrame::OnOptionsThemeDark(UINT, int, CWindow) {
    ThemeManager::Get().SetOverride(ThemeOverride::ForceDark);
    SaveSettings();
}
void CMainFrame::OnOptionsThemeLight(UINT, int, CWindow) {
    ThemeManager::Get().SetOverride(ThemeOverride::ForceLight);
    SaveSettings();
}
```

### SetOverride() dans ThemeManager

```cpp
void ThemeManager::SetOverride(ThemeOverride value) {
    if (m_state.overrideMode == value) return; // pas de refresh si inchangé
    m_state.overrideMode = value;
    Refresh(ThemeRefreshReason::OverrideChanged);
}
```

---

## 10. OnThemeRefresh — Implémentation

```cpp
LRESULT CMainFrame::OnThemeRefresh(UINT, WPARAM, LPARAM, BOOL& bHandled) {
    ThemeManager::Get().BeginRefreshDispatch(); // remet m_pendingRefresh = false

    bool dark = ThemeManager::Get().IsDark();

    // Toutes les vues — y compris les onglets inactifs
    int count = GetViewCount();
    for (int i = 0; i < count; ++i) {
        CLogView& view = GetView(i);
        view.RefreshThemeResources();
    }

    // Edit control de FilterBar (champ texte seulement — CLEAR est un bouton)
    if (m_filterBar.IsWindow()) {
        m_filterBar.RecreateThemeBrush();
        HWND hEdit = m_filterBar.GetDlgItem(IDC_QUICKFILTER_TEXT);
        if (hEdit)
            DarkModeCompatibility::ApplyToControl(hEdit,
                DarkModeCompatibility::ControlKind::Edit, dark);
    }

    // Edit control de FindDlg
    if (m_findDlg.IsWindow()) {
        m_findDlg.RecreateThemeBrush();
        HWND hEdit = m_findDlg.GetDlgItem(IDC_TEXT);
        if (hEdit)
            DarkModeCompatibility::ApplyToControl(hEdit,
                DarkModeCompatibility::ControlKind::Edit, dark);
    }

    // Rafraîchir non-client et enfants
    RedrawWindow(nullptr, nullptr,
        RDW_FRAME | RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);

    bHandled = TRUE;
    return 0;
}
```

---

## 11. CLogView::RefreshThemeResources()

`CLogView` hérite de `CDoubleBufferWindowImpl<CLogView, CListViewCtrl, ...>`. **`m_hWnd` est le HWND de la ListView** (vérifié : `CLogView` sous-classe `CListViewCtrl`).

```cpp
// LogView.h — méthode publique ajoutée
void RefreshThemeResources();
```

```cpp
// LogView.cpp
void CLogView::RefreshThemeResources() {
    // Interdits : ApplyFilters(), SyncFilterBarFromCurrentView(), RebuildQuickFilters()

    // 1. Mettre à jour les couleurs des quick filters (sans reconstruire les regex)
    for (auto& filter : m_quickFilters) {
        if (filter.filterType == FilterType::Highlight) {
            filter.bgColor = Colors::QuickFilterBackground;
            filter.fgColor = Colors::QuickFilterText;
        }
    }

    // 2. Réappliquer SetWindowTheme sur ListView et Header
    bool dark = ThemeManager::Get().IsDark();
    DarkModeCompatibility::ApplyToControl(m_hWnd,
        DarkModeCompatibility::ControlKind::ListView, dark);
    if (m_hdr.IsWindow())
        DarkModeCompatibility::ApplyToControl(m_hdr.m_hWnd,
            DarkModeCompatibility::ControlKind::Header, dark);

    // 3. Couleurs de la ListView (background, texte)
    SetBkColor(Colors::WindowBackground);
    SetTextBkColor(Colors::WindowBackground);
    SetTextColor(Colors::Text);

    // 4. Invalider la totalité de la vue, zone vide comprise
    Invalidate();
    // La zone vide après la dernière ligne est couverte par DoPaint() qui appelle
    // dc.FillSolidRect avec Colors::WindowBackground — aucune action supplémentaire
}
```

**Nouvelles vues** : dans `CMainFrame::AddFilterView(shared_ptr<CLogView>)`, après création valide du HWND :

```cpp
if (view.IsWindow())
    view.RefreshThemeResources();
```

---

## 12. Contrôles EDIT — WM_CTLCOLOREDIT

### Vérifications effectuées

- `IDC_QUICKFILTER_CLEAR` : géré par `COMMAND_ID_HANDLER_EX(IDC_QUICKFILTER_CLEAR, OnClear)` → **c'est un bouton**, pas un Edit. Ne pas le traiter dans `WM_CTLCOLOREDIT`.
- `m_regexError` : `bool m_regexError = false` — **confirmé** dans FilterBar.h:79
- `m_errorBrush` : `HBRUSH m_errorBrush = nullptr` — **confirmé** dans FilterBar.h:80
- `OnCtlColorEdit` signature confirmée : `LRESULT OnCtlColorEdit(UINT, WPARAM, LPARAM)` (FilterBar.h:71)

### CFilterBar — RecreateThemeBrush()

```cpp
// FilterBar.h — ajout
HBRUSH m_darkBrush = nullptr;
void RecreateThemeBrush();
```

**Note critique** : Le code existant (`FilterBar.cpp:31`) crée `m_errorBrush = CreateSolidBrush(RGB(255, 200, 200))` dans `OnInitDialog` et hardcode `dc.SetBkColor(RGB(255, 200, 200))` dans `OnCtlColorEdit`. Ces deux lignes doivent être modifiées pour utiliser `Colors::RegexErrorBackground`.

```cpp
// FilterBar.cpp
void CFilterBar::RecreateThemeBrush() {
    // m_darkBrush : fond mode sombre
    if (m_darkBrush) { DeleteObject(m_darkBrush); m_darkBrush = nullptr; }
    // m_errorBrush : fond erreur regex — recrée avec Colors::RegexErrorBackground
    // REMPLACE la ligne `m_errorBrush = CreateSolidBrush(RGB(255, 200, 200))` de OnInitDialog
    if (m_errorBrush) { DeleteObject(m_errorBrush); m_errorBrush = nullptr; }
    if (IsWindow()) {
        m_darkBrush  = CreateSolidBrush(Colors::WindowBackground);
        m_errorBrush = CreateSolidBrush(Colors::RegexErrorBackground);
    }
}

// OnInitDialog : SUPPRIMER la ligne existante `m_errorBrush = CreateSolidBrush(RGB(255, 200, 200))`
// Appeler RecreateThemeBrush() à la place pour initialiser les deux brosses.

void CFilterBar::OnDestroy() {
    if (m_darkBrush) { DeleteObject(m_darkBrush); m_darkBrush = nullptr; }
    if (m_errorBrush) { DeleteObject(m_errorBrush); m_errorBrush = nullptr; }
    // ...
}
```

### CFilterBar::OnCtlColorEdit — Priorité correcte

**Déclaration FilterBar.h** : la déclaration existante a `LPARAM /*lParam*/` (paramètre commenté). Elle doit être mise à jour pour nommer `lParam` puisqu'on l'utilise.

```cpp
// FilterBar.h — déclaration à mettre à jour
LRESULT OnCtlColorEdit(UINT uMsg, WPARAM wParam, LPARAM lParam); // lParam nommé
```

```cpp
LRESULT CFilterBar::OnCtlColorEdit(UINT /*uMsg*/, WPARAM wParam, LPARAM lParam) {
    HWND hCtrl = reinterpret_cast<HWND>(lParam);
    CDCHandle dc(reinterpret_cast<HDC>(wParam));

    // Priorité 1 : erreur regex (champ texte uniquement)
    // m_errorBrush est pré-créé dans RecreateThemeBrush() (appelé depuis OnInitDialog
    // et OnThemeRefresh) — jamais de création lazy ici.
    if (hCtrl == GetDlgItem(IDC_QUICKFILTER_TEXT) && m_regexError) {
        dc.SetTextColor(Colors::RegexErrorText);
        dc.SetBkColor(Colors::RegexErrorBackground); // pas de RGB hardcodé
        return reinterpret_cast<LRESULT>(m_errorBrush);
    }

    // Priorité 2 : dark mode (champ texte uniquement — bouton Clear exclu)
    if (hCtrl == GetDlgItem(IDC_QUICKFILTER_TEXT) && ThemeManager::Get().IsDark()) {
        dc.SetTextColor(Colors::Text);
        dc.SetBkColor(Colors::WindowBackground);
        // Fallback sûr si m_darkBrush est null (avant premier WM_APP_THEME_REFRESH)
        // WM_CTLCOLOREDIT : retourner NULL est un comportement indéfini selon MSDN
        return reinterpret_cast<LRESULT>(
            m_darkBrush ? m_darkBrush : GetSysColorBrush(COLOR_WINDOW));
    }

    SetMsgHandled(FALSE);
    return 0;
}
```

### CFindDlg — Application depuis OnInitDialog()

`CFindDlg` est créée au démarrage (membre de MainFrame). Après un rafraîchissement de thème, `RecreateThemeBrush()` est appelé depuis `OnThemeRefresh()`. Si une `CFindDlg` était créée *après* le rafraîchissement initial (ce n'est pas le cas ici — elle est membre de MainFrame), son `OnInitDialog()` devrait appeler `RecreateThemeBrush()`. Documenter cette règle pour toute future fenêtre flottante.

---

## 13. IDs de ressources et menu

### Vérification resource.h

Dernier ID de commande : `ID_LOG_KERNEL_PASSTHROUGH = 32862` (vérifié dans resource.h).  
IDs 32863-32869 disponibles.

```cpp
// resource.h — ajouts
#define ID_OPTIONS_THEME_AUTO   32863
#define ID_OPTIONS_THEME_DARK   32864
#define ID_OPTIONS_THEME_LIGHT  32865
```

### DebugView++.rc — menu Options

```rc
MENUITEM "Dark Mode - Auto (Syst\xe8me)", ID_OPTIONS_THEME_AUTO
MENUITEM "Dark Mode - Toujours sombre",   ID_OPTIONS_THEME_DARK
MENUITEM "Dark Mode - Toujours clair",    ID_OPTIONS_THEME_LIGHT
```

Interface dans la langue de l'application (français pour l'interface système, anglais pour les options techniques — aligné sur le style existant des menus).

Aucun raccourci clavier ajouté (`\tAlt+F5` exclu — nécessiterait une entrée dans la table ACCELERATORS).

---

## 14. Matrix de compatibilité Windows

| Fonctionnalité | Statut | Build minimum |
|---|---|---|
| Palette owner-draw (client area) | **Garanti** par l'application | Toute version |
| `DWMWA_USE_IMMERSIVE_DARK_MODE` attribut 20 | **Officiel** — garanti | Windows 11 build 22000 |
| Attribut DWM 20 sous Windows 10 | Best effort, non garanti | inconnu — non officiel |
| Attribut DWM 19 sous Windows 10 | Best effort, non documenté | 1809 (17763) |
| Ordinal 133 `AllowDarkModeForWindow` | Best effort, privé | 1809+ (peut régresser) |
| Ordinal 135 `AllowDarkModeForApp` / `SetPreferredAppMode` | Best effort, privé | 1809+ (signature change 1903) |
| `"DarkMode_Explorer"` theme string | Best effort, non documenté | 1809+ |
| `SetWindowTheme(nullptr)` restauration | **Documenté** | Toute version |

**Affirmations supprimées** : "attribut 20 à partir de Win10 2004" et "à partir de Win10 1903" — non vérifiées, contradictoires, supprimées.

### Garanties de ForceDark

- **Garanti** : palette sombre du client area (owner-draw CLogView)
- **Best effort** : common controls (ListView, Header, scrollbars) via UxTheme privé
- **Best effort** : title bar sombre sous Windows 10
- **Documenté** : restauration de `DWMWA_COLOR_DEFAULT` en ForceLight et High Contrast (Windows 11 uniquement — `DWMWA_COLOR_DEFAULT` n'est pas disponible sous Windows 10)
- **Non garanti** : comportement des menus avec `AllowDark(1)` — à vérifier sur chaque build supporté

---

## 15. Tableau des surfaces — Phase 1

| Surface | Phase 1 | Note |
|---|---|---|
| Client area (owner-draw CLogView) | **Sombre garanti** | Contrôlé par l'application |
| Title bar | Best effort DWM | Garanti Win11, best effort Win10 |
| ListView fond + texte | Best effort UxTheme privé | LVM_SETBKCOLOR/SETTEXTCOLOR |
| Header | Best effort UxTheme privé | SetWindowTheme |
| Scrollbars ListView | Best effort UxTheme privé | Via `"DarkMode_Explorer"` |
| Tab control | **Clair assumé** | Hors périmètre Phase 1 |
| FilterBar (fond dialog) | **Clair assumé** | Hors Phase 2 |
| FilterBar — champ Edit | **Sombre** via WM_CTLCOLOREDIT | Garanti Phase 1 |
| FilterBar — bouton Clear | **Clair assumé** | Bouton Win32 standard |
| FilterBar — cases à cocher | **Clair assumé** | Boutons Win32 standard |
| FindDlg — fond dialog | **Clair assumé** | Hors Phase 2 |
| FindDlg — champ Edit | **Sombre** via WM_CTLCOLOREDIT | Garanti Phase 1 |
| FindDlg — bouton X | **Clair assumé** | Bouton Win32 standard |
| Status bar | **Clair assumé** | Hors Phase 1 |
| Toolbar | **Clair assumé** | Phase 2 |
| Rebar | **Clair assumé** | Phase 2 |
| Tooltips | **Clair assumé** | Hors périmètre Phase 1 |
| Menus | **Clair** — définitif | WM_UAHDRAWMENU exclu |
| Dialogs modaux (FilterDlg, etc.) | **Clair assumé** | Phase 2 |
| High Contrast | **Couleurs système** | Garanti — palette HC |

---

## 16. Fonctions pures testables

```cpp
// Pure functions — testables sans HWND, sans singleton
ThemeState ResolveThemeState(ThemeOverride, bool systemDark, bool highContrast);
ThemeOverride ParseThemeOverride(DWORD rawValue);
ThemePalette BuildThemePalette(ThemeKind kind, const SystemColors& sysColors);
double ContrastRatio(COLORREF foreground, COLORREF background);
```

### Tests automatisés à implémenter dans DebugviewppTest

```
ResolveThemeState :
  - Auto + clair → Light
  - Auto + sombre → Dark
  - ForceDark + clair système → Dark
  - ForceLight + sombre système → Light
  - ForceDark + HighContrast → HighContrast (HC prioritaire)
  - ForceLight + HighContrast → HighContrast

ParseThemeOverride :
  - Valeurs 0, 1, 2 → Auto, ForceDark, ForceLight
  - Valeurs 3, 99, MAXDWORD → Auto (fallback)

ContrastRatio :
  - Toutes les paires (texte, fond) de BuildThemePalette(Dark) ≥ 4.5:1
  - Toutes les paires de BuildThemePalette(Light) ≥ 4.5:1
  - RegexError : ~6.84:1 ✓
  - DragSelection dark : ~4.66:1 ✓

SetOverride no-op :
  - SetOverride(ForceDark) deux fois → Refresh appelé une seule fois

SystemColorsChanged sans changement dark/light :
  - Refresh(SystemColorsChanged) → Colors::Refresh() appelé même si Kind() inchangé

HC → ForceDark → HC :
  - Transitions correctes, palette restaurée

PostMessage échec :
  - m_pendingRefresh revient à false
```

---

## 17. Matrice de tests manuels

| # | Scénario | Résultat attendu | Type |
|---|---|---|---|
| 1 | Windows clair + Auto | App claire | Garanti |
| 2 | Windows sombre + Auto | App sombre, titre sombre, pas de flash | Best effort (titre) |
| 3 | Windows clair + ForceDark | LogView sombre, titre best effort | Garanti (client) |
| 4 | Windows sombre + ForceLight | LogView clair | Garanti (client) |
| 5 | Changement thème Windows en cours | Bascule sans redémarrage | Best effort |
| 6 | High Contrast activé | Couleurs système, pas de palette sombre | Garanti |
| 7 | HC → désactivé, retour Auto sombre | Palette sombre restaurée, couleurs filtres utilisateur inchangées | Garanti |
| 8 | Override persisté — redémarrage | Même mode qu'avant | Garanti |
| 9 | Valeur registre invalide — redémarrage | Fallback Auto | Garanti |
| 10 | Plusieurs onglets — changement thème | Tous mis à jour, aucun re-filtrage | Garanti |
| 11 | Onglet inactif | Mis à jour lors de WM_APP_THEME_REFRESH | Garanti |
| 12 | Créer un onglet après changement | Hérite du thème courant | Garanti |
| 13 | Quick filters actifs | Couleurs mises à jour, filtres inchangés | Garanti |
| 14 | Find surlignage | Fond sombre lisible | Garanti |
| 15 | FilterBar champ texte — dark | Fond sombre, pas de blanc | Garanti |
| 16 | FilterBar regex invalide — dark | Fond rouge visible | Garanti |
| 17 | ~10 changements de thème répétés | Aucune fuite GDI (GDI Objects dans Task Manager) | Garanti |
| 18 | Windows 10 1809 | Titre best effort, contrôles best effort | Best effort |
| 19 | Windows 11 | Comportement complet | Best effort (titre garanti) |
| 20 | `AllowDark(1)` — impact sur menus | Observer si menus changent | À vérifier sur chaque build |

---

## 18. Fichiers affectés

| Fichier | Modification |
|---|---|
| `application/include/DebugViewppLib/Colors.h` | Supprimer `const` sauf `Auto`, noms sémantiques, `Refresh(ThemeKind)` |
| `application/DebugViewppLib/Colors.cpp` | Impl `Refresh(ThemeKind)` avec palette contrastée et HC |
| `application/DebugViewpp/ThemeMessages.h` | **Nouveau** — `WM_APP_THEME_REFRESH = WM_APP+2` |
| `application/DebugViewpp/ThemeManager.h` | **Nouveau** — ThemeState, ThemeKind, ThemeOverride, ThemeRefreshReason, interface complète |
| `application/DebugViewpp/ThemeManager.cpp` | **Nouveau** — impl singleton, ResolveThemeState, Refresh, AttachMainWindow, DetachMainWindow |
| `application/DebugViewpp/DarkModeCompatibility.h` | **Nouveau** — ControlKind, interface isolation |
| `application/DebugViewpp/DarkModeCompatibility.cpp` | **Nouveau** — ordinals, détection build, best effort |
| `application/DebugViewpp/ThemePalette.h` | **Nouveau** — BuildThemePalette, ContrastRatio, SystemColors (tests purs) |
| `application/DebugViewpp/MainFrame.h` | UPDATE_UI_MAP, handlers thème, UpdateUI() mis à jour |
| `application/DebugViewpp/MainFrame.cpp` | LoadThemeOverride, init flow, OnSettingChange/ThemeChanged/SysColorChange/ActivateApp, OnThemeRefresh, SaveSettings |
| `application/DebugViewpp/LogView.h` | `RefreshThemeResources()` public |
| `application/DebugViewpp/LogView.cpp` | impl RefreshThemeResources, call sites Colors renommés, AddFilterView |
| `application/DebugViewpp/FilterBar.h` | `m_darkBrush`, `RecreateThemeBrush()` |
| `application/DebugViewpp/FilterBar.cpp` | Impl pinceau, OnCtlColorEdit mis à jour, OnDestroy mis à jour |
| `application/DebugViewpp/FindDlg.h` | `m_darkBrush`, `RecreateThemeBrush()`, `OnCtlColorEdit` |
| `application/DebugViewpp/FindDlg.cpp` | Idem FilterBar |
| `application/DebugViewpp/DebugView++.rc` | 3 items menu Options |
| `application/DebugViewpp/resource.h` | `ID_OPTIONS_THEME_AUTO=32863`, `DARK=32864`, `LIGHT=32865` |
| `application/DebugViewpp/CMakeLists.txt` | Ajouter `ThemeManager.cpp`, `DarkModeCompatibility.cpp`, `ThemePalette.h` (header seul), `dwmapi` et `uxtheme` dans `target_link_libraries(Debugviewpp ...)` |

---

## 19. Limitations volontairement acceptées — Phase 1

1. **Toolbar, Rebar, dialogs** : restent clairs en Phase 1 — délibéré, Phase 2
2. **Menus** : exclus définitivement — APIs non documentées, fragiles
3. **Couleurs filtres utilisateur** : non modifiées automatiquement — risque de perte de données
4. **Windows < 1809** : mode clair uniquement — Dark ignoré silencieusement
5. **Windows 10** : title bar et controls sont best effort — comportement non garanti selon le build
6. **Rendu identique garanti** uniquement sur Windows 11 build ≥ 22000
7. **AllowDark(1) et menus** : impact à vérifier sur chaque build supporté — non garanti inoffensif
