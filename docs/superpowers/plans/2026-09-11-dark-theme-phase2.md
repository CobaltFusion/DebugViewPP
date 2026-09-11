# Dark Theme Phase 2 (ReBar + Boutons) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Étendre le thème sombre de DebugView++ (Phase 1, v1.22.0.0) aux boutons/checkboxes de FilterBar/FindDlg, à leur fond propre, et au chrome du ReBar (fond + légendes de bande), pour que la zone Find/Filter soit visuellement cohérente en mode sombre.

**Architecture:** Réutilise entièrement l'infrastructure Phase 1 (`ThemeManager`, `DarkModeCompatibility`, `Colors`). Trois mécanismes distincts, chacun couvrant une surface différente : (1) extension du rôle `NativeControlRole::Button` déjà présent dans `ApplyToControl` pour les boutons/checkboxes natifs, (2) `WM_ERASEBKGND` réutilisant le brush déjà en cache (`m_darkBrush`) pour le fond propre des dialogues FilterBar/FindDlg, (3) `SetWindowTheme(hwnd, L"", L"")` + `RB_SETBKCOLOR`/`RB_SETTEXTCOLOR` pour le fond/légendes du ReBar (technique différente car `RB_SETBKCOLOR` est ignoré tant que le style visuel du ReBar est actif). Aucune nouvelle logique pure — uniquement du rendu Win32 ; l'exit criterion de chaque tâche est un build vert, pas un test Boost.Test.

**Tech Stack:** C++20, WTL/ATL, Win32 (`uxtheme.h`, `commctrl.h`), CMake/MSBuild.

**Spec:** `docs/superpowers/specs/2026-09-11-dark-theme-phase2-design.md` (Révision 3, statut GO)

## Global Constraints

- CMake target : `Debugviewpp` (déjà lié à `uxtheme`/`dwmapi` depuis la Phase 1 — vérifié dans `application/DebugViewpp/CMakeLists.txt:36,50-51` — aucun changement `CMakeLists.txt` prévu dans ce plan)
- Build : `cmake --build vs2026 --config Release --parallel` — **bare `cmake` sur le PATH de cet environnement résout vers Strawberry Perl (pas de générateur VS2026)** ; utiliser à la place :
  ```
  & "C:\Program Files\Microsoft Visual Studio\18\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build vs2026 --config Release --parallel
  ```
  ou le fallback MSBuild direct :
  ```
  & "C:\Program Files\Microsoft Visual Studio\18\Enterprise\MSBuild\Current\Bin\MSBuild.exe" "vs2026\application\DebugViewpp\Debugviewpp.vcxproj" /p:Configuration=Release /p:Platform=x64 /maxcpucount /nologo
  ```
- `DarkMode_Explorer` est la **seule** stratégie prévue pour les boutons dans le périmètre initial — si un défaut bloquant apparaît sur une version de Windows officiellement supportée, ne pas ajouter d'owner-draw implicitement ; ruling du contrôleur requis (spec §3, 3 options : owner-draw ciblé / retrait temporaire / report)
- `RB_SETBKCOLOR` ne recolore que le fond du ReBar et de ses bandes — **pas** les grippers/séparateurs/bordures/chevrons, qui restent au rendu classique système une fois le style visuel désactivé (spec §4)
- Aucune nouvelle allocation GDI : réutiliser `m_darkBrush` déjà mis en cache par `RecreateThemeBrush()` (Phase 1) pour le fond propre de FilterBar/FindDlg
- Un seul `RedrawWindow` global par cycle de rafraîchissement — `ApplyRebarTheme()` ne s'invalide jamais elle-même (spec §4/§6)
- Validation DPI (100/150/200%) et multi-versions Windows explicitement hors périmètre de cette phase (spec §7) — ne pas les ajouter
- Menu (`CCommandBarCtrl`), Toolbar principale (icônes), dialogs modaux (FilterDlg/SourcesDlg/RunDlg) restent hors périmètre — aucune implémentation anticipée de Phase 3

---

### Task 1 : Boutons — extension de `ApplyToControl` + câblage FilterBar/FindDlg

