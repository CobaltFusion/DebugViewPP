# Dark Theme Phase 1 — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Ajouter un thème clair/sombre dynamique (Auto/ForceDark/ForceLight + High Contrast prioritaire) en isolant les APIs uxtheme privées, sans relancer les filtres ni recalculer les logs.

**Architecture:** `ThemePalette` (DebugViewppLib) fabrique la palette ; `ThemeState` (DebugViewpp) résout le thème à partir de l'environnement Windows ; `DarkModeCompatibility` (class) isole les APIs privées ; `ThemeManager` (orchestrateur) coordonne init, refresh coalescent et dispatch.

**Tech Stack:** C++20, WTL/ATL, Win32, Boost.Test, CMake VS2026

**Spec:** `docs/superpowers/specs/2026-09-08-dark-theme-design.md` (Révision 5)

**Plan révisé depuis :** `2026-09-08-dark-theme.md` (plan révisé externe)

**Révision 3 :** corrections suite à la 2e revue externe (verdict 6,5/10) — sélection de famille d'API privée bornée explicitement (P0), `#include <dwmapi.h>` manquant (P0), CMakeLists mis à jour à chaque tâche créant un .cpp au lieu d'être différé en Task 8 (P0 — les builds intermédiaires ne compilaient pas réellement le nouveau code), fallback `OnCtlColorEdit` corrigé (P0), `ConsumeRefresh()` renvoie un `bool` pour éviter un refresh complet inutile sur chaque `ActivationProbe`, `FilterBar`/`FindDlg` appellent `RefreshThemeResources()` (pas seulement `RecreateThemeBrush()`) dans `OnInitDialog`, libellés de menu uniformisés en anglais (langue réelle de l'app), tests `BOOST_CHECK` pour les comparaisons d'enum class.

## Global Constraints

- CMake target : `Debugviewpp` (pas DebugViewpp, pas DebugView++)
- Test runner : `bin\Release\DebugviewppTest.exe` (Boost.Test)
- Build : `cmake --build vs2026 --config Release --parallel`
- `Colors::Auto` reste `extern const COLORREF` — jamais modifié
- WM_APP+0 = WM_FIRST, WM_APP+1 = WM_SYSTEMTRAYICON → `WM_APP_THEME_REFRESH = WM_APP+2`
- Aucune API uxtheme (ordinals/chaînes privées) hors de `DarkModeCompatibility.cpp`
- `ThemeManager` n'a pas de membre dans `CMainFrame` — accès via `ThemeManager::Get()`
- `RefreshThemeResources()` n'appelle jamais `ApplyFilters()`, `SyncFilterBarFromCurrentView()`, `RebuildQuickFilters()`
- `GetSysColorBrush()` retourne un brush système géré par Windows — **ne jamais DeleteObject dessus**
- `DwmSetWindowAttribute(hwnd, 20, ...)` est un *best effort* : officiellement supporté à partir de Windows 11 build 22000, il demande à Windows de respecter le mode sombre applicatif mais ne garantit pas visuellement une barre de titre sombre si le thème système est clair. Un échec n'est jamais fatal.
- Fabrique unique de palette : `BuildThemePalette()`. `Colors::Refresh` et les tests utilisent exactement cette fonction
- `ThemeKind` appartient à `ThemePalette.h` (DebugViewppLib) ; `ThemeOverride` appartient à `ThemeState.h` (DebugViewpp)
- Initialisation process-level **avant** `CMainFrame::Create/CreateEx`, pas dans `OnCreate`

---

## Invariants non négociables

1. High Contrast gagne toujours, quelle que soit la préférence.
2. Une seule fabrique produit `ThemePalette` — `BuildThemePalette()`.
3. `Colors::Refresh` appelle `BuildThemePalette` ; les tests aussi — mêmes fichiers sources.
4. Aucun ordinal UxTheme, type privé ou chaîne de thème privée hors de `DarkModeCompatibility.cpp`.
5. Un build Windows inconnu ne reçoit aucun appel privé.
6. Toutes les ressources GDI possédées ont une durée de vie explicite et symétrique.
7. Un changement de thème ne relance ni filtre, ni recherche, ni ingestion de logs.
8. Chaque tranche compile avant tout commit.

---

## File Map

| Fichier | Action | Responsabilité |
|---|---|---|
| `application/include/DebugViewppLib/ThemePalette.h` | Créer | `ThemeKind`, `SystemColors`, `ThemePalette`, `BuildThemePalette`, `ContrastRatio` (pur — aucun appel Win32) |
| `application/DebugViewppLib/ThemePalette.cpp` | Créer | Impl `BuildThemePalette`, `ContrastRatio` |
| `application/include/DebugViewppLib/Colors.h` | Modifier | Noms sémantiques, `Refresh(ThemeKind)`, `Current()`, `ReadSystemColors()` |
| `application/DebugViewppLib/Colors.cpp` | Modifier | Impl `Refresh`, `Current`, `ReadSystemColors` via `BuildThemePalette` |
| `application/DebugViewpp/ThemeMessages.h` | Créer | `WM_APP_THEME_REFRESH = WM_APP+2` |
| `application/DebugViewpp/ThemeState.h` | Créer | `ThemeOverride`, `NativeProcessMode`, `ThemeEnvironment`, `ResolveThemeKind`, `ResolveNativeProcessMode`, `ParseThemeOverride` |
| `application/DebugViewpp/ThemeState.cpp` | Créer | Impl fonctions pures |
| `application/DebugViewpp/DarkModeCompatibility.h` | Créer | Class `DarkModeCompatibility`, `NativeControlRole`, `DarkModeCapabilities` |
| `application/DebugViewpp/DarkModeCompatibility.cpp` | Créer | Impl chargement ordinals, détection build, application par rôle |
| `application/DebugViewpp/ThemeManager.h` | Créer | `ThemeManager` singleton, `ThemeRefreshReason` (bitmask) |
| `application/DebugViewpp/ThemeManager.cpp` | Créer | Impl init, refresh coalescent, dispatch |
| `application/DebugViewpp/LogView.h` | Modifier | `RefreshThemeResources()` public |
| `application/DebugViewpp/LogView.cpp` | Modifier | Impl, Colors call sites migrés |
| `application/DebugViewpp/FilterBar.h` | Modifier | `m_darkBrush`, `RecreateThemeBrush()`, `RefreshThemeResources()` public |
| `application/DebugViewpp/FilterBar.cpp` | Modifier | Impl brosses, OnCtlColorEdit |
| `application/DebugViewpp/FindDlg.h` | Modifier | Idem FilterBar |
| `application/DebugViewpp/FindDlg.cpp` | Modifier | Idem FilterBar |
| `application/DebugViewpp/resource.h` | Modifier | `ID_OPTIONS_THEME_AUTO/DARK/LIGHT` |
| `application/DebugViewpp/DebugView++.rc` | Modifier | Items menu Options |
| `application/DebugViewpp/MainFrame.h` | Modifier | `UPDATE_UI_MAP`, handlers thème |
| `application/DebugViewpp/MainFrame.cpp` | Modifier | Init séquence, handlers, save/load |
| `application/DebugViewpp/CMakeLists.txt` | Modifier | `ThemeState.cpp` (Task 1), `DarkModeCompatibility.cpp` + `dwmapi`/`uxtheme` (Task 3), `ThemeManager.cpp` (Task 4) — chacun ajouté dans la tâche qui le crée |
| `application/DebugViewppLib/CMakeLists.txt` | Modifier | Ajouter `ThemePalette.cpp` |
| `application/DebugViewppTest/DebugView++Test.cpp` | Modifier | Tests Boost.Test |
| `application/DebugViewppTest/CMakeLists.txt` | Modifier | Lier `ThemeState.cpp` (pas `ThemePalette.cpp`, déjà dans `dv::library`) |

---

## Task 0 : Audit du dépôt — Baseline obligatoire

**But :** Remplacer toutes les hypothèses de ce plan par des faits vérifiés. Ne pas modifier de code.

- [ ] **Step 0.1 : État git et baseline**

```bash
git status --short
cmake --build vs2026 --config Release --parallel
bin\Release\DebugviewppTest.exe
```

Consigner : tests passants, tests échouants préexistants.

- [ ] **Step 0.2 : Localiser le point d'entrée de CMainFrame**

```
rg -n "CMainFrame|CreateEx|::Create\b" application/DebugViewpp/DebugView++.cpp
```

Vérifier où `CMainFrame::Create` ou `CreateEx` est appelé. C'est là que l'init process-level doit être placée **avant** la création.

- [ ] **Step 0.3 : Inventorier Colors et ses consommateurs**

```
rg -n "Colors::|namespace Colors|COLORREF" application --type h
rg -n "Colors::" application/DebugViewpp/LogView.cpp
```

Produire la liste complète des call sites : `Colors::BackGround`, `Colors::Text`, `Colors::Highlight`, `Colors::Selection`, `Colors::ItemHighlight`, `Colors::ItemHighlightText`.

- [ ] **Step 0.4 : Identifier le mécanisme de persistance**

```
rg -n "SaveSettings|LoadSettings|RegGetDWORD|RegSetDWORD|CRegKey" application/DebugViewpp/MainFrame.cpp
```

Identifier la clé de registre exacte et le helper utilisé.

- [ ] **Step 0.5 : IDs WM_APP et commandes libres**

```
rg -n "WM_APP" application/DebugViewpp/MainFrame.h
rg -n "#define ID_OPTIONS" application/DebugViewpp/resource.h
```

Confirmer : `WM_APP+0 = WM_FIRST`, `WM_APP+1 = WM_SYSTEMTRAYICON`, premier ID libre = 32863.

- [ ] **Step 0.6 : Inventorier les contrôles natifs enfants de MainFrame**

```
rg -n "m_statusBar|m_cmdBar|m_TabCtrl|m_filterBar|m_findDlg|m_rebar" application/DebugViewpp/MainFrame.h
```

Lister les HWND à recevoir `WM_SYSCOLORCHANGE`.

- [ ] **Step 0.7 : CMakeLists de DebugViewppLib**

Lire `application/DebugViewppLib/CMakeLists.txt` pour connaître la forme exacte d'ajout de sources.

- [ ] **Step 0.8 : Note d'audit**

Produire une note interne résumant : point d'entrée exact, helper registre exact, ID WM_APP+2 confirmé ou à corriger, liste des contrôles enfants.

**Exit criterion :** Aucun code modifié. Toutes les hypothèses du plan confirmées ou corrigées.

---

## Task 1 : Domaine pur — ThemePalette + ThemeState + Tests

**Files:**
- Create: `application/include/DebugViewppLib/ThemePalette.h`
- Create: `application/DebugViewppLib/ThemePalette.cpp`
- Create: `application/DebugViewpp/ThemeState.h`
- Create: `application/DebugViewpp/ThemeState.cpp`
- Modify: `application/DebugViewppTest/DebugView++Test.cpp`
- Modify: `application/DebugViewppTest/CMakeLists.txt`
- Modify: `application/DebugViewppLib/CMakeLists.txt`
- Modify: `application/DebugViewpp/CMakeLists.txt` (ajouter `ThemeState.cpp` — utilisé par `MainFrame.cpp` dès Task 7, doit compiler dans l'exe dès sa création, pas en Task 8)

**Interfaces:**
- Produces: `ThemeKind`, `SystemColors`, `ThemePalette`, `BuildThemePalette(ThemeKind, SystemColors)`, `ContrastRatio(COLORREF, COLORREF)`
- Produces: `ThemeOverride`, `NativeProcessMode`, `ThemeEnvironment`, `ResolveThemeKind`, `ResolveNativeProcessMode`, `ParseThemeOverride`

- [ ] **Step 1.1 : Créer ThemePalette.h dans DebugViewppLib**

```cpp
// application/include/DebugViewppLib/ThemePalette.h
#pragma once
#include <windows.h>
#include <cstdint>

namespace fusion {
namespace debugviewpp {

enum class ThemeKind : std::uint8_t { Light, Dark, HighContrast };

struct SystemColors
{
    COLORREF window        = RGB(255,255,255);
    COLORREF windowText    = RGB(  0,  0,  0);
    COLORREF highlight     = RGB(  0,120,215);
    COLORREF highlightText = RGB(255,255,255);
    COLORREF grayText      = RGB(109,109,109);
    COLORREF buttonFace    = RGB(240,240,240);
    COLORREF buttonText    = RGB(  0,  0,  0);
    COLORREF buttonShadow  = RGB(160,160,160);
};

struct ThemePalette
{
    COLORREF windowBackground      = RGB(255,255,255);
    COLORREF text                  = RGB(  0,  0,  0);
    COLORREF selectionBackground   = RGB(  0,120,215);
    COLORREF selectionText         = RGB(255,255,255);
    COLORREF findBackground        = RGB(255,255, 55);
    COLORREF findText              = RGB(  0,  0,  0);
    COLORREF dragSelectionBackground = RGB(128,255,255);
    COLORREF dragSelectionText     = RGB(  0,  0,  0);
    COLORREF quickFilterBackground = RGB(144,238,144);
    COLORREF quickFilterText       = RGB(  0,  0,  0);
    COLORREF regexErrorBackground  = RGB(255,100,100);
    COLORREF regexErrorText        = RGB( 10, 10, 10);
    COLORREF separator             = RGB(208,212,208);
};

// Unique fabrique — Colors::Refresh et les tests utilisent cette fonction
ThemePalette BuildThemePalette(ThemeKind kind, const SystemColors& systemColors);

// Formule WCAG 2.1 sRGB — pour les tests
double ContrastRatio(COLORREF foreground, COLORREF background);

// ReadSystemColors() vit dans Colors.h (DebugViewppLib) — pas ici : ce fichier ne
// doit contenir aucun appel Win32 (GetSysColor etc.) pour rester purement testable.

} // namespace debugviewpp
} // namespace fusion
```

- [ ] **Step 1.2 : Créer ThemePalette.cpp dans DebugViewppLib**

```cpp
// application/DebugViewppLib/ThemePalette.cpp
#include "DebugViewppLib/ThemePalette.h"
#include <cmath>
#include <algorithm>

namespace fusion {
namespace debugviewpp {

// ReadSystemColors() est implementee dans Colors.cpp (Task 2), pas ici : ce fichier
// ne fait aucun appel Win32, ce qui le rend testable sans mock (voir Task 1 tests).

ThemePalette BuildThemePalette(ThemeKind kind, const SystemColors& s)
{
    ThemePalette p;
    if (kind == ThemeKind::HighContrast)
    {
        p.windowBackground        = s.window;
        p.text                    = s.windowText;
        p.selectionBackground     = s.highlight;
        p.selectionText           = s.highlightText;
        p.findBackground          = s.highlight;
        p.findText                = s.highlightText;
        p.dragSelectionBackground  = s.highlight;
        p.dragSelectionText        = s.highlightText;
        p.quickFilterBackground   = s.highlight;
        p.quickFilterText         = s.highlightText;
        p.regexErrorBackground    = s.highlight;
        p.regexErrorText          = s.highlightText;
        // Séparateur : 3:1 minimum avec window
        p.separator               = s.buttonShadow;
    }
    else if (kind == ThemeKind::Dark)
    {
        p.windowBackground        = RGB( 30,  30,  30);
        p.text                    = RGB(220, 220, 220);
        p.selectionBackground     = RGB( 40,  80, 140); // ~5.84:1 avec RGB(220,220,220)
        p.selectionText           = RGB(220, 220, 220);
        p.findBackground          = RGB(160, 140,   0); // texte noir ~4.8:1
        p.findText                = RGB( 10,  10,  10);
        p.dragSelectionBackground  = RGB( 30, 100, 145); // ~6.4:1 avec blanc pur
        p.dragSelectionText        = RGB(255, 255, 255);
        p.quickFilterBackground   = RGB( 30, 100,  30); // ~5.4:1 avec blanc
        p.quickFilterText         = RGB(220, 220, 220);
        p.regexErrorBackground    = RGB(255, 100, 100); // ~6.84:1 avec texte noir
        p.regexErrorText          = RGB( 10,  10,  10);
        p.separator               = RGB(110, 110, 110); // >3:1 avec RGB(30,30,30)
    }
    else // Light
    {
        p.windowBackground        = s.window;
        p.text                    = s.windowText;
        p.selectionBackground     = s.highlight;
        p.selectionText           = s.highlightText;
        p.findBackground          = RGB(255, 255,  55);
        p.findText                = RGB(  0,   0,   0);
        p.dragSelectionBackground  = RGB(128, 255, 255);
        p.dragSelectionText        = RGB(  0,   0,   0);
        p.quickFilterBackground   = RGB(144, 238, 144);
        p.quickFilterText         = RGB(  0,   0,   0);
        p.regexErrorBackground    = RGB(255, 100, 100);
        p.regexErrorText          = RGB( 10,  10,  10);
        p.separator               = RGB(208, 212, 208);
    }
    return p;
}

static double LinearizeChannel(BYTE c)
{
    double s = c / 255.0;
    return (s <= 0.04045) ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
}

static double RelativeLuminance(COLORREF color)
{
    return 0.2126 * LinearizeChannel(GetRValue(color))
         + 0.7152 * LinearizeChannel(GetGValue(color))
         + 0.0722 * LinearizeChannel(GetBValue(color));
}

double ContrastRatio(COLORREF fg, COLORREF bg)
{
    double L1 = RelativeLuminance(fg);
    double L2 = RelativeLuminance(bg);
    if (L1 < L2) std::swap(L1, L2);
    return (L1 + 0.05) / (L2 + 0.05);
}

} // namespace debugviewpp
} // namespace fusion
```

- [ ] **Step 1.3 : Créer ThemeState.h dans DebugViewpp**

```cpp
// application/DebugViewpp/ThemeState.h
#pragma once
#include "DebugViewppLib/ThemePalette.h" // pour ThemeKind
#include <cstdint>

namespace fusion {
namespace debugviewpp {

enum class ThemeOverride : std::uint8_t { Auto = 0, ForceDark = 1, ForceLight = 2 };

enum class NativeProcessMode : std::uint8_t { Default, AllowDark };

struct ThemeEnvironment
{
    bool highContrast = false;
    bool systemDark   = false;
};

// Fonctions pures — aucune dépendance HWND, registre, GetSysColor
ThemeKind         ResolveThemeKind(ThemeOverride pref, const ThemeEnvironment& env) noexcept;
NativeProcessMode ResolveNativeProcessMode(ThemeOverride pref, const ThemeEnvironment& env) noexcept;
ThemeOverride     ParseThemeOverride(std::uint32_t rawValue) noexcept;

} // namespace debugviewpp
} // namespace fusion
```

- [ ] **Step 1.4 : Créer ThemeState.cpp**

```cpp
// application/DebugViewpp/ThemeState.cpp
#include "ThemeState.h"

namespace fusion {
namespace debugviewpp {

ThemeKind ResolveThemeKind(ThemeOverride pref, const ThemeEnvironment& env) noexcept
{
    if (env.highContrast) return ThemeKind::HighContrast;
    if (pref == ThemeOverride::ForceDark)  return ThemeKind::Dark;
    if (pref == ThemeOverride::ForceLight) return ThemeKind::Light;
    return env.systemDark ? ThemeKind::Dark : ThemeKind::Light;
}

NativeProcessMode ResolveNativeProcessMode(ThemeOverride pref, const ThemeEnvironment& env) noexcept
{
    // Ne jamais utiliser ForceDark(2) au niveau process — risque d'assombrir les menus
    // HighContrast et ForceLight → Default ; Auto et ForceDark → AllowDark
    if (env.highContrast)                    return NativeProcessMode::Default;
    if (pref == ThemeOverride::ForceLight)   return NativeProcessMode::Default;
    return NativeProcessMode::AllowDark;
}

ThemeOverride ParseThemeOverride(std::uint32_t rawValue) noexcept
{
    switch (rawValue)
    {
    case 1:  return ThemeOverride::ForceDark;
    case 2:  return ThemeOverride::ForceLight;
    default: return ThemeOverride::Auto;
    }
}

} // namespace debugviewpp
} // namespace fusion
```

- [ ] **Step 1.5 : Ajouter ThemePalette.cpp à DebugViewppLib CMakeLists.txt**

Dans `application/DebugViewppLib/CMakeLists.txt`, ajouter `ThemePalette.cpp` à la liste des sources (suivre le pattern existant).

- [ ] **Step 1.6 : Ajouter ThemeState.cpp aux tests**

Dans `application/DebugViewppTest/CMakeLists.txt` :

```cmake
add_executable(${PROJECT_NAME}
    DebugView++Test.cpp
    ../DebugViewpp/ThemeState.cpp
)
```

**Ne pas ajouter `ThemePalette.cpp` ici.** `DebugviewppTest` lie déjà `dv::library` (voir `target_link_libraries` existant), qui contient déjà `ThemePalette.cpp` (Step 1.5). Le compiler une seconde fois directement dans l'exécutable de test est inutile — l'édition de liens résout déjà `BuildThemePalette`/`ContrastRatio`/`ReadSystemColors` depuis la bibliothèque statique — et risque une divergence ODR silencieuse si les options de compilation du test diffèrent un jour de celles de `DebugView++Lib`.

- [ ] **Step 1.6b : Ajouter ThemeState.cpp à l'exécutable principal**

Dans `application/DebugViewpp/CMakeLists.txt`, ajouter `ThemeState.cpp` à la liste de sources de `add_executable(Debugviewpp ...)` (suivre le pattern existant). Nécessaire dès maintenant : `ThemeManager.cpp` (Task 4) et `MainFrame.cpp` (Task 7) en dépendent, et chaque tranche doit compiler avant son commit (Invariant 8) — attendre Task 8 pour l'ajouter romprait l'édition de liens de Debugviewpp dès la Task 4.

- [ ] **Step 1.7 : Écrire les tests Boost.Test**

Dans `DebugView++Test.cpp`, ajouter les includes :

```cpp
#include "DebugViewppLib/ThemePalette.h"
#include "DebugViewpp/ThemeState.h"
```

Puis dans le test suite :

```cpp
BOOST_AUTO_TEST_SUITE(DarkThemeTest)

// --- ResolveThemeKind ---
// NOTE: BOOST_CHECK (pas BOOST_TEST) pour les comparaisons d'enum class ci-dessous —
// BOOST_TEST tente de logger les deux operandes via operator<<, absent sur ces enum
// class ; BOOST_CHECK se contente de bool-convertir l'expression, sans exigence d'impression.
BOOST_AUTO_TEST_CASE(Resolve_Auto_Light)
{
    ThemeEnvironment env{false, false};
    BOOST_CHECK(ResolveThemeKind(ThemeOverride::Auto, env) == ThemeKind::Light);
}
BOOST_AUTO_TEST_CASE(Resolve_Auto_Dark)
{
    ThemeEnvironment env{false, true};
    BOOST_CHECK(ResolveThemeKind(ThemeOverride::Auto, env) == ThemeKind::Dark);
}
BOOST_AUTO_TEST_CASE(Resolve_ForceDark_SystemLight)
{
    ThemeEnvironment env{false, false};
    BOOST_CHECK(ResolveThemeKind(ThemeOverride::ForceDark, env) == ThemeKind::Dark);
}
BOOST_AUTO_TEST_CASE(Resolve_ForceLight_SystemDark)
{
    ThemeEnvironment env{false, true};
    BOOST_CHECK(ResolveThemeKind(ThemeOverride::ForceLight, env) == ThemeKind::Light);
}
BOOST_AUTO_TEST_CASE(Resolve_HighContrast_Wins_ForceDark)
{
    ThemeEnvironment env{true, false};
    BOOST_CHECK(ResolveThemeKind(ThemeOverride::ForceDark, env) == ThemeKind::HighContrast);
}
BOOST_AUTO_TEST_CASE(Resolve_HighContrast_Wins_ForceLight)
{
    ThemeEnvironment env{true, true};
    BOOST_CHECK(ResolveThemeKind(ThemeOverride::ForceLight, env) == ThemeKind::HighContrast);
}

// --- NativeProcessMode ---
BOOST_AUTO_TEST_CASE(NativeMode_ForceDark_AllowDark)
{
    ThemeEnvironment env{false, false};
    BOOST_CHECK(ResolveNativeProcessMode(ThemeOverride::ForceDark, env) == NativeProcessMode::AllowDark);
}
BOOST_AUTO_TEST_CASE(NativeMode_ForceLight_Default)
{
    ThemeEnvironment env{false, true};
    BOOST_CHECK(ResolveNativeProcessMode(ThemeOverride::ForceLight, env) == NativeProcessMode::Default);
}
BOOST_AUTO_TEST_CASE(NativeMode_HighContrast_Default)
{
    ThemeEnvironment env{true, true};
    BOOST_CHECK(ResolveNativeProcessMode(ThemeOverride::ForceDark, env) == NativeProcessMode::Default);
}

// --- ParseThemeOverride ---
BOOST_AUTO_TEST_CASE(Parse_ValidValues)
{
    BOOST_CHECK(ParseThemeOverride(0) == ThemeOverride::Auto);
    BOOST_CHECK(ParseThemeOverride(1) == ThemeOverride::ForceDark);
    BOOST_CHECK(ParseThemeOverride(2) == ThemeOverride::ForceLight);
}
BOOST_AUTO_TEST_CASE(Parse_InvalidFallsToAuto)
{
    BOOST_CHECK(ParseThemeOverride(3)           == ThemeOverride::Auto);
    BOOST_CHECK(ParseThemeOverride(0xFFFFFFFF)  == ThemeOverride::Auto);
}

// --- ContrastRatio ---
BOOST_AUTO_TEST_CASE(Contrast_BlackOnWhite_Is21)
{
    BOOST_TEST(ContrastRatio(RGB(0,0,0), RGB(255,255,255)) >= 20.9);
}
BOOST_AUTO_TEST_CASE(Contrast_SameColor_Is1)
{
    double r = ContrastRatio(RGB(128,128,128), RGB(128,128,128));
    BOOST_TEST(r >= 0.99); BOOST_TEST(r <= 1.01);
}

// --- Dark palette contrasts ≥ 4.5:1 ---
BOOST_AUTO_TEST_CASE(DarkPalette_AllTextPairs)
{
    SystemColors sys{};
    auto p = BuildThemePalette(ThemeKind::Dark, sys);
    constexpr double k = 4.5;
    BOOST_TEST(ContrastRatio(p.text,              p.windowBackground)        >= k);
    BOOST_TEST(ContrastRatio(p.selectionText,     p.selectionBackground)     >= k);
    BOOST_TEST(ContrastRatio(p.findText,          p.findBackground)          >= k);
    BOOST_TEST(ContrastRatio(p.dragSelectionText, p.dragSelectionBackground) >= k);
    BOOST_TEST(ContrastRatio(p.quickFilterText,   p.quickFilterBackground)   >= k);
    BOOST_TEST(ContrastRatio(p.regexErrorText,    p.regexErrorBackground)    >= k);
}
BOOST_AUTO_TEST_CASE(DarkPalette_Separator_3to1)
{
    SystemColors sys{};
    auto p = BuildThemePalette(ThemeKind::Dark, sys);
    BOOST_TEST(ContrastRatio(p.separator, p.windowBackground) >= 3.0);
}

// --- Light palette contrasts ---
BOOST_AUTO_TEST_CASE(LightPalette_HardcodedPairs)
{
    SystemColors sys{};
    auto p = BuildThemePalette(ThemeKind::Light, sys);
    constexpr double k = 4.5;
    BOOST_TEST(ContrastRatio(p.findText,          p.findBackground)          >= k);
    BOOST_TEST(ContrastRatio(p.dragSelectionText, p.dragSelectionBackground) >= k);
    BOOST_TEST(ContrastRatio(p.quickFilterText,   p.quickFilterBackground)   >= k);
    BOOST_TEST(ContrastRatio(p.regexErrorText,    p.regexErrorBackground)    >= k);
}

// --- HighContrast palette uses SystemColors ---
BOOST_AUTO_TEST_CASE(HCPalette_UsesInjectedColors)
{
    SystemColors sys{};
    sys.highlight     = RGB(0, 0, 200);
    sys.highlightText = RGB(255, 255, 0);
    sys.window        = RGB(0, 0, 0);
    auto p = BuildThemePalette(ThemeKind::HighContrast, sys);
    BOOST_TEST(p.windowBackground == sys.window);
    BOOST_TEST(p.findBackground   == sys.highlight);
    BOOST_TEST(p.findText         == sys.highlightText);
    BOOST_TEST(p.regexErrorBackground == sys.highlight);
}

// --- BuildThemePalette determinism ---
BOOST_AUTO_TEST_CASE(BuildThemePalette_IsDeterministic)
{
    SystemColors sys{};
    auto p1 = BuildThemePalette(ThemeKind::Dark, sys);
    auto p2 = BuildThemePalette(ThemeKind::Dark, sys);
    BOOST_TEST(p1.windowBackground == p2.windowBackground);
    BOOST_TEST(p1.text             == p2.text);
}

BOOST_AUTO_TEST_SUITE_END() // DarkThemeTest
```

- [ ] **Step 1.8 : Build + run tests**

```
cmake --build vs2026 --config Release --target DebugviewppTest --parallel
bin\Release\DebugviewppTest.exe --run_test=DarkThemeTest
```

Résultat attendu : tous les tests passent.

- [ ] **Step 1.9 : Commit**

```bash
git add application/include/DebugViewppLib/ThemePalette.h
git add application/DebugViewppLib/ThemePalette.cpp
git add application/DebugViewpp/ThemeState.h
git add application/DebugViewpp/ThemeState.cpp
git add application/DebugViewppLib/CMakeLists.txt
git add application/DebugViewpp/CMakeLists.txt
git add application/DebugViewppTest/CMakeLists.txt
git add application/DebugViewppTest/DebugView++Test.cpp
git commit -m "feat: dark theme — ThemePalette, ThemeState, tests purs (contraste, résolution)"
```

**Exit criterion :** `ThemeKind` a une seule définition (ThemePalette.h). `ThemeOverride` a une seule définition (ThemeState.h). Build complet vert. Tests verts.

---

## Task 2 : Colors — Migration vers ThemePalette (fabrique unique)

**Files:**
- Modify: `application/include/DebugViewppLib/Colors.h`
- Modify: `application/DebugViewppLib/Colors.cpp`

**Interfaces:**
- Produces: `Colors::Refresh(ThemeKind kind)` — appelle `BuildThemePalette`
- Produces: `const ThemePalette& Colors::Current()` — accès à la palette courante

- [ ] **Step 2.1 : Mettre à jour Colors.h**

```cpp
#pragma once
#include "windows.h"
#include "DebugViewppLib/ThemePalette.h"  // ThemeKind + ThemePalette

namespace fusion {
namespace debugviewpp {

namespace Colors {

extern const COLORREF Auto;  // sentinelle — const, JAMAIS modifié

// Accès sémantique direct (alias vers la palette courante — commodité pour les call sites)
COLORREF WindowBackground();
COLORREF Text();
COLORREF SelectionBackground();
COLORREF SelectionText();
COLORREF FindBackground();
COLORREF FindText();
COLORREF DragSelectionBackground();
COLORREF DragSelectionText();
COLORREF QuickFilterBackground();
COLORREF QuickFilterText();
COLORREF RegexErrorBackground();
COLORREF RegexErrorText();
COLORREF Separator();

// Appel par ThemeManager — relit les couleurs système et construit la palette
void Refresh(ThemeKind kind);

// Accès à la palette complète courante
const ThemePalette& Current();

// Lit les couleurs système Windows courantes — seul point d'appel GetSysColor()
// pour le domaine du thème (ThemePalette.h/.cpp reste pur, sans appel Win32)
SystemColors ReadSystemColors();

} // namespace Colors

COLORREF GetRandomBackColor();
COLORREF GetRandomTextColor();
COLORREF GetRandomProcessColor();

} // namespace debugviewpp
} // namespace fusion
```

**Note sur la stratégie de migration :** Les fonctions `Colors::WindowBackground()` etc. permettent de migrer les call sites un à un sans changer toutes les signatures en même temps. Chaque fonction retourne `Colors::Current().champ`.

- [ ] **Step 2.2 : Mettre à jour Colors.cpp**

```cpp
#include "DebugViewppLib/Colors.h"
#include "DebugViewppLib/ThemePalette.h"
#include "CobaltFusion/Math.h"
#include <cstdlib>

namespace fusion {
namespace debugviewpp {

namespace Colors {

extern const COLORREF Auto = 0x80808080;

// Palette courante — initialisée Light (valides avant tout Refresh)
static ThemePalette s_current;

SystemColors ReadSystemColors()
{
    SystemColors c;
    c.window        = GetSysColor(COLOR_WINDOW);
    c.windowText    = GetSysColor(COLOR_WINDOWTEXT);
    c.highlight     = GetSysColor(COLOR_HIGHLIGHT);
    c.highlightText = GetSysColor(COLOR_HIGHLIGHTTEXT);
    c.grayText      = GetSysColor(COLOR_GRAYTEXT);
    c.buttonFace    = GetSysColor(COLOR_BTNFACE);
    c.buttonText    = GetSysColor(COLOR_BTNTEXT);
    c.buttonShadow  = GetSysColor(COLOR_BTNSHADOW);
    return c;
}

void Refresh(ThemeKind kind)
{
    // Unique point de construction de la palette
    s_current = BuildThemePalette(kind, ReadSystemColors());
}

const ThemePalette& Current() { return s_current; }

// Accesseurs inline — ne pas dupliquer de valeur
COLORREF WindowBackground()      { return s_current.windowBackground; }
COLORREF Text()                  { return s_current.text; }
COLORREF SelectionBackground()   { return s_current.selectionBackground; }
COLORREF SelectionText()         { return s_current.selectionText; }
COLORREF FindBackground()        { return s_current.findBackground; }
COLORREF FindText()              { return s_current.findText; }
COLORREF DragSelectionBackground() { return s_current.dragSelectionBackground; }
COLORREF DragSelectionText()     { return s_current.dragSelectionText; }
COLORREF QuickFilterBackground() { return s_current.quickFilterBackground; }
COLORREF QuickFilterText()       { return s_current.quickFilterText; }
COLORREF RegexErrorBackground()  { return s_current.regexErrorBackground; }
COLORREF RegexErrorText()        { return s_current.regexErrorText; }
COLORREF Separator()             { return s_current.separator; }

} // namespace Colors

// ... HsvToRgb, GetRandomColor, etc. — conserver tel quel
```

- [ ] **Step 2.3 : Migrer les call sites dans LogView.cpp**

Remplacer selon la table :

| Avant | Après |
|---|---|
| `Colors::BackGround` | `Colors::WindowBackground()` |
| `Colors::Text` (le COLORREF) | `Colors::Text()` |
| `TextColor(Colors::Highlight, Colors::Text)` (InsertHighlight Find) | `TextColor(Colors::FindBackground(), Colors::FindText())` |
| `TextColor(Colors::Selection, Colors::Text)` (GetSelectionHighlight) | `TextColor(Colors::DragSelectionBackground(), Colors::DragSelectionText())` |
| `Colors::ItemHighlight` (DrawItem) | `Colors::SelectionBackground()` |
| `Colors::ItemHighlightText` (DrawItem) | `Colors::SelectionText()` |
| `RGB(144,238,144)` dans RebuildQuickFilters | `Colors::QuickFilterBackground()` |
| `RGB(0,0,0)` texte Quick | `Colors::QuickFilterText()` |

- [ ] **Step 2.4 : Migrer CMyHeaderCtrl::Windows10Workaround**

```cpp
// Avant :
CPen graypen(CreatePen(PS_SOLID, 1, RGB(208, 212, 208)));
// Après :
CPen graypen(CreatePen(PS_SOLID, 1, Colors::Separator()));
```

- [ ] **Step 2.5 : Build complet**

```
cmake --build vs2026 --config Release --parallel
```

Corriger tout call site restant avec l'ancien nom.

- [ ] **Step 2.6 : Commit**

```bash
git add application/include/DebugViewppLib/Colors.h
git add application/DebugViewppLib/Colors.cpp
git add application/DebugViewpp/LogView.cpp
git commit -m "feat: dark theme Colors::Refresh via BuildThemePalette, migration sémantique"
```

**Exit criterion :** `rg -n "Colors::BackGround\|Colors::Highlight\|Colors::Selection\|Colors::ItemHighlight" application` retourne zéro résultat. Build vert.

---

## Task 3 : DarkModeCompatibility (class)

**Files:**
- Create: `application/DebugViewpp/DarkModeCompatibility.h`
- Create: `application/DebugViewpp/DarkModeCompatibility.cpp`
- Create: `application/DebugViewpp/ThemeMessages.h`

**Interfaces:**
- Produces: `DarkModeCompatibility` (class), `NativeControlRole`, `DarkModeCapabilities`
- Produces: `WM_APP_THEME_REFRESH`

- [ ] **Step 3.1 : Créer ThemeMessages.h**

```cpp
// application/DebugViewpp/ThemeMessages.h
#pragma once
#include <windows.h>
// WM_FIRST=WM_APP+0, WM_SYSTEMTRAYICON=WM_APP+1 (MainFrame.h vérifié en Task 0)
inline constexpr UINT WM_APP_THEME_REFRESH = WM_APP + 2;
```

- [ ] **Step 3.2 : Créer DarkModeCompatibility.h**

```cpp
// application/DebugViewpp/DarkModeCompatibility.h
#pragma once
#include <windows.h>
#include "DebugViewppLib/ThemePalette.h"  // ThemeKind
#include "DebugViewpp/ThemeState.h"       // NativeProcessMode

namespace fusion {
namespace debugviewpp {

enum class NativeControlRole : std::uint8_t
{
    MainWindow, ListView, Header, Edit, Button,
    Toolbar, Rebar, Tab, StatusBar, Tooltip, Dialog
};

struct DarkModeCapabilities
{
    bool officialDwm        = false; // DWMWA attr 20 (Win11 22000+)
    bool privateProcessMode = false; // ordinal 135
    bool privateWindowMode  = false; // ordinal 133
    bool nativeControlThemes = false; // "DarkMode_Explorer"
};

class DarkModeCompatibility
{
public:
    // Appeler avant la création de CMainFrame (init processus)
    DarkModeCapabilities InitializeProcess(NativeProcessMode mode);

    // Mettre à jour le mode processus (ThemeOverride changé)
    void UpdateProcessMode(NativeProcessMode mode);

    // Barre de titre — best effort
    void SetTitleBarDark(HWND hwnd, bool enabled);

    // Contrôle par rôle — rôles non supportés restent au thème par défaut
    void ApplyToControl(HWND hwnd, NativeControlRole role, ThemeKind kind);

    DarkModeCapabilities GetCapabilities() const { return m_caps; }

private:
    DWORD ReadWindowsBuildNumber() const;
    void LoadPrivateFunctions();

    DarkModeCapabilities m_caps;
    DWORD m_buildNumber = 0;

    // Pointeurs vers les APIs privees Win32 non documentees. Signatures alignees sur
    // l'ABI Win32 reelle (BOOL/int, pas bool/enum C++ — un mauvais type casserait l'appel).
    using FnAllowDarkModeForWindow = BOOL(WINAPI*)(HWND, BOOL);
    using FnSetPreferredAppMode    = int(WINAPI*)(int);
    using FnAllowDarkModeForApp    = void(WINAPI*)(BOOL); // 1809 uniquement
    FnAllowDarkModeForWindow m_fnAllowDarkModeForWindow = nullptr;
    FnSetPreferredAppMode    m_fnSetPreferredAppMode    = nullptr;
    FnAllowDarkModeForApp    m_fnAllowDarkModeForApp    = nullptr;
};

} // namespace debugviewpp
} // namespace fusion
```

- [ ] **Step 3.3 : Créer DarkModeCompatibility.cpp**

```cpp
// application/DebugViewpp/DarkModeCompatibility.cpp
#include "DarkModeCompatibility.h"
#include <uxtheme.h>
#include <dwmapi.h>  // DwmSetWindowAttribute — sans cet include, ne compile pas

namespace fusion {
namespace debugviewpp {

DWORD DarkModeCompatibility::ReadWindowsBuildNumber() const
{
    DWORD build = 0;
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
        0, KEY_READ, &hKey) == ERROR_SUCCESS)
    {
        WCHAR buf[32] = {};
        DWORD size = sizeof(buf);
        if (RegQueryValueExW(hKey, L"CurrentBuildNumber", nullptr,
            nullptr, reinterpret_cast<LPBYTE>(buf), &size) == ERROR_SUCCESS)
            build = static_cast<DWORD>(_wtoi(buf));
        RegCloseKey(hKey);
    }
    return build;
}

namespace {

// Famille d'API privée par plage de build — AUCUNE borne ouverte. Un build hors de
// toute plage explicitement validée retourne None (invariant 5 : aucun appel privé
// sur un build inconnu). Etendre une plage existante ou en ajouter une nouvelle est
// une décision délibérée future, jamais un effet de bord d'un `>=` non borné (P0 de
// la 2e revue : l'ancien code appelait l'ordinal 135 sur TOUT build >= 18362, y
// compris tous les builds Windows non encore sortis au moment de ce plan).
enum class PrivateApiFamily : std::uint8_t { None, Family1809, Family1903Plus };

PrivateApiFamily SelectPrivateApiFamily(DWORD build) noexcept
{
    // 1809 : AllowDarkModeForApp(BOOL) sur l'ordinal 135
    if (build >= 17763 && build < 18362) return PrivateApiFamily::Family1809;
    // 1903 jusqu'à Windows 11 24H2 (26100) : SetPreferredAppMode(int) sur l'ordinal 135.
    // Cette plage haute est un choix explicite, pas un oubli : si un build Windows plus
    // récent doit être supporté, ajouter une plage validée ici plutôt que d'élargir celle-ci.
    if (build >= 18362 && build <= 26100) return PrivateApiFamily::Family1903Plus;
    return PrivateApiFamily::None;
}

} // namespace

void DarkModeCompatibility::LoadPrivateFunctions()
{
    PrivateApiFamily family = SelectPrivateApiFamily(m_buildNumber);
    if (family == PrivateApiFamily::None) return; // build inconnu → aucun appel privé

    HMODULE hUxtheme = GetModuleHandleW(L"uxtheme.dll");
    if (!hUxtheme) return;

    m_fnAllowDarkModeForWindow = reinterpret_cast<FnAllowDarkModeForWindow>(
        GetProcAddress(hUxtheme, MAKEINTRESOURCEA(133)));

    if (family == PrivateApiFamily::Family1903Plus)
    {
        m_fnSetPreferredAppMode = reinterpret_cast<FnSetPreferredAppMode>(
            GetProcAddress(hUxtheme, MAKEINTRESOURCEA(135)));
    }
    else // Family1809
    {
        m_fnAllowDarkModeForApp = reinterpret_cast<FnAllowDarkModeForApp>(
            GetProcAddress(hUxtheme, MAKEINTRESOURCEA(135)));
    }
}

DarkModeCapabilities DarkModeCompatibility::InitializeProcess(NativeProcessMode mode)
{
    m_buildNumber = ReadWindowsBuildNumber();
    LoadPrivateFunctions();

    m_caps.privateProcessMode = (m_fnSetPreferredAppMode || m_fnAllowDarkModeForApp);
    m_caps.privateWindowMode  = (m_fnAllowDarkModeForWindow != nullptr);
    m_caps.nativeControlThemes = (m_buildNumber >= 17763);
    // DWMWA attr 20 officiel : Win11 22000+
    m_caps.officialDwm = (m_buildNumber >= 22000);

    UpdateProcessMode(mode);
    return m_caps;
}

void DarkModeCompatibility::UpdateProcessMode(NativeProcessMode mode)
{
    bool allowDark = (mode == NativeProcessMode::AllowDark);
    if (m_fnSetPreferredAppMode) m_fnSetPreferredAppMode(allowDark ? 1 : 0);
    if (m_fnAllowDarkModeForApp) m_fnAllowDarkModeForApp(allowDark ? TRUE : FALSE);
}

void DarkModeCompatibility::SetTitleBarDark(HWND hwnd, bool enabled)
{
    if (!hwnd || !IsWindow(hwnd)) return;
    BOOL val = enabled ? TRUE : FALSE;
    // Attr 20 (officiel Win11) — puis attr 19 (non documenté Win10) en fallback symétrique
    if (FAILED(DwmSetWindowAttribute(hwnd, 20, &val, sizeof(val))))
        DwmSetWindowAttribute(hwnd, 19, &val, sizeof(val));
    // Échec non fatal
}

void DarkModeCompatibility::ApplyToControl(HWND hwnd, NativeControlRole role, ThemeKind kind)
{
    if (!hwnd || !IsWindow(hwnd)) return;

    bool dark = (kind == ThemeKind::Dark);

    // AllowDarkModeForWindow — rôles qui le supportent
    if (m_fnAllowDarkModeForWindow &&
        (role == NativeControlRole::ListView || role == NativeControlRole::Header ||
         role == NativeControlRole::Edit))
    {
        m_fnAllowDarkModeForWindow(hwnd, dark ? TRUE : FALSE);
    }

    // SetWindowTheme par rôle
    LPCWSTR themeName = nullptr;
    if (dark && m_caps.nativeControlThemes)
    {
        switch (role)
        {
        case NativeControlRole::ListView:
        case NativeControlRole::Header:
        case NativeControlRole::Edit:
            themeName = L"DarkMode_Explorer";
            break;
        default:
            // Rôles non supportés restent au thème par défaut
            return;
        }
    }
    // nullptr en clair ou rôle non supporté = restauration du thème par défaut
    SetWindowTheme(hwnd, themeName, nullptr);
}

} // namespace debugviewpp
} // namespace fusion
```

- [ ] **Step 3.4 : Ajouter DarkModeCompatibility.cpp et les libs à CMakeLists.txt**

Dans `application/DebugViewpp/CMakeLists.txt` :
- Ajouter `DarkModeCompatibility.cpp` à la liste de sources de `add_executable(Debugviewpp ...)`.
- Ajouter `dwmapi` et `uxtheme` à `target_link_libraries(Debugviewpp PRIVATE ...)`.

**Obligatoire dès maintenant, pas en Task 8** : sans ça, `DarkModeCompatibility.cpp` n'est jamais compilé et `DwmSetWindowAttribute`/`SetWindowTheme` ne sont jamais liés — le build "vert" du Step 3.5 serait un faux positif qui ne teste rien du nouveau code (Invariant 8).

- [ ] **Step 3.5 : Build partiel**

```
cmake --build vs2026 --config Release --target Debugviewpp --parallel
```

- [ ] **Step 3.6 : Commit**

```bash
git add application/DebugViewpp/ThemeMessages.h
git add application/DebugViewpp/DarkModeCompatibility.h
git add application/DebugViewpp/DarkModeCompatibility.cpp
git add application/DebugViewpp/CMakeLists.txt
git commit -m "feat: dark theme DarkModeCompatibility (class) + ThemeMessages"
```

**Exit criterion :** `rg -n "133|135|DarkMode_Explorer" application --type cpp` ne retourne de résultat que dans `DarkModeCompatibility.cpp`. Build vert.

---

## Task 4 : ThemeManager (orchestrateur + coalescence)

**Files:**
- Create: `application/DebugViewpp/ThemeManager.h`
- Create: `application/DebugViewpp/ThemeManager.cpp`

**Interfaces:**
- Consumes: `ThemeState.h` (ResolveThemeKind, etc.), `DarkModeCompatibility`, `Colors::Refresh`, `WM_APP_THEME_REFRESH`
- Produces: `ThemeManager::Get()`, `InitializeBeforeMainWindowCreate`, `Attach`, `Detach`, `RequestRefresh`, `SetOverride`, `GetOverride`, `Kind`, `IsDark`, `IsHighContrast`

- [ ] **Step 4.1 : Créer ThemeManager.h**

```cpp
// application/DebugViewpp/ThemeManager.h
#pragma once
#include "ThemeState.h"
#include "DarkModeCompatibility.h"
#include "ThemeMessages.h"
#include <cstdint>
#include <windows.h>

namespace fusion {
namespace debugviewpp {

// Bitmask de raisons — plusieurs événements peuvent s'accumuler
enum class ThemeRefreshReason : std::uint32_t
{
    None              = 0,
    Initialization    = 1 << 0,
    UserOverrideChanged = 1 << 1,
    SystemThemeChanged  = 1 << 2,
    SystemColorsChanged = 1 << 3,
    HighContrastChanged = 1 << 4,
    NativeThemeChanged  = 1 << 5,
    ActivationProbe   = 1 << 6,
    ChildCreated      = 1 << 7,
};
inline ThemeRefreshReason operator|(ThemeRefreshReason a, ThemeRefreshReason b)
{ return static_cast<ThemeRefreshReason>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b)); }
inline ThemeRefreshReason& operator|=(ThemeRefreshReason& a, ThemeRefreshReason b)
{ a = a | b; return a; }
inline bool HasFlag(ThemeRefreshReason mask, ThemeRefreshReason flag)
{ return (static_cast<uint32_t>(mask) & static_cast<uint32_t>(flag)) != 0; }

class ThemeManager
{
public:
    static ThemeManager& Get();

    // Appeler AVANT CMainFrame::Create — initialise le mode processus et la palette
    void InitializeBeforeMainWindowCreate(ThemeOverride loadedOverride);

    // Appeler dans OnCreate — attache le HWND, déclenche le premier refresh UI
    void Attach(HWND hwnd);

    // Appeler dans OnDestroy (pas OnClose) — annule le HWND et l'état pending
    void Detach(HWND hwnd);

    // Override utilisateur — ne touche pas au registre
    void SetOverride(ThemeOverride value);
    ThemeOverride GetOverride() const;

    // État mis en cache — ne lisent ni le registre ni les API système
    ThemeKind Kind() const;
    bool IsDark() const;
    bool IsHighContrast() const;

    // Ajoute les raisons au masque et poste WM_APP_THEME_REFRESH (si pas déjà en attente)
    void RequestRefresh(ThemeRefreshReason reasons);

    // Appele en debut de handler WM_APP_THEME_REFRESH — lit et vide les raisons
    // accumulees, resout le nouvel etat, reconstruit la palette si necessaire.
    // Renvoie false si rien de visible n'a change (ex. ActivationProbe sans aucun
    // changement d'environnement reel) : l'appelant peut alors sauter le refresh
    // complet des vues et le redraw, au lieu de tout reconstruire a chaque focus.
    bool ConsumeRefresh();

    DarkModeCompatibility& Compat() { return m_compat; }

private:
    ThemeManager() = default;
    ThemeManager(const ThemeManager&) = delete;
    ThemeManager& operator=(const ThemeManager&) = delete;

    ThemeEnvironment ReadEnvironment() const;

    ThemeOverride         m_preference     = ThemeOverride::Auto;
    ThemeEnvironment      m_environment    = {};
    ThemeKind             m_kind           = ThemeKind::Light;
    NativeProcessMode     m_processMode    = NativeProcessMode::Default;
    DarkModeCompatibility m_compat;
    HWND                  m_mainHwnd       = nullptr;
    bool                  m_pending        = false;
    ThemeRefreshReason    m_pendingReasons = ThemeRefreshReason::None;
};

} // namespace debugviewpp
} // namespace fusion
```

- [ ] **Step 4.2 : Créer ThemeManager.cpp**

```cpp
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
```

- [ ] **Step 4.3 : Ajouter ThemeManager.cpp à CMakeLists.txt**

Dans `application/DebugViewpp/CMakeLists.txt`, ajouter `ThemeManager.cpp` à la liste de sources de `add_executable(Debugviewpp ...)`. Obligatoire ici, pas en Task 8 (Invariant 8) : `ThemeManager.cpp` doit compiler et lier avant tout commit.

- [ ] **Step 4.4 : Build**

```
cmake --build vs2026 --config Release --target Debugviewpp --parallel
```

- [ ] **Step 4.5 : Commit**

```bash
git add application/DebugViewpp/ThemeManager.h
git add application/DebugViewpp/ThemeManager.cpp
git add application/DebugViewpp/CMakeLists.txt
git commit -m "feat: dark theme ThemeManager — coalescence, RequestRefresh, ConsumeRefresh"
```

**Exit criterion :** Build vert.

---

## Task 5 : Surfaces UI — LogView, FilterBar, FindDlg

**Files:**
- Modify: `application/DebugViewpp/LogView.h` — `RefreshThemeResources()` public
- Modify: `application/DebugViewpp/LogView.cpp` — impl
- Modify: `application/DebugViewpp/FilterBar.h` — `m_darkBrush`, `RecreateThemeBrush()`, `RefreshThemeResources()`
- Modify: `application/DebugViewpp/FilterBar.cpp` — impl
- Modify: `application/DebugViewpp/FindDlg.h` — idem FilterBar
- Modify: `application/DebugViewpp/FindDlg.cpp` — impl

- [ ] **Step 5.1 : LogView::RefreshThemeResources**

Dans `LogView.h`, ajouter dans la section `public:` :

```cpp
void RefreshThemeResources();
```

Dans `LogView.cpp`, inclure :

```cpp
#include "ThemeManager.h"
#include "DarkModeCompatibility.h"
```

Implémenter :

```cpp
void CLogView::RefreshThemeResources()
{
    // Interdits : ApplyFilters(), SyncFilterBarFromCurrentView(), RebuildQuickFilters()

    // 1. Couleurs Quick Filter sans reconstruire les regex.
    // m_quickFilters est un cache ephemere reconstruit a chaque frappe par
    // RebuildQuickFilters() (jamais persiste, voir LogView.h) : muter bgColor/fgColor
    // ici ne touche aucune couleur utilisateur sauvegardee. C'est la seule facon de
    // garder la couleur du highlight synchronisee avec le theme entre deux frappes,
    // puisque RefreshThemeResources() n'a pas le droit d'appeler RebuildQuickFilters().
    for (auto& filter : m_quickFilters)
    {
        if (filter.filterType == FilterType::Highlight)
        {
            filter.bgColor = Colors::QuickFilterBackground();
            filter.fgColor = Colors::QuickFilterText();
        }
    }

    // 2. SetWindowTheme sur ListView et Header
    ThemeKind kind = ThemeManager::Get().Kind();
    ThemeManager::Get().Compat().ApplyToControl(
        m_hWnd, NativeControlRole::ListView, kind);
    if (m_hdr.IsWindow())
        ThemeManager::Get().Compat().ApplyToControl(
            m_hdr.m_hWnd, NativeControlRole::Header, kind);

    // 3. Couleurs ListView
    SetBkColor(Colors::WindowBackground());
    SetTextBkColor(Colors::WindowBackground());
    SetTextColor(Colors::Text());

    // 4. Invalider la totalité
    Invalidate();
}
```

- [ ] **Step 5.2 : FilterBar — RecreateThemeBrush + RefreshThemeResources**

Dans `FilterBar.h`, ajouter en `private:` :

```cpp
HBRUSH m_darkBrush = nullptr;
```

Ajouter en `public:` :

```cpp
void RefreshThemeResources();
```

Ajouter une méthode `private:` :

```cpp
void RecreateThemeBrush();
```

Mettre à jour la déclaration de `OnCtlColorEdit` pour nommer `lParam` (enlever `/*lParam*/`) :

```cpp
LRESULT OnCtlColorEdit(UINT uMsg, WPARAM wParam, LPARAM lParam);
```

Ajouter includes :

```cpp
#include "ThemeManager.h"
```

Dans `FilterBar.cpp` :

```cpp
void CFilterBar::RecreateThemeBrush()
{
    if (m_darkBrush)  { DeleteObject(m_darkBrush);  m_darkBrush  = nullptr; }
    // m_errorBrush : SUPPRIMER la ligne existante RGB(255,200,200) dans OnInitDialog
    // et recréer ici avec la couleur sémantique
    if (m_errorBrush) { DeleteObject(m_errorBrush); m_errorBrush = nullptr; }
    if (IsWindow())
    {
        m_darkBrush  = CreateSolidBrush(Colors::WindowBackground());
        m_errorBrush = CreateSolidBrush(Colors::RegexErrorBackground());
    }
}

void CFilterBar::RefreshThemeResources()
{
    RecreateThemeBrush();
    ThemeKind kind = ThemeManager::Get().Kind();
    HWND hEdit = GetDlgItem(IDC_QUICKFILTER_TEXT);
    if (hEdit)
        ThemeManager::Get().Compat().ApplyToControl(
            hEdit, NativeControlRole::Edit, kind);
    Invalidate();
}
```

Dans `OnInitDialog` : **remplacer** `m_errorBrush = CreateSolidBrush(RGB(255, 200, 200));` par `RefreshThemeResources();` (pas seulement `RecreateThemeBrush()` : sans l'appel a `ApplyToControl`, le champ edit cree a l'ouverture n'aurait pas son theme natif tant qu'aucun `WM_APP_THEME_REFRESH` global ne survient).

Dans `OnDestroy` : ajouter `if (m_darkBrush) { DeleteObject(m_darkBrush); m_darkBrush = nullptr; }` (m_errorBrush est déjà détruit dans le code existant).

Mettre à jour `OnCtlColorEdit` :

```cpp
LRESULT CFilterBar::OnCtlColorEdit(UINT /*uMsg*/, WPARAM wParam, LPARAM lParam)
{
    HWND hCtrl = reinterpret_cast<HWND>(lParam);
    CDCHandle dc(reinterpret_cast<HDC>(wParam));

    // Priorité 1 : erreur regex — m_errorBrush pré-créé dans RecreateThemeBrush
    if (hCtrl == GetDlgItem(IDC_QUICKFILTER_TEXT) && m_regexError)
    {
        dc.SetTextColor(Colors::RegexErrorText());
        dc.SetBkColor(Colors::RegexErrorBackground());
        return reinterpret_cast<LRESULT>(m_errorBrush);
    }

    // Priorite 2 : dark mode (champ texte uniquement — Clear est un bouton)
    if (hCtrl == GetDlgItem(IDC_QUICKFILTER_TEXT) && ThemeManager::Get().IsDark())
    {
        // m_darkBrush est cree dans RecreateThemeBrush(), appelee des OnInitDialog
        // (via RefreshThemeResources()) : il ne doit normalement jamais etre null ici.
        // S'il l'est neanmoins (echec GDI), NE PAS fixer de couleurs de texte/fond
        // sombres tout en laissant le controle peindre avec un brush clair par defaut
        // (texte clair sur fond clair = illisible) : on laisse alors le traitement
        // par defaut gerer entierement l'apparence.
        if (m_darkBrush)
        {
            dc.SetTextColor(Colors::Text());
            dc.SetBkColor(Colors::WindowBackground());
            return reinterpret_cast<LRESULT>(m_darkBrush);
        }
        SetMsgHandled(FALSE);
        return 0;
    }

    SetMsgHandled(FALSE);
    return 0;
}
```

- [ ] **Step 5.3 : FindDlg — RefreshThemeResources**

Lire `FindDlg.h` et `FindDlg.cpp` pour connaître la structure exacte.

Appliquer le même pattern que FilterBar :
- `m_darkBrush = nullptr` en `private:`
- `RefreshThemeResources()` en `public:`
- `RecreateThemeBrush()` en `private:`
- `OnCtlColorEdit` pour `IDC_TEXT` uniquement (le bouton X est exclu), avec le même fallback "pas de m_darkBrush -> traitement par defaut" que FilterBar (jamais de texte clair sur brush clair)
- `OnInitDialog` : appeler `RefreshThemeResources()` (pas seulement `RecreateThemeBrush()`) — FindDlg est cree tardivement (premier Ctrl+F), un simple `RecreateThemeBrush()` laisserait le controle natif sans theme sombre jusqu'au prochain refresh global
- `OnDestroy` : `DeleteObject(m_darkBrush)`

- [ ] **Step 5.4 : Nouvelles vues — RefreshThemeResources au plus tôt**

Dans `MainFrame.cpp`, dans `AddFilterView(shared_ptr<CLogView> logview)`, après création valide du HWND :

```cpp
if (logview && logview->IsWindow())
    logview->RefreshThemeResources();
```

- [ ] **Step 5.5 : Build**

```
cmake --build vs2026 --config Release --parallel
```

- [ ] **Step 5.6 : Commit**

```bash
git add application/DebugViewpp/LogView.h
git add application/DebugViewpp/LogView.cpp
git add application/DebugViewpp/FilterBar.h
git add application/DebugViewpp/FilterBar.cpp
git add application/DebugViewpp/FindDlg.h
git add application/DebugViewpp/FindDlg.cpp
git commit -m "feat: dark theme — RefreshThemeResources dans LogView, FilterBar, FindDlg"
```

**Exit criterion :** `MainFrame` n'appelle aucune méthode `private:` d'un enfant. Aucun texte clair sur brush clair. Build vert.

---

## Task 6 : Resource IDs + Menu

**Files:**
- Modify: `application/DebugViewpp/resource.h`
- Modify: `application/DebugViewpp/DebugView++.rc`

- [ ] **Step 6.1 : Ajouter IDs dans resource.h**

Après `#define ID_LOG_KERNEL_PASSTHROUGH 32862` (vérifié en Task 0) :

```cpp
#define ID_OPTIONS_THEME_AUTO   32863
#define ID_OPTIONS_THEME_DARK   32864
#define ID_OPTIONS_THEME_LIGHT  32865
```

Mettre à jour `_APS_NEXT_COMMAND_VALUE` à `32866`.

- [ ] **Step 6.2 : Ajouter items menu dans DebugView++.rc**

Dans `POPUP "&Options"`, ajouter après les items existants. **Libellés en anglais** : c'est la langue réelle de tous les menus existants de `DebugView++.rc` (ex. "Auto Newline", "Always On Top", "Hide When Minimized") — la revue externe a signalé à raison que "Dark Mode - Toujours sombre" mélangeait les langues, mais la correction est d'aligner sur l'anglais, pas l'inverse :

```rc
        SEPARATOR
        MENUITEM "Theme - Auto (System)",  ID_OPTIONS_THEME_AUTO
        MENUITEM "Theme - Always Dark",    ID_OPTIONS_THEME_DARK
        MENUITEM "Theme - Always Light",   ID_OPTIONS_THEME_LIGHT
```

- [ ] **Step 6.3 : Commit**

```bash
git add application/DebugViewpp/resource.h
git add "application/DebugViewpp/DebugView++.rc"
git commit -m "feat: dark theme — IDs ressources et items menu Options"
```

---

## Task 7 : MainFrame — Intégration complète

**Files:**
- Modify: `application/DebugViewpp/MainFrame.h`
- Modify: `application/DebugViewpp/MainFrame.cpp`

- [ ] **Step 7.1 : Mettre à jour MainFrame.h**

Ajouter includes :

```cpp
#include "ThemeManager.h"
#include "ThemeMessages.h"
```

Dans `BEGIN_UPDATE_UI_MAP(CMainFrame)` — ajouter avant `END_UPDATE_UI_MAP()` :

```cpp
    UPDATE_ELEMENT(ID_OPTIONS_THEME_AUTO,  UPDUI_MENUPOPUP)
    UPDATE_ELEMENT(ID_OPTIONS_THEME_DARK,  UPDUI_MENUPOPUP)
    UPDATE_ELEMENT(ID_OPTIONS_THEME_LIGHT, UPDUI_MENUPOPUP)
```

Déclarer les handlers :

```cpp
// Thème
void OnOptionsThemeAuto (UINT uNotifyCode, int nID, CWindow wndCtl);
void OnOptionsThemeDark (UINT uNotifyCode, int nID, CWindow wndCtl);
void OnOptionsThemeLight(UINT uNotifyCode, int nID, CWindow wndCtl);
void OnSettingChange(UINT uFlags, LPCTSTR lpszSection);
void OnThemeChanged();
void OnSysColorChange();
void OnActivateApp(BOOL fActivate, DWORD dwThreadId);
LRESULT OnThemeRefresh(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);

// Persistance theme
ThemeOverride LoadThemeOverride() const;
void SaveThemeOverride(ThemeOverride value);
```

**Acces :** `LoadThemeOverride()` doit etre appelable depuis le fichier d'entree identifie
en Task 0 (Step 7.4), potentiellement une autre unite de compilation que
`MainFrame.cpp` — verifier qu'elle est declaree `public:` (comme `LoadSettings`),
pas `private:`, et que la structure reelle du point d'entree permet d'inserer du
code entre la construction de l'objet frame et l'appel a `Create`/`CreateEx`
(Task 0 doit confirmer les deux avant d'ecrire ce fichier).

- [ ] **Step 7.2 : Message map dans MainFrame.cpp**

```cpp
COMMAND_ID_HANDLER_EX(ID_OPTIONS_THEME_AUTO,  OnOptionsThemeAuto)
COMMAND_ID_HANDLER_EX(ID_OPTIONS_THEME_DARK,  OnOptionsThemeDark)
COMMAND_ID_HANDLER_EX(ID_OPTIONS_THEME_LIGHT, OnOptionsThemeLight)
MSG_WM_SETTINGCHANGE(OnSettingChange)
MSG_WM_THEMECHANGED(OnThemeChanged)
MSG_WM_SYSCOLORCHANGE(OnSysColorChange)
MSG_WM_ACTIVATEAPP(OnActivateApp)
MESSAGE_HANDLER(WM_APP_THEME_REFRESH, OnThemeRefresh)
```

- [ ] **Step 7.3 : LoadThemeOverride + SaveThemeOverride**

Vérifier en Task 0 le helper registre exact. Exemple (à adapter) :

```cpp
ThemeOverride CMainFrame::LoadThemeOverride() const
{
    // Utiliser le helper CRegKey existant dans LoadSettings
    // Chemin exact identifié en Task 0
    DWORD raw = 0;
    CRegKey reg;
    if (reg.Open(HKEY_CURRENT_USER, <chemin-registre-exact>, KEY_READ) == ERROR_SUCCESS)
        reg.QueryDWORDValue(L"DarkModeOverride", raw);
    return ParseThemeOverride(raw);
}

void CMainFrame::SaveThemeOverride(ThemeOverride value)
{
    CRegKey reg;
    if (reg.Create(HKEY_CURRENT_USER, <chemin-registre-exact>) == ERROR_SUCCESS)
        reg.SetDWORDValue(L"DarkModeOverride", static_cast<DWORD>(value));
}
```

- [ ] **Step 7.4 : Point d'entrée (avant CMainFrame::Create)**

Dans le fichier identifié en Task 0, **avant** l'appel à `CMainFrame::Create/CreateEx` :

```cpp
ThemeOverride loadedOverride = frame.LoadThemeOverride();
ThemeManager::Get().InitializeBeforeMainWindowCreate(loadedOverride);
// ... puis Create/CreateEx ...
```

- [ ] **Step 7.5 : OnCreate — Attach**

Dans `CMainFrame::OnCreate()`, après la création de tous les contrôles enfants :

```cpp
ThemeManager::Get().Attach(m_hWnd);
```

- [ ] **Step 7.6 : OnDestroy — Detach**

Dans `CMainFrame::OnDestroy()` :

```cpp
ThemeManager::Get().Detach(m_hWnd);
```

- [ ] **Step 7.7 : Handlers événements système**

```cpp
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
    // Transmettre aux contrôles communs (après vérification IsWindow)
    for (int i = 0; i < GetViewCount(); ++i)
        if (GetView(i).IsWindow()) GetView(i).SendMessage(WM_SYSCOLORCHANGE);
    if (m_filterBar.IsWindow()) m_filterBar.SendMessage(WM_SYSCOLORCHANGE);
    if (m_findDlg.IsWindow())   m_findDlg.SendMessage(WM_SYSCOLORCHANGE);
    // COMPLETER ici avec la liste exacte des controles natifs enfants de MainFrame
    // (statusbar, toolbar/rebar, tabs...) produite par l'audit Task 0 Step 0.6 avant
    // d'ecrire ce code : Windows ne transmet WM_SYSCOLORCHANGE qu'aux fenetres de haut
    // niveau, chaque controle commun enfant doit le recevoir explicitement.
    SetMsgHandled(FALSE);
}

void CMainFrame::OnActivateApp(BOOL fActivate, DWORD)
{
    if (fActivate)
        ThemeManager::Get().RequestRefresh(ThemeRefreshReason::ActivationProbe);
    SetMsgHandled(FALSE);
}
```

- [ ] **Step 7.8 : Commandes thème**

```cpp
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
```

- [ ] **Step 7.9 : OnThemeRefresh — handler principal**

```cpp
LRESULT CMainFrame::OnThemeRefresh(UINT, WPARAM, LPARAM, BOOL& bHandled)
{
    bHandled = TRUE;

    // ConsumeRefresh a deja : relu l'env, resolu ThemeKind, reconstruit la palette si
    // necessaire, mis a jour DWM et le mode processus. Renvoie false si rien de visible
    // n'a change (ex. ActivationProbe sur un simple alt-tab sans changement systeme) :
    // on evite alors un refresh complet + redraw synchrone inutiles a chaque focus.
    if (!ThemeManager::Get().ConsumeRefresh())
        return 0;

    // Toutes les vues — actives et inactives
    for (int i = 0; i < GetViewCount(); ++i)
        if (GetView(i).IsWindow()) GetView(i).RefreshThemeResources();

    // FilterBar
    if (m_filterBar.IsWindow())
        m_filterBar.RefreshThemeResources();

    // FindDlg
    if (m_findDlg.IsWindow())
        m_findDlg.RefreshThemeResources();

    // Non-client area et enfants (RDW_FRAME pour la barre de titre). Pas de
    // RDW_UPDATENOW : un repaint synchrone immediat de toute la hierarchie (avec une
    // LogView potentiellement tres grande) risque un gel visible ; RDW_INVALIDATE
    // laisse la boucle de messages repeindre normalement.
    RedrawWindow(nullptr, nullptr,
        RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN);

    return 0;
}
```

- [ ] **Step 7.10 : UpdateUI — état des items menu**

Dans `CMainFrame::UpdateUI()` :

```cpp
auto ov = ThemeManager::Get().GetOverride();
UISetCheck(ID_OPTIONS_THEME_AUTO,  ov == ThemeOverride::Auto);
UISetCheck(ID_OPTIONS_THEME_DARK,  ov == ThemeOverride::ForceDark);
UISetCheck(ID_OPTIONS_THEME_LIGHT, ov == ThemeOverride::ForceLight);
```

- [ ] **Step 7.11 : Build complet**

```
cmake --build vs2026 --config Release --parallel
```

- [ ] **Step 7.12 : Commit**

```bash
git add application/DebugViewpp/MainFrame.h
git add application/DebugViewpp/MainFrame.cpp
git commit -m "feat: dark theme MainFrame — intégration complète (init, handlers, UpdateUI)"
```

**Exit criterion :** Build vert. `rg -n "Colors::Refresh\|PostMessage.*THEME" application/DebugViewpp/MainFrame.cpp` retourne zéro — tout passe par ThemeManager.

---

## Task 8 : Build final + Tests + Validation manuelle

**Files:** aucun — tous les CMakeLists ont déjà été mis à jour dans les tâches qui créent chaque fichier (Task 1 : `ThemeState.cpp` ; Task 3 : `DarkModeCompatibility.cpp` + `dwmapi`/`uxtheme` ; Task 4 : `ThemeManager.cpp`). Task 8 ne fait que build + tester + valider l'ensemble — voir Révision 3 en tête de plan (P0 de la 2e revue : ajouter les sources seulement ici aurait rendu les builds "verts" des Tasks 3/4/7 des faux positifs, l'édition de liens échouant sur des symboles non résolus).

- [ ] **Step 8.1 : Build complet**

```
cmake --build vs2026 --config Release --parallel
```

Résultat attendu : 0 erreur.

- [ ] **Step 8.2 : Run tests**

```
bin\Release\DebugviewppTest.exe --run_test=DarkThemeTest
```

Résultat attendu : tous les 18 tests verts (6 ResolveThemeKind + 3 NativeProcessMode + 2 ParseThemeOverride + 2 ContrastRatio + 2 DarkPalette + 1 LightPalette + 1 HCPalette + 1 déterminisme).

- [ ] **Step 8.3 : Vérifications finales de confinement**

```
rg -n "133|135|DarkMode_Explorer" application --type cpp
rg -n "ThemeKind|ThemeOverride" application --type h
```

Confirmer : ordinals uniquement dans `DarkModeCompatibility.cpp`. `ThemeKind` unique dans `ThemePalette.h`. `ThemeOverride` unique dans `ThemeState.h`.

- [ ] **Step 8.4 : Test manuel**

Lancer `bin\Release\Debugviewpp.exe` et vérifier :
1. Menu Options > Theme visible avec 3 items, 1 coché selon le thème Windows courant
2. Cliquer "Always Dark" → LogView fond sombre, texte clair, champ FilterBar sombre
3. Cliquer "Auto" → retour au thème Windows
4. Redémarrer → override persisté
5. Changer le thème Windows à chaud → basculement sans redémarrage
6. Activer High Contrast Windows → couleurs système, pas de palette sombre
7. Sortir de High Contrast → retour au thème Auto/override précédent (pas bloqué sur les couleurs HC)
8. Onglets inactifs et un nouvel onglet créé pendant que le thème sombre est actif → thème correctement appliqué sans les rouvrir
9. Ouvrir Find (Ctrl+F) après un changement de thème déjà effectué (dialogue créé tardivement) → thème natif correct dès l'ouverture, pas seulement les couleurs texte
10. Changer le thème pendant qu'un filtre QuickFilter Highlight est actif → la couleur du surlignage suit le thème sans relancer le filtre (pas de clignotement de la liste, pas de perte de la sélection)
11. Couleurs personnalisées (Process Colors) → non affectées par un changement de thème
12. Valeur de registre `DarkModeOverride` invalide/corrompue (ex. 99) → démarrage en `Auto`, pas de crash
13. Alterner rapidement plusieurs fois entre Dark/Light/Auto (stress GDI) → pas de fuite de handles visible dans le Gestionnaire des tâches, pas de plantage
14. Sur une machine où les APIs privées ne sont pas résolues (build antérieur à 17763 si testable, ou vérification par inspection que `m_caps` reflète bien `None`) → palette et couleurs de l'app toujours correctes, seuls le thème natif des contrôles et la barre de titre restent au défaut système

---

## Vérification spec → plan

| Section spec | Task |
|---|---|
| §2 ThemeState / ResolveThemeState | Task 1 |
| §3 ThemeManager singleton | Task 4 |
| §4 DarkModeCompatibility | Task 3 |
| §5 Colors::Refresh(ThemeKind) | Task 2 |
| §5 Mapping ancien→nouveau | Task 2 |
| §6 Ordre init (avant Create) | Task 7 |
| §7 WM_APP_THEME_REFRESH | Task 3 |
| §8 WTL macros vérifiées | Task 7 |
| §9 Centralisation événements | Task 7 |
| §10 ConsumeRefresh | Task 7 |
| §11 RefreshThemeResources | Task 5 |
| §12 FilterBar/FindDlg OnCtlColorEdit | Task 5 |
| §13 IDs ressources + menu | Task 6 |
| §14 Compat Windows / build table | Task 3 |
| §15 Surface inventory | Tasks 5–7 |
| §16 Tests purs | Task 1 |
| §18 CMakeLists | Tasks 1, 3, 4 (ajout incrémental), 8 (build final) |
| §19 Limitations | Documenté dans spec |