**Files:**
- Modify: `application/DebugViewpp/DarkModeCompatibility.cpp:113-145` (`ApplyToControl`)
- Modify: `application/DebugViewpp/FilterBar.cpp:72-80` (`RefreshThemeResources`)
- Modify: `application/DebugViewpp/FindDlg.cpp:60-68` (`RefreshThemeResources`)

**Interfaces:**
- Consomme : `NativeControlRole::Button` (déjà défini, `DarkModeCompatibility.h:13`), `ThemeManager::Get().Compat().ApplyToControl(HWND, NativeControlRole, ThemeKind)` (signature existante, inchangée), `ThemeManager::Get().Kind()` (existant)
- Produit : rien de nouveau côté interface — extension de comportement interne à `ApplyToControl`, consommée uniquement par ce même task (FilterBar/FindDlg)

- [ ] **Step 1 : Étendre `ApplyToControl` pour le rôle `Button`**

Dans `application/DebugViewpp/DarkModeCompatibility.cpp`, remplacer le corps de `ApplyToControl` (lignes 113-145) par :

```cpp
void DarkModeCompatibility::ApplyToControl(HWND hwnd, NativeControlRole role, ThemeKind kind)
{
    if (!hwnd || !IsWindow(hwnd)) return;

    bool dark = (kind == ThemeKind::Dark);

    // AllowDarkModeForWindow — rôles qui le supportent
    if (m_fnAllowDarkModeForWindow &&
        (role == NativeControlRole::ListView || role == NativeControlRole::Header ||
         role == NativeControlRole::Edit || role == NativeControlRole::Button))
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
        case NativeControlRole::Button:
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
```

Seuls deux changements par rapport à l'existant : `NativeControlRole::Button` ajouté à la condition `AllowDarkModeForWindow` (ligne du `if`), et au `case` du `switch`. Rien d'autre ne change dans cette fonction.

- [ ] **Step 2 : Build pour valider la compilation**

```
& "C:\Program Files\Microsoft Visual Studio\18\Enterprise\MSBuild\Current\Bin\MSBuild.exe" "vs2026\application\DebugViewpp\Debugviewpp.vcxproj" /p:Configuration=Release /p:Platform=x64 /maxcpucount /nologo
```

Attendu : 0 erreur. `DarkModeCompatibility.cpp` seul ne change aucun comportement visible tant qu'aucun appelant ne passe `NativeControlRole::Button` — ce build valide uniquement la syntaxe.

- [ ] **Step 3 : Câbler les boutons de FilterBar**

Dans `application/DebugViewpp/FilterBar.cpp`, remplacer le corps de `RefreshThemeResources()` (lignes 72-80) par :

```cpp
void CFilterBar::RefreshThemeResources()
{
    RecreateThemeBrush();
    ThemeKind kind = ThemeManager::Get().Kind();
    HWND hEdit = GetDlgItem(IDC_QUICKFILTER_TEXT);
    if (hEdit)
        ThemeManager::Get().Compat().ApplyToControl(hEdit, NativeControlRole::Edit, kind);

    for (int id : { IDC_QUICKFILTER_CLEAR, IDC_QUICKFILTER_EXCL, IDC_QUICKFILTER_HIGHLIGHT,
                    IDC_QUICKFILTER_TOKEN, IDC_QUICKFILTER_TRACK, IDC_QUICKFILTER_STOP })
    {
        HWND hBtn = GetDlgItem(id);
        if (::IsWindow(hBtn))
            ThemeManager::Get().Compat().ApplyToControl(hBtn, NativeControlRole::Button, kind);
    }

    Invalidate();
}
```

- [ ] **Step 4 : Câbler les boutons de FindDlg**

Dans `application/DebugViewpp/FindDlg.cpp`, remplacer le corps de `RefreshThemeResources()` (lignes 60-68) par :

```cpp
void CFindDlg::RefreshThemeResources()
{
    RecreateThemeBrush();
    ThemeKind kind = ThemeManager::Get().Kind();
    HWND hEdit = GetDlgItem(IDC_TEXT);
    if (hEdit)
        ThemeManager::Get().Compat().ApplyToControl(hEdit, NativeControlRole::Edit, kind);

    for (int id : { IDC_FIND_CLEAR, IDC_NEXT, IDC_PREVIOUS })
    {
        HWND hBtn = GetDlgItem(id);
        if (::IsWindow(hBtn))
            ThemeManager::Get().Compat().ApplyToControl(hBtn, NativeControlRole::Button, kind);
    }

    Invalidate();
}
```

- [ ] **Step 5 : Build pour valider la compilation**

```
& "C:\Program Files\Microsoft Visual Studio\18\Enterprise\MSBuild\Current\Bin\MSBuild.exe" "vs2026\application\DebugViewpp\Debugviewpp.vcxproj" /p:Configuration=Release /p:Platform=x64 /maxcpucount /nologo
```

Attendu : 0 erreur.

- [ ] **Step 6 : Vérification manuelle rapide (pas la validation complète — voir Task 4)**

Lancer `bin\Release\Debugviewpp.exe`, forcer Options > Theme > Always Dark, confirmer visuellement que les boutons/checkboxes de FilterBar (Excl/Highlight/Token/Track/Stop/X) et FindDlg (X/Next/Previous) ne sont plus blancs (peu importe la nuance exacte — le critère précis est dans Task 4). Si un bouton reste blanc/illisible : ne pas improviser une correction ad hoc — voir la politique de fallback (Global Constraints) avant de committer.

- [ ] **Step 7 : Commit**

```bash
git add application/DebugViewpp/DarkModeCompatibility.cpp
git add application/DebugViewpp/FilterBar.cpp
git add application/DebugViewpp/FindDlg.cpp
git commit -m "feat: dark theme Phase 2 — boutons FilterBar/FindDlg via ApplyToControl"
```

**Exit criterion :** Build vert. Boutons/checkboxes visuellement non blancs en mode Dark (vérification rapide ; validation pixel complète en Task 4).

---

### Task 2 : Fond propre de FilterBar/FindDlg — `WM_ERASEBKGND`

**Files:**
- Modify: `application/DebugViewpp/FilterBar.h:30-43,55-85` (message map + déclarations)
- Modify: `application/DebugViewpp/FilterBar.cpp` (nouvelle implémentation `OnEraseBkgnd`)
- Modify: `application/DebugViewpp/FindDlg.h:29-40,54-73` (message map + déclarations)
- Modify: `application/DebugViewpp/FindDlg.cpp` (nouvelle implémentation `OnEraseBkgnd`)

**Interfaces:**
- Consomme : `m_darkBrush` (membre privé existant, déjà géré par `RecreateThemeBrush()`/`OnDestroy()` en Phase 1 — ne pas dupliquer sa création/destruction), `ThemeManager::Get().IsDark()` (existant), `Colors::WindowBackground()`/`Colors::Text()` indirectement via le brush déjà créé
- Produit : rien de nouveau consommé par d'autres tâches — `OnEraseBkgnd` est un handler de message interne à chaque classe

- [ ] **Step 1 : Ajouter le handler dans le message map de FilterBar**

Dans `application/DebugViewpp/FilterBar.h`, dans `BEGIN_MSG_MAP(CFilterBar)` (ligne 30), ajouter une ligne avant `CHAIN_MSG_MAP` (ligne 42) :

```cpp
    BEGIN_MSG_MAP(CFilterBar)
        MSG_WM_INITDIALOG(OnInitDialog)
        MSG_WM_DESTROY(OnDestroy)
        MSG_WM_TIMER(OnTimer)
        MSG_WM_ERASEBKGND(OnEraseBkgnd)
        MESSAGE_HANDLER_EX(WM_CTLCOLOREDIT, OnCtlColorEdit)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_TEXT, EN_CHANGE, OnTextChanged)
        COMMAND_ID_HANDLER_EX(IDC_QUICKFILTER_CLEAR, OnClear)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_EXCL,      BN_CLICKED, OnCheckboxChanged)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_HIGHLIGHT,  BN_CLICKED, OnCheckboxChanged)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_TOKEN,      BN_CLICKED, OnCheckboxChanged)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_TRACK,      BN_CLICKED, OnTrackStop)
        COMMAND_HANDLER_EX(IDC_QUICKFILTER_STOP,       BN_CLICKED, OnTrackStop)
        CHAIN_MSG_MAP(CDialogResize<CFilterBar>)
    END_MSG_MAP()
```

Puis ajouter la déclaration publique juste après `void RefreshThemeResources();` (ligne 62) :

```cpp
    void RefreshThemeResources();
    BOOL OnEraseBkgnd(CDCHandle dc);
```

- [ ] **Step 2 : Implémenter `OnEraseBkgnd` dans FilterBar.cpp**

Ajouter cette fonction dans `application/DebugViewpp/FilterBar.cpp`, juste après `RefreshThemeResources()` (après la ligne qui contient `Invalidate();` et sa `}` fermante de Task 1) :

```cpp
BOOL CFilterBar::OnEraseBkgnd(CDCHandle dc)
{
    if (!ThemeManager::Get().IsDark() || !m_darkBrush)
    {
        SetMsgHandled(FALSE);
        return FALSE; // laisse le traitement système par défaut peindre le fond clair
    }
    CRect rc;
    GetClientRect(&rc);
    dc.FillRect(&rc, m_darkBrush);
    return TRUE;
}
```

Pas de nouvelle allocation GDI : `m_darkBrush` est déjà créé/recréé par `RecreateThemeBrush()` (appelée en tête de `RefreshThemeResources()`, Phase 1) et détruit dans `OnDestroy()` (Phase 1, inchangé). `WS_CLIPCHILDREN` est déjà actif au runtime sur ce dialogue (vérifié empiriquement, spec §5) — remplir tout `GetClientRect()` ne peint pas par-dessus les contrôles enfants.

- [ ] **Step 3 : Répéter pour FindDlg — message map**

Dans `application/DebugViewpp/FindDlg.h`, dans `BEGIN_MSG_MAP(CFindDlg)` (ligne 29), ajouter avant `CHAIN_MSG_MAP` (ligne 39) :

```cpp
    BEGIN_MSG_MAP(CFindDlg)
        MSG_WM_INITDIALOG(OnInitDialog)
        MSG_WM_DESTROY(OnDestroy)
        MSG_WM_TIMER(OnTimer)
        MSG_WM_ERASEBKGND(OnEraseBkgnd)
        MESSAGE_HANDLER_EX(WM_CTLCOLOREDIT, OnCtlColorEdit)
        COMMAND_ID_HANDLER_EX(IDOK, OnNext)
        COMMAND_ID_HANDLER_EX(IDC_NEXT, OnNext)
        COMMAND_ID_HANDLER_EX(IDC_PREVIOUS, OnPrevious)
        COMMAND_HANDLER_EX(IDC_TEXT, EN_CHANGE, OnTextChanged)
        COMMAND_ID_HANDLER_EX(IDC_FIND_CLEAR, OnClear)
        CHAIN_MSG_MAP(CDialogResize<CFindDlg>)
    END_MSG_MAP()
```

Puis ajouter la déclaration publique juste après `void RefreshThemeResources();` (ligne 62) :

```cpp
    void RefreshThemeResources();
    BOOL OnEraseBkgnd(CDCHandle dc);
```

- [ ] **Step 4 : Implémenter `OnEraseBkgnd` dans FindDlg.cpp**

Ajouter dans `application/DebugViewpp/FindDlg.cpp`, juste après `RefreshThemeResources()` :

```cpp
BOOL CFindDlg::OnEraseBkgnd(CDCHandle dc)
{
    if (!ThemeManager::Get().IsDark() || !m_darkBrush)
    {
        SetMsgHandled(FALSE);
        return FALSE; // laisse le traitement système par défaut peindre le fond clair
    }
    CRect rc;
    GetClientRect(&rc);
    dc.FillRect(&rc, m_darkBrush);
    return TRUE;
}
```

- [ ] **Step 5 : Build**

```
& "C:\Program Files\Microsoft Visual Studio\18\Enterprise\MSBuild\Current\Bin\MSBuild.exe" "vs2026\application\DebugViewpp\Debugviewpp.vcxproj" /p:Configuration=Release /p:Platform=x64 /maxcpucount /nologo
```

Attendu : 0 erreur.

- [ ] **Step 6 : Vérification manuelle rapide**

Forcer Dark, confirmer visuellement que le fond entre les boutons/checkboxes de FilterBar et FindDlg n'est plus blanc (îlots clairs disparus). Confirmer aussi qu'en mode Light le fond redevient normal (le `SetMsgHandled(FALSE)` + `return FALSE` laisse le rendu système par défaut).

- [ ] **Step 7 : Commit**

```bash
git add application/DebugViewpp/FilterBar.h
git add application/DebugViewpp/FilterBar.cpp
git add application/DebugViewpp/FindDlg.h
git add application/DebugViewpp/FindDlg.cpp
git commit -m "feat: dark theme Phase 2 — fond propre FilterBar/FindDlg via WM_ERASEBKGND"
```

**Exit criterion :** Build vert. Fond entre les contrôles de FilterBar/FindDlg sombre en mode Dark, redevient clair en mode Light, sans zone claire résiduelle.

---

### Task 3 : ReBar — `ApplyRebarTheme()` + intégration au flux de rafraîchissement

**Files:**
- Modify: `application/DebugViewpp/MainFrame.h:206` (nouvelle déclaration après `OnThemeRefresh`)
- Modify: `application/DebugViewpp/MainFrame.cpp:1-13` (nouvel include), `1615-1646` (`OnThemeRefresh`, nouvelle fonction `ApplyRebarTheme`)

**Interfaces:**
- Consomme : `ThemeManager::Get().IsDark()` (existant), `Colors::WindowBackground()`/`Colors::Text()` (existants), `m_hWndToolBar` (membre WTL existant — HWND du ReBar, vérifié via `atlframe.h`)
- Produit : `void CMainFrame::ApplyRebarTheme()` — consommée uniquement dans ce même fichier (`OnThemeRefresh`), aucune autre tâche n'en dépend

- [ ] **Step 1 : Ajouter l'include `<uxtheme.h>`**

`SetWindowTheme` n'est déclarée que dans `<uxtheme.h>`, qui n'est actuellement inclus ni directement ni transitivement dans `MainFrame.cpp` (`DarkModeCompatibility.h` ne l'inclut pas, seul `DarkModeCompatibility.cpp` le fait). `uxtheme.lib` est déjà lié au target `Debugviewpp` (`CMakeLists.txt:36,50-51`, Phase 1) — seul l'include manque.

Dans `application/DebugViewpp/MainFrame.cpp`, ajouter après la ligne 12 (`#include <cstdio>`) :

```cpp
#include <cstdio>
#include <uxtheme.h>
```

- [ ] **Step 2 : Déclarer `ApplyRebarTheme()` dans MainFrame.h**

Dans `application/DebugViewpp/MainFrame.h`, juste après la ligne 206 (`LRESULT OnThemeRefresh(...)`), ajouter :

```cpp
    LRESULT OnThemeRefresh(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
    void ApplyRebarTheme();
```

- [ ] **Step 3 : Implémenter `ApplyRebarTheme()` dans MainFrame.cpp**

Ajouter cette fonction juste avant `CMainFrame::OnThemeRefresh` (avant la ligne 1615) :

```cpp
void CMainFrame::ApplyRebarTheme()
{
    if (!::IsWindow(m_hWndToolBar))
        return;

    const bool dark = ThemeManager::Get().IsDark();

    if (dark)
    {
        // RB_SETBKCOLOR est ignoré lorsque le ReBar utilise les styles visuels
        // (doc Microsoft RB_SETBKCOLOR). Le style est désactivé pour obtenir un
        // fond sombre déterministe et un rendu classique cohérent des couleurs
        // du ReBar — RB_SETTEXTCOLOR suit la même désactivation par cohérence,
        // sans supposer qu'elle lui soit indispensable (non documenté).
        ::SetWindowTheme(m_hWndToolBar, L"", L"");
        ::SendMessage(m_hWndToolBar, RB_SETBKCOLOR, 0,
                      static_cast<LPARAM>(Colors::WindowBackground()));
        ::SendMessage(m_hWndToolBar, RB_SETTEXTCOLOR, 0,
                      static_cast<LPARAM>(Colors::Text()));
    }
    else
    {
        // Restaurer les couleurs pendant que le style visuel est encore
        // désactivé, afin que le fallback non thémé reste clair et cohérent
        // avant de rétablir le style visuel par défaut de la classe.
        ::SendMessage(m_hWndToolBar, RB_SETBKCOLOR, 0,
                      static_cast<LPARAM>(::GetSysColor(COLOR_BTNFACE)));
        ::SendMessage(m_hWndToolBar, RB_SETTEXTCOLOR, 0,
                      static_cast<LPARAM>(::GetSysColor(COLOR_BTNTEXT)));
        ::SetWindowTheme(m_hWndToolBar, nullptr, nullptr);
    }
    // Pas de RedrawWindow ici — l'invalidation est unique et centralisée
    // en fin de CMainFrame::OnThemeRefresh().
}
```

- [ ] **Step 4 : Appeler `ApplyRebarTheme()` dans `OnThemeRefresh` et ajouter `RDW_ERASE`**

Remplacer le corps de `CMainFrame::OnThemeRefresh` (lignes 1615-1646) par :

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

    // ReBar (fond + légendes de bande) — n'invalide pas elle-même, voir plus bas
    ApplyRebarTheme();

    // Non-client area et enfants (RDW_FRAME pour la barre de titre). Pas de
    // RDW_UPDATENOW : un repaint synchrone immediat de toute la hierarchie (avec une
    // LogView potentiellement tres grande) risque un gel visible ; RDW_INVALIDATE
    // laisse la boucle de messages repeindre normalement. RDW_ERASE ajouté (Phase 2) :
    // necessaire maintenant que des fonds de fenetres changent (ReBar, FilterBar,
    // FindDlg), pas seulement du texte/des brushes deja geres par WM_CTLCOLOREDIT.
    RedrawWindow(nullptr, nullptr,
        RDW_FRAME | RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);

    return 0;
}
```

Seuls deux changements par rapport à l'existant : l'appel `ApplyRebarTheme();` inséré après les trois `RefreshThemeResources()`, et `RDW_ERASE` ajouté aux flags du `RedrawWindow` final.

- [ ] **Step 5 : Build**

```
& "C:\Program Files\Microsoft Visual Studio\18\Enterprise\MSBuild\Current\Bin\MSBuild.exe" "vs2026\application\DebugViewpp\Debugviewpp.vcxproj" /p:Configuration=Release /p:Platform=x64 /maxcpucount /nologo
```

Attendu : 0 erreur.

- [ ] **Step 6 : Vérification manuelle rapide**

Lancer l'app, forcer Dark : le fond du ReBar (zone hors bande, gripper/chevron) doit devenir sombre ; les légendes "Find: "/"Filter: " doivent rester lisibles (texte clair sur fond sombre). Basculer vers Light : le ReBar doit redevenir visuellement identique à son état initial (pas de teinte sombre résiduelle).

- [ ] **Step 7 : Commit**

```bash
git add application/DebugViewpp/MainFrame.h
git add application/DebugViewpp/MainFrame.cpp
git commit -m "feat: dark theme Phase 2 — ApplyRebarTheme (fond + légendes ReBar)"
```

**Exit criterion :** Build vert. Fond du ReBar et légendes de bande sombres en mode Dark, réversibles en Light, sans double repaint (un seul `RedrawWindow` par cycle).

---

### Task 4 : Validation manuelle complète + version bump

**Files:** aucun changement de code — build final + validation selon la spec §7, puis bump de version selon la règle mémorisée du projet.

**Interfaces:** aucune — tâche de clôture, pas de nouveau code produit ni consommé.

- [ ] **Step 1 : Build complet**

```
& "C:\Program Files\Microsoft Visual Studio\18\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build vs2026 --config Release --parallel
```

Attendu : 0 erreur.

- [ ] **Step 2 : Suite de tests automatisés (non-régression)**

```
bin\Release\DebugviewppTest.exe
bin\Release\CobaltFusionTest.exe
```

Attendu : tous verts (aucune nouvelle logique pure introduite par ce plan — cette suite valide l'absence de régression sur la Phase 1 et le reste du projet, pas de nouveaux cas attendus).

- [ ] **Step 3 : Validation manuelle — fonds et légendes**

Lancer `bin\Release\Debugviewpp.exe`, forcer Dark (Options > Theme > Always Dark) :
1. Échantillonner (ou inspecter visuellement à défaut d'outil de pixel-sampling) une zone de fond du ReBar vide et uniforme (hors légende/bordure/gripper/chevron) → sombre, proche de la couleur de fond de LogView.
2. Confirmer visuellement que grippers/séparateurs/chevrons ne créent ni grande zone claire, ni contraste agressif, ni élément illisible (rendu classique accepté, pas d'exigence de couleur exacte — spec §4).
3. Confirmer que les légendes "Find: "/"Filter: " restent lisibles.
4. Échantillonner/inspecter une zone de fond libre entre deux boutons/checkboxes de FilterBar et de FindDlg → sombre, plus de zone claire résiduelle.

- [ ] **Step 4 : Validation manuelle — états interactifs des boutons/checkboxes**

En mode Dark, pour chaque `PUSHBUTTON`/`DEFPUSHBUTTON` (`IDC_QUICKFILTER_CLEAR`, `IDC_FIND_CLEAR`, `IDC_NEXT`, `IDC_PREVIOUS`) :
- état normal lisible, survol lisible, pressé lisible
- Tab jusqu'au bouton → rectangle de focus clavier visible
- activation souris fonctionnelle ; activation clavier (`Entrée` pour `IDC_NEXT`, `Espace`/`Entrée` pour les autres) fonctionnelle
- pour `IDC_NEXT` spécifiquement : la bordure de bouton par défaut (`DEFPUSHBUTTON`) reste visible et cohérente

Pour chaque `AUTOCHECKBOX` (`IDC_QUICKFILTER_EXCL/HIGHLIGHT/TOKEN/TRACK/STOP`) :
- état coché **et** état décoché testés séparément, chacun non ambigu
- survol lisible, pressé lisible, focus clavier visible, activation par `Espace` fonctionnelle

État désactivé : si un de ces contrôles peut être désactivé dans le flux normal de l'appli, vérifier sa lisibilité en Dark ; sinon noter explicitement "non applicable" dans le rapport de validation.

- [ ] **Step 5 : Validation manuelle — Contraste élevé**

Activer le Contraste élevé Windows pendant que l'app tourne. Attendu (sans code additionnel, `ThemeManager::IsDark()` retourne déjà `false` sous Contraste élevé) : ReBar et boutons restent au rendu système, aucune couleur sombre forcée par-dessus les couleurs d'accessibilité choisies par l'utilisateur.

- [ ] **Step 6 : Validation manuelle — réversibilité et ressources**

1. Dark → Light → Dark → Light : à chaque étape, le rendu Light doit être visuellement identique au rendu Light initial.
2. `GetGuiResources` : démarrer l'appli, ~10 bascules Dark/Light pour stabiliser les ressources différées, relever une première mesure, puis 50 à 100 bascules supplémentaires, relever une seconde mesure → pas de croissance continue.
3. Redimensionner la fenêtre en Dark (le ReBar recalcule ses bandes) → pas de flash blanc résiduel après stabilisation.

- [ ] **Step 7 : Si un défaut bloquant est constaté**

Ne pas corriger ad hoc. Appliquer la politique de fallback boutons (Global Constraints / spec §3) si le défaut concerne un bouton/checkbox : ruling explicite entre owner-draw ciblé / retrait temporaire / report, documenté avant toute correction. Pour un défaut ReBar (grippers/chevrons illisibles), réévaluer la stratégie ReBar (spec §4) avant de corriger.

- [ ] **Step 8 : Bump de version + CHANGELOG**

Selon la règle mémorisée du projet (bump après chaque fonctionnalité) : bumper `application/DebugViewpp/version.h` et `version.wxi` (MINOR, ensemble de fonctionnalités significatif — ex. 1.22.x.x → 1.23.0.0), ajouter une entrée `CHANGELOG.md` décrivant la Phase 2 (boutons/checkboxes et ReBar désormais thémés), puis synchroniser vers `application/DebugViewpp/res/CHANGELOG.md`.

- [ ] **Step 9 : Commit final**

```bash
git add application/DebugViewpp/version.h
git add application/DebugViewpp/version.wxi
git add CHANGELOG.md
git add application/DebugViewpp/res/CHANGELOG.md
git commit -m "chore: bump version for dark theme Phase 2 (ReBar + boutons)"
```

**Exit criterion :** Build vert, suites de tests vertes, checklist de validation manuelle complète (§7 de la spec) sans défaut bloquant non résolu, version bumpée, CHANGELOG synchronisé.
