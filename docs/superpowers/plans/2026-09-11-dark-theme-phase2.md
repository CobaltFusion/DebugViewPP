# Dark Theme Phase 2 (ReBar + Boutons) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Étendre le thème sombre de DebugView++ (Phase 1, v1.22.0.0) aux boutons/checkboxes de FilterBar/FindDlg, à leur fond propre, et au chrome du ReBar (fond + légendes de bande), pour que la zone Find/Filter soit visuellement cohérente en mode sombre.

**Architecture:** Réutilise entièrement l'infrastructure Phase 1 (`ThemeManager`, `DarkModeCompatibility`, `Colors`). Trois mécanismes distincts, chacun couvrant une surface différente : (1) extension du rôle `NativeControlRole::Button` déjà présent dans `ApplyToControl` pour les boutons/checkboxes natifs, (2) `WM_ERASEBKGND` réutilisant le brush déjà en cache (`m_darkBrush`) pour le fond propre des dialogues FilterBar/FindDlg, (3) `SetWindowTheme(hwnd, L"", L"")` + `RB_SETBKCOLOR`/`RB_SETTEXTCOLOR` pour le fond/légendes du ReBar. Aucune nouvelle logique pure — uniquement du rendu Win32 ; l'exit criterion de chaque tâche est un build vert, pas un test Boost.Test.

**Tech Stack:** C++20, WTL/ATL, Win32 (`uxtheme.h`, `commctrl.h`), CMake/MSBuild.

**Spec:** `docs/superpowers/specs/2026-09-11-dark-theme-phase2-design.md` (Révision 3, statut GO)

**Révision de ce plan :** 2 — ajout d'une Task 0 de pré-vérification, édition chirurgicale au lieu de remplacements de blocs entiers, correction d'un commentaire imprécis, garde contre la duplication d'include/déclaration, vérification du démarrage à froid ajoutée à Task 3, correction d'une formulation contradictoire sur les grippers/chevrons, réordonnancement de Task 4 (bump de version AVANT le build/tests/validation finaux, pas après), remplacement de la référence à une règle mémorisée par une vérification reproductible dans le dépôt, contrôles git explicites avant/après chaque commit, aucun push.

## Global Constraints

- CMake target : `Debugviewpp` (déjà lié à `uxtheme`/`dwmapi` depuis la Phase 1 — vérifié dans `application/DebugViewpp/CMakeLists.txt:36,50-51` — aucun changement `CMakeLists.txt` prévu dans ce plan)
- Build : bare `cmake` sur le PATH de cet environnement résout vers Strawberry Perl (pas de générateur VS2026). Utiliser :
  ```
  & "C:\Program Files\Microsoft Visual Studio\18\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build vs2026 --config Release --parallel
  ```
  ou le fallback MSBuild direct (build ciblé, plus rapide entre les tâches) :
  ```
  & "C:\Program Files\Microsoft Visual Studio\18\Enterprise\MSBuild\Current\Bin\MSBuild.exe" "vs2026\application\DebugViewpp\Debugviewpp.vcxproj" /p:Configuration=Release /p:Platform=x64 /maxcpucount /nologo
  ```
- `DarkMode_Explorer` est la **seule** stratégie prévue pour les boutons dans le périmètre initial. Si un défaut bloquant apparaît sur une version de Windows officiellement supportée : ne pas ajouter d'owner-draw implicitement. **Arrêter la tâche et demander une décision explicite** (à l'utilisateur ou au mainteneur responsable, pas une improvisation de l'implémenteur) entre (1) owner-draw ciblé, (2) retrait temporaire du contrôle du périmètre sombre, (3) report à une phase ultérieure.
- `RB_SETBKCOLOR` ne recolore que le fond du ReBar et de ses bandes — **jamais** les grippers/séparateurs/bordures/chevrons, qui restent au rendu classique système une fois le style visuel désactivé. Ne jamais exiger la couleur exacte `(30,30,30)` sur ces éléments décoratifs ; seulement l'absence de grande zone claire ou de contraste illisible.
- Aucune nouvelle allocation GDI : réutiliser `m_darkBrush` déjà mis en cache par `RecreateThemeBrush()` (Phase 1) pour le fond propre de FilterBar/FindDlg
- Un seul `RedrawWindow` global explicite par cycle de rafraîchissement (`CMainFrame::OnThemeRefresh`) — `ApplyRebarTheme()` ne s'invalide jamais elle-même. Les appels `Invalidate()` déjà présents dans `RefreshThemeResources()` de FilterBar/FindDlg (Phase 1, inchangés) ne sont **pas** des `RedrawWindow` supplémentaires — Windows regroupe les invalidations, ils permettent aussi l'usage autonome de ces méthodes hors du cycle global. Ne pas les supprimer sans avoir analysé tous leurs appelants.
- Validation DPI (100/150/200%) et multi-versions Windows explicitement hors périmètre de cette phase (spec §7, décision utilisateur confirmée deux fois). **Cette phase n'est validée que sur la version de Windows et le DPI utilisés pendant l'implémentation** — le comportement sur d'autres versions/DPI reste non vérifié ; aucun résultat de cette validation locale ne doit être présenté comme une garantie multi-version ou multi-DPI.
- Menu (`CCommandBarCtrl`), Toolbar principale (icônes), dialogs modaux (FilterDlg/SourcesDlg/RunDlg) restent hors périmètre — aucune implémentation anticipée de Phase 3
- Avant chaque commit : `git status --short` (n'ajouter que les fichiers prévus par la tâche, jamais `git add -A`/`git add .`) et inspecter le diff ciblé. Après chaque commit : `git status --short` pour confirmer un arbre de travail propre sur le périmètre de la tâche. **Aucun `git push` dans ce plan.**

---

### Task 0 : Vérification du dépôt et des préconditions

**Files:** aucun changement — audit uniquement, pas de commit à la fin de cette tâche.

**Interfaces:** aucune — cette tâche ne produit ni ne consomme d'interface, elle confirme que les hypothèses des tâches suivantes tiennent dans le code réel actuel.

- [ ] **Step 1 : État du dépôt**

```powershell
git branch --show-current
git status --short
```

Attendu : branche `develop` (sauf instruction contraire explicite). Si `git status --short` montre des modifications sans rapport avec la Phase 2, ne pas les écraser, annuler ou incorporer — les signaler et les laisser intactes.

- [ ] **Step 2 : Relire les implémentations réelles actuelles**

Lire intégralement, dans leur état actuel (les numéros de ligne cités dans les tâches suivantes peuvent avoir dérivé depuis la rédaction de ce plan — s'appuyer sur les noms de fonctions et le contenu réel, pas uniquement sur les numéros) :

```text
application/DebugViewpp/DarkModeCompatibility.cpp   → DarkModeCompatibility::ApplyToControl
application/DebugViewpp/DarkModeCompatibility.h     → enum NativeControlRole
application/DebugViewpp/FilterBar.cpp               → CFilterBar::RefreshThemeResources, RecreateThemeBrush
application/DebugViewpp/FindDlg.cpp                 → CFindDlg::RefreshThemeResources, RecreateThemeBrush
application/DebugViewpp/MainFrame.cpp               → CMainFrame::OnThemeRefresh, OnCreate (création du ReBar)
```

- [ ] **Step 3 : Confirmer les préconditions suivantes**

- `NativeControlRole::Button` existe toujours dans l'enum (`DarkModeCompatibility.h`).
- `m_darkBrush` (FilterBar et FindDlg) est toujours créé dans `RecreateThemeBrush()`, détruit dans `OnDestroy()` — pas de double-free ni de fuite déjà introduite ailleurs.
- `m_hWndToolBar` est bien utilisé comme HWND du ReBar dans `OnCreate` (`CReBarCtrl rebar(m_hWndToolBar)` / `CreateSimpleReBar`).
- Les 4 bandes du ReBar (`AddSimpleReBarBand` × 4 dans `OnCreate` : cmdBar, toolbar, `m_findDlg`, `m_filterBar`) n'utilisent toujours pas `RBBIM_COLORS` — confirmé en Révision 3 via `atlframe.h`, reconfirmer que rien n'a changé côté appelant.
- `FilterBar` et `FindDlg` possèdent chacun `WS_CLIPCHILDREN` au runtime — reconfirmer avec un test ciblé si un doute existe (voir Task 2 Step 0 pour la méthode), ne pas déduire le style de l'un à partir de l'autre.
- Localiser où `ThemeManager::Get().Attach(m_hWnd)` est appelé dans `OnCreate` par rapport à la création du ReBar et des bandes (nécessaire pour Task 3 Step 6, vérification du démarrage à froid).
- `ThemeManager::IsDark()` retourne `false` sous Contraste élevé : relire `ThemeManager::Kind()`/`ResolveThemeKind` (Phase 1, `ThemeState.cpp`) pour confirmer que `ThemeKind::HighContrast` est bien distinct de `ThemeKind::Dark` et gagne toujours sur la préférence — ne pas se contenter de l'affirmer, relire le code.

- [ ] **Step 4 : Ne pas corriger dans cette tâche**

Si l'une de ces préconditions ne tient pas (ex. `m_darkBrush` mal géré, ligne de code très différente de ce qui est cité), ne rien corriger ici — documenter l'écart et l'apporter à la tâche concernée, qui doit alors s'appuyer sur des modifications minimales localisées autour des symboles réels plutôt que sur les numéros de ligne du plan.

**Exit criterion :** préconditions confirmées (ou écarts documentés), aucun changement de code, arbre de travail intact.

---

### Task 1 : Boutons — extension de `ApplyToControl` + câblage FilterBar/FindDlg

**Files:**
- Modify: `application/DebugViewpp/DarkModeCompatibility.cpp` (fonction `ApplyToControl`)
- Modify: `application/DebugViewpp/FilterBar.cpp` (fonction `RefreshThemeResources`)
- Modify: `application/DebugViewpp/FindDlg.cpp` (fonction `RefreshThemeResources`)

**Interfaces:**
- Consomme : `NativeControlRole::Button` (déjà défini), `ThemeManager::Get().Compat().ApplyToControl(HWND, NativeControlRole, ThemeKind)` (signature existante, inchangée), `ThemeManager::Get().Kind()` (existant)
- Produit : rien de nouveau côté interface — extension de comportement interne, consommée uniquement par ce même task

- [ ] **Step 1 : Modification chirurgicale de `ApplyToControl` (2 insertions, rien d'autre)**

Dans `DarkModeCompatibility.cpp`, localiser la fonction `ApplyToControl` par son nom (pas par numéro de ligne). Deux insertions exactes, aucune autre modification :

**Insertion 1** — dans la condition qui contrôle `AllowDarkModeForWindow`, ajouter `NativeControlRole::Button` à la liste des rôles déjà listés (`ListView`, `Header`, `Edit`) :

```cpp
    if (m_fnAllowDarkModeForWindow &&
        (role == NativeControlRole::ListView || role == NativeControlRole::Header ||
         role == NativeControlRole::Edit || role == NativeControlRole::Button))
```

**Insertion 2** — dans le `switch (role)` qui assigne `themeName = L"DarkMode_Explorer"`, ajouter un `case NativeControlRole::Button:` juste avant le `break;` existant du groupe `ListView`/`Header`/`Edit` :

```cpp
        case NativeControlRole::ListView:
        case NativeControlRole::Header:
        case NativeControlRole::Edit:
        case NativeControlRole::Button:
            themeName = L"DarkMode_Explorer";
            break;
```

Ne rien changer d'autre dans cette fonction — en particulier, conserver sans modification le `default: return;` et l'appel final `SetWindowTheme(hwnd, themeName, nullptr);`.

**Correction du commentaire adjacent** (imprécis depuis la Phase 1, sans rapport fonctionnel avec l'ajout du rôle `Button` mais à corriger tant qu'on est dans cette fonction) — le commentaire actuel `// nullptr en clair ou rôle non supporté = restauration du thème par défaut` est inexact : en mode sombre, un rôle non pris en charge par le `switch` sort via `default: return;` **avant** d'atteindre `SetWindowTheme`, donc son association de thème n'est pas modifiée, pas "restaurée". Remplacer ce commentaire par :

```cpp
    // En mode clair, themeName reste nullptr : SetWindowTheme retire
    // l'association précédemment appliquée.
    // En mode sombre, les rôles non pris en charge quittent la fonction
    // sans modifier leur association de thème (default: return; ci-dessus).
```

- [ ] **Step 2 : Inspecter le diff avant de poursuivre**

```powershell
git diff -- application/DebugViewpp/DarkModeCompatibility.cpp
```

Le diff ne doit montrer que les 2 insertions ci-dessus plus le commentaire corrigé — rien d'autre. Si le diff montre des lignes non liées, les annuler avant de continuer.

- [ ] **Step 3 : Build pour valider la compilation**

```powershell
& "C:\Program Files\Microsoft Visual Studio\18\Enterprise\MSBuild\Current\Bin\MSBuild.exe" "vs2026\application\DebugViewpp\Debugviewpp.vcxproj" /p:Configuration=Release /p:Platform=x64 /maxcpucount /nologo
```

Attendu : 0 erreur.

- [ ] **Step 4 : Câbler les boutons de FilterBar**

Dans `application/DebugViewpp/FilterBar.cpp`, dans `RefreshThemeResources()`, après le bloc existant qui appelle `ApplyToControl` sur `IDC_QUICKFILTER_TEXT` (Edit) et avant l'appel final à `Invalidate()`, insérer :

```cpp
    for (int id : { IDC_QUICKFILTER_CLEAR, IDC_QUICKFILTER_EXCL, IDC_QUICKFILTER_HIGHLIGHT,
                    IDC_QUICKFILTER_TOKEN, IDC_QUICKFILTER_TRACK, IDC_QUICKFILTER_STOP })
    {
        HWND hBtn = GetDlgItem(id);
        if (::IsWindow(hBtn))
            ThemeManager::Get().Compat().ApplyToControl(hBtn, NativeControlRole::Button, kind);
    }
```

Par cohérence avec cette nouvelle boucle (qui utilise `::IsWindow(hBtn)`), remplacer aussi la garde existante `if (hEdit)` par `if (::IsWindow(hEdit))` sur la ligne juste au-dessus — `ApplyToControl` valide déjà le HWND en interne, ce n'est pas un correctif fonctionnel, seulement une homogénéisation de l'intention du code.

- [ ] **Step 5 : Câbler les boutons de FindDlg**

Même traitement dans `application/DebugViewpp/FindDlg.cpp`, `RefreshThemeResources()` :

```cpp
    for (int id : { IDC_FIND_CLEAR, IDC_NEXT, IDC_PREVIOUS })
    {
        HWND hBtn = GetDlgItem(id);
        if (::IsWindow(hBtn))
            ThemeManager::Get().Compat().ApplyToControl(hBtn, NativeControlRole::Button, kind);
    }
```

Et remplacer `if (hEdit)` par `if (::IsWindow(hEdit))` pour la même raison.

- [ ] **Step 6 : Inspecter les diffs**

```powershell
git diff -- application/DebugViewpp/FilterBar.cpp application/DebugViewpp/FindDlg.cpp
```

Confirmer que seules les boucles de boutons et les deux gardes `IsWindow` ont changé.

- [ ] **Step 7 : Build**

```powershell
& "C:\Program Files\Microsoft Visual Studio\18\Enterprise\MSBuild\Current\Bin\MSBuild.exe" "vs2026\application\DebugViewpp\Debugviewpp.vcxproj" /p:Configuration=Release /p:Platform=x64 /maxcpucount /nologo
```

Attendu : 0 erreur.

- [ ] **Step 8 : Vérification manuelle rapide (pas la validation complète — voir Task 4)**

Lancer `bin\Release\Debugviewpp.exe`, forcer Options > Theme > Always Dark, confirmer visuellement que les boutons/checkboxes de FilterBar (Excl/Highlight/Token/Track/Stop/X) et FindDlg (X/Next/Previous) ne sont plus blancs. Si un bouton reste blanc/illisible : ne pas corriger ad hoc — appliquer la politique de fallback (Global Constraints).

- [ ] **Step 9 : Commit**

```powershell
git status --short
git diff --check
```

Puis :

```bash
git add application/DebugViewpp/DarkModeCompatibility.cpp
git add application/DebugViewpp/FilterBar.cpp
git add application/DebugViewpp/FindDlg.cpp
git commit -m "feat: dark theme Phase 2 — boutons FilterBar/FindDlg via ApplyToControl"
```

Puis `git status --short` pour confirmer un arbre de travail propre sur ce périmètre.

**Exit criterion :** Build vert, diff limité aux changements décrits, boutons/checkboxes visuellement non blancs en mode Dark.

---

### Task 2 : Fond propre de FilterBar/FindDlg — `WM_ERASEBKGND`

**Files:**
- Modify: `application/DebugViewpp/FilterBar.h` (message map + déclaration)
- Modify: `application/DebugViewpp/FilterBar.cpp` (nouvelle implémentation `OnEraseBkgnd`)
- Modify: `application/DebugViewpp/FindDlg.h` (message map + déclaration)
- Modify: `application/DebugViewpp/FindDlg.cpp` (nouvelle implémentation `OnEraseBkgnd`)

**Interfaces:**
- Consomme : `m_darkBrush` (membre privé existant, géré par `RecreateThemeBrush()`/`OnDestroy()` en Phase 1 — ne pas dupliquer sa création/destruction), `ThemeManager::Get().IsDark()` (existant)
- Produit : rien de nouveau consommé par d'autres tâches

- [ ] **Step 0 : Confirmer `WS_CLIPCHILDREN` séparément sur les deux dialogues**

Ne pas déduire le style de l'un à partir de l'autre. En build Debug, ajouter temporairement (ou consigner le résultat dans le rapport de la tâche sans le garder dans le code final) :

```cpp
ATLASSERT((GetStyle() & WS_CLIPCHILDREN) != 0);
```

dans `CFilterBar::OnInitDialog` et séparément dans `CFindDlg::OnInitDialog`, build Debug, lancer l'app, confirmer qu'aucune assertion ne se déclenche. Retirer ces deux lignes avant le commit final de cette tâche (elles ne font pas partie de la spec — seulement une vérification ponctuelle). Si l'assertion se déclenche pour l'un des deux dialogues, ne pas ajouter `WS_CLIPCHILDREN` sans comprendre pourquoi il serait absent — remonter le problème plutôt que patcher.

- [ ] **Step 1 : Ajouter le handler dans le message map de FilterBar**

Dans `application/DebugViewpp/FilterBar.h`, dans `BEGIN_MSG_MAP(CFilterBar)`, ajouter une ligne (ordre non critique, mais avant `CHAIN_MSG_MAP`) :

```cpp
        MSG_WM_ERASEBKGND(OnEraseBkgnd)
```

Ajouter la déclaration publique à côté de `RefreshThemeResources()` :

```cpp
    BOOL OnEraseBkgnd(CDCHandle dc);
```

- [ ] **Step 2 : Implémenter `OnEraseBkgnd` dans FilterBar.cpp**

Ajouter cette fonction dans `application/DebugViewpp/FilterBar.cpp`, à côté de `RefreshThemeResources()` :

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

Aucune nouvelle allocation GDI : `m_darkBrush` est déjà créé/recréé par `RecreateThemeBrush()` et détruit dans `OnDestroy()` (Phase 1, inchangé).

- [ ] **Step 3 : Répéter pour FindDlg**

Dans `application/DebugViewpp/FindDlg.h`, dans `BEGIN_MSG_MAP(CFindDlg)` :

```cpp
        MSG_WM_ERASEBKGND(OnEraseBkgnd)
```

Déclaration publique à côté de `RefreshThemeResources()` :

```cpp
    BOOL OnEraseBkgnd(CDCHandle dc);
```

Dans `application/DebugViewpp/FindDlg.cpp` :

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

- [ ] **Step 4 : Inspecter les diffs**

```powershell
git diff -- application/DebugViewpp/FilterBar.h application/DebugViewpp/FilterBar.cpp application/DebugViewpp/FindDlg.h application/DebugViewpp/FindDlg.cpp
```

Confirmer l'absence des lignes `ATLASSERT` temporaires du Step 0 dans le diff final.

- [ ] **Step 5 : Build**

```powershell
& "C:\Program Files\Microsoft Visual Studio\18\Enterprise\MSBuild\Current\Bin\MSBuild.exe" "vs2026\application\DebugViewpp\Debugviewpp.vcxproj" /p:Configuration=Release /p:Platform=x64 /maxcpucount /nologo
```

Attendu : 0 erreur.

- [ ] **Step 6 : Vérification manuelle rapide Light/Dark**

Forcer Dark, confirmer visuellement que le fond entre les boutons/checkboxes de FilterBar et FindDlg n'est plus blanc. Basculer Light, confirmer que le fond redevient normal.

- [ ] **Step 7 : Commit**

```powershell
git status --short
git diff --check
```

```bash
git add application/DebugViewpp/FilterBar.h
git add application/DebugViewpp/FilterBar.cpp
git add application/DebugViewpp/FindDlg.h
git add application/DebugViewpp/FindDlg.cpp
git commit -m "feat: dark theme Phase 2 — fond propre FilterBar/FindDlg via WM_ERASEBKGND"
```

```powershell
git status --short
```

**Exit criterion :** Build vert. `WS_CLIPCHILDREN` confirmé sur les deux dialogues séparément. Fond entre les contrôles sombre en Dark, clair en Light, sans zone claire résiduelle.

---

### Task 3 : ReBar — `ApplyRebarTheme()` + intégration au flux de rafraîchissement

**Files:**
- Modify: `application/DebugViewpp/MainFrame.h` (nouvelle déclaration)
- Modify: `application/DebugViewpp/MainFrame.cpp` (nouvel include, `OnThemeRefresh`, nouvelle fonction `ApplyRebarTheme`)

**Interfaces:**
- Consomme : `ThemeManager::Get().IsDark()` (existant), `Colors::WindowBackground()`/`Colors::Text()` (existants), `m_hWndToolBar` (membre WTL existant — HWND du ReBar)
- Produit : `void CMainFrame::ApplyRebarTheme()` — consommée uniquement dans ce même fichier

- [ ] **Step 1 : Ajouter l'include `<uxtheme.h>`**

`SetWindowTheme` n'est déclarée que dans `<uxtheme.h>`, absent de `MainFrame.cpp` (ni direct ni transitif — `DarkModeCompatibility.h` ne l'inclut pas). `uxtheme.lib` est déjà lié au target `Debugviewpp`.

Dans `application/DebugViewpp/MainFrame.cpp`, repérer l'include existant `#include <cstdio>` et ajouter **uniquement** la ligne suivante juste après (ne pas dupliquer `#include <cstdio>` lui-même, qui reste inchangé) :

```cpp
#include <uxtheme.h>
```

- [ ] **Step 2 : Déclarer `ApplyRebarTheme()` dans MainFrame.h**

Repérer la déclaration existante de `OnThemeRefresh` :

```cpp
    LRESULT OnThemeRefresh(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
```

Ajouter **uniquement** cette nouvelle ligne juste après (ne pas dupliquer la déclaration de `OnThemeRefresh`, qui reste inchangée) :

```cpp
    void ApplyRebarTheme();
```

- [ ] **Step 3 : Implémenter `ApplyRebarTheme()` dans MainFrame.cpp**

Ajouter cette fonction juste avant `CMainFrame::OnThemeRefresh` :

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

Dans `CMainFrame::OnThemeRefresh`, entre l'appel `m_findDlg.RefreshThemeResources();` et le `RedrawWindow` final, insérer :

```cpp
    // ReBar (fond + légendes de bande) — n'invalide pas elle-même, voir plus bas
    ApplyRebarTheme();
```

Puis ajouter `RDW_ERASE` aux flags du `RedrawWindow` existant (nécessaire maintenant que des fonds de fenêtres changent — ReBar, FilterBar, FindDlg — pas seulement du texte/des brushes déjà gérés par `WM_CTLCOLOREDIT`) :

```cpp
    RedrawWindow(nullptr, nullptr,
        RDW_FRAME | RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
```

Ne rien changer d'autre dans cette fonction.

- [ ] **Step 5 : Inspecter les diffs**

```powershell
git diff -- application/DebugViewpp/MainFrame.h application/DebugViewpp/MainFrame.cpp
```

Confirmer : un seul `#include <uxtheme.h>` ajouté (pas de `#include <cstdio>` dupliqué), une seule déclaration `void ApplyRebarTheme();` ajoutée (pas de `OnThemeRefresh` dupliqué), la nouvelle fonction `ApplyRebarTheme`, l'appel inséré et `RDW_ERASE` ajouté dans `OnThemeRefresh` — rien d'autre.

- [ ] **Step 6 : Build**

```powershell
& "C:\Program Files\Microsoft Visual Studio\18\Enterprise\MSBuild\Current\Bin\MSBuild.exe" "vs2026\application\DebugViewpp\Debugviewpp.vcxproj" /p:Configuration=Release /p:Platform=x64 /maxcpucount /nologo
```

Attendu : 0 erreur.

- [ ] **Step 7 : Vérification manuelle — bascule à chaud**

Lancer l'app, forcer Dark via le menu : vérifier qu'**une zone de fond du ReBar vide et uniforme** (pas un gripper, une bordure, un séparateur ou un chevron) devient sombre. Les grippers/séparateurs/bordures/chevrons peuvent garder des couleurs classiques différentes — vérifier seulement qu'ils restent lisibles, sans grande zone claire ni contraste agressif. Les légendes "Find: "/"Filter: " doivent rester lisibles (texte clair sur fond sombre). Basculer Light : le ReBar doit redevenir visuellement identique à son état initial.

- [ ] **Step 8 : Vérification manuelle — démarrage à froid**

`ApplyRebarTheme()` n'est appelée que depuis `OnThemeRefresh`, qui répond à `WM_APP_THEME_REFRESH` — un message **posté** (pas synchrone) par `ThemeManager::Attach()` lors de `OnCreate`. Il existe un risque théorique que le ReBar s'affiche brièvement au thème clair avant que ce message posté soit traité (les messages postés sont normalement prioritaires sur `WM_PAINT` dans la boucle de messages Windows, ce qui rend ce risque peu probable en pratique, mais non vérifié empiriquement pour ce chemin précis). Ce risque ne concerne que le ReBar — FilterBar/FindDlg appliquent déjà leur thème de façon synchrone dans leur propre `OnInitDialog` (Tasks 1/2), sans dépendre de ce message posté.

Tester : sélectionner Always Dark → fermer complètement l'application → la relancer → observer si le ReBar affiche un état clair même bref avant de passer sombre. Répéter avec Always Light et avec le mode Auto/système si le thème système est sombre.

- Si aucun flash n'est observé : rien à faire, le exit criterion de cette tâche est satisfait tel quel.
- Si un flash est observé : ajouter un appel direct à `ApplyRebarTheme()` dans `CMainFrame::OnCreate`, juste après la création et l'insertion des 4 bandes (`rebar.LockBands(true);`) et **avant** `ThemeManager::Get().Attach(m_hWnd)` — sans ajouter de second `RedrawWindow` global (le premier paint de la fenêtre couvrira ce cas). Ne pas ajouter cet appel préventivement sans avoir observé le flash : Task 0 a déjà confirmé where `Attach()` se situe par rapport à la création du ReBar, ce qui suffit à localiser l'insertion si elle s'avère nécessaire.

- [ ] **Step 9 : Commit**

```powershell
git status --short
git diff --check
```

```bash
git add application/DebugViewpp/MainFrame.h
git add application/DebugViewpp/MainFrame.cpp
git commit -m "feat: dark theme Phase 2 — ApplyRebarTheme (fond + légendes ReBar)"
```

```powershell
git status --short
```

**Exit criterion :** Build vert, diff limité aux changements décrits. Fond du ReBar (hors décoratif) et légendes sombres en Dark, réversibles en Light, sans double repaint, démarrage à froid vérifié (avec correction appliquée si un flash a été observé).

---

### Task 4 : Bump de version + build final versionné + validation manuelle complète

**Files:**
- Modify: `application/DebugViewpp/version.h`
- Modify: `application/DebugViewpp/version.wxi`
- Modify: `CHANGELOG.md`
- Modify: `application/DebugViewpp/res/CHANGELOG.md`
- Aucun changement de code fonctionnel attendu dans cette tâche

**Interfaces:** aucune — tâche de clôture.

Le bump de version se fait **avant** le build/tests/validation finaux (pas après) : le binaire réellement validé doit contenir la version qui sera livrée, pas une version antérieure jamais recompilée.

- [ ] **Step 1 : Vérifier la version actuelle et le format du changelog**

```powershell
cat application/DebugViewpp/version.h
cat application/DebugViewpp/version.wxi
```

Lire les 20 premières lignes de `CHANGELOG.md` pour confirmer le format des entrées existantes (numéro de version, date, structure des sections).

- [ ] **Step 2 : Appliquer le bump**

Version cible définie par la spec (`docs/superpowers/specs/2026-09-11-dark-theme-phase2-design.md`, en-tête) : `1.23.0.0`. Si `version.h` contient déjà une version égale ou supérieure à `1.23.0.0` : **arrêter cette tâche et demander une décision** plutôt que de réduire ou écraser silencieusement une version existante.

Sinon, mettre à jour ensemble, dans le même format que les entrées existantes :
- `application/DebugViewpp/version.h`
- `application/DebugViewpp/version.wxi`
- `CHANGELOG.md` — nouvelle entrée décrivant la Phase 2 (boutons/checkboxes de FilterBar/FindDlg et fond/légendes du ReBar désormais thémés en sombre)
- `application/DebugViewpp/res/CHANGELOG.md` — copie synchronisée de `CHANGELOG.md`

- [ ] **Step 3 : Vérifier la synchronisation**

```powershell
git diff --check
git diff -- application/DebugViewpp/version.h application/DebugViewpp/version.wxi CHANGELOG.md application/DebugViewpp/res/CHANGELOG.md
```

Confirmer que `CHANGELOG.md` et `application/DebugViewpp/res/CHANGELOG.md` sont identiques après la mise à jour.

- [ ] **Step 4 : Build complet**

```powershell
& "C:\Program Files\Microsoft Visual Studio\18\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build vs2026 --config Release --parallel
```

Attendu : 0 erreur. Le compteur de build (4e chiffre de version) s'auto-incrémente à la compilation — comportement attendu, ne pas le corriger manuellement.

- [ ] **Step 5 : Tests automatisés (non-régression)**

```powershell
bin\Release\DebugviewppTest.exe
bin\Release\CobaltFusionTest.exe
```

Attendu : tous verts (aucune nouvelle logique pure introduite par ce plan — cette suite valide l'absence de régression, pas de nouveaux cas attendus).

- [ ] **Step 6 : Vérifier la version du binaire final**

Lancer `bin\Release\Debugviewpp.exe`, confirmer dans le titre de la fenêtre ou via Aide > À propos que la version affichée commence bien par `1.23.0`.

- [ ] **Step 7 : Validation manuelle sur ce binaire versionné — fonds et légendes**

En mode Dark :
1. Zone de fond du ReBar vide et uniforme (hors légende/bordure/gripper/chevron) → sombre.
2. Grippers/séparateurs/chevrons → rendu classique accepté, pas d'exigence de couleur exacte, seulement lisibilité.
3. Légendes "Find: "/"Filter: " → lisibles.
4. Zone de fond libre entre deux boutons/checkboxes de FilterBar et de FindDlg → sombre, plus de zone claire résiduelle.

- [ ] **Step 8 : Validation manuelle — états interactifs**

Pour chaque `PUSHBUTTON`/`DEFPUSHBUTTON` (`IDC_QUICKFILTER_CLEAR`, `IDC_FIND_CLEAR`, `IDC_NEXT`, `IDC_PREVIOUS`) en Dark : normal, survolé, pressé, focus clavier visible (Tab), activation souris et clavier (`Entrée` pour `IDC_NEXT`, `Espace`/`Entrée` pour les autres) fonctionnelles ; bordure par défaut de `IDC_NEXT` visible et cohérente.

Pour chaque `AUTOCHECKBOX` (`IDC_QUICKFILTER_EXCL/HIGHLIGHT/TOKEN/TRACK/STOP`) : état coché **et** décoché testés séparément, chacun non ambigu ; survol, pressé, focus clavier visibles ; activation `Espace` fonctionnelle.

État désactivé : si un de ces contrôles peut être désactivé dans le flux normal de l'appli, vérifier sa lisibilité en Dark ; sinon noter "non applicable" dans le rapport.

- [ ] **Step 9 : Validation manuelle — Contraste élevé (statique et dynamique)**

1. Démarrer l'application avec le Contraste élevé Windows **déjà actif** → ReBar, boutons et fonds de FilterBar/FindDlg doivent être au rendu système, pas sombres.
2. Activer le Contraste élevé pendant que l'app tourne (déjà en Dark) → confirmer que le cycle de thème se redéclenche et que le ReBar restaure les couleurs système, les boutons perdent leur association sombre, les fonds de FilterBar/FindDlg reprennent le rendu système.
3. Désactiver le Contraste élevé pendant que l'app tourne → confirmer le retour à l'état Dark (ou Light/Auto selon la préférence utilisateur active avant l'activation du Contraste élevé).

- [ ] **Step 10 : Validation manuelle — réversibilité et ressources**

1. Dark → Light → Dark → Light : à chaque étape, le rendu Light doit être visuellement identique au rendu Light initial.
2. `GetGuiResources` : démarrer l'appli, ~10 bascules Dark/Light pour stabiliser les ressources différées, relever une première mesure, puis 50 à 100 bascules supplémentaires, relever une seconde mesure → pas de croissance continue.
3. Redimensionner la fenêtre en Dark (le ReBar recalcule ses bandes) → pas de flash blanc résiduel après stabilisation.

- [ ] **Step 11 : Si un défaut bloquant est constaté à cette étape**

Ne pas corriger ad hoc sur ce binaire déjà versionné. Documenter le défaut, revenir à la tâche concernée (1, 2 ou 3), appliquer la politique de fallback (Global Constraints) si un bouton est en cause, corriger, puis **revenir à Step 4 de cette tâche** (rebuild complet) avant de re-valider — ne jamais livrer une version dont le binaire testé diffère du binaire final.

- [ ] **Step 12 : Commit final**

```powershell
git status --short
git diff --check
```

```bash
git add application/DebugViewpp/version.h
git add application/DebugViewpp/version.wxi
git add CHANGELOG.md
git add application/DebugViewpp/res/CHANGELOG.md
git commit -m "chore: bump version to 1.23.0.0 for dark theme Phase 2 (ReBar + boutons)"
```

```powershell
git status --short
```

Aucun `git push`.

**Exit criterion :** Build vert sur le binaire versionné `1.23.0.0`, suites de tests vertes, checklist de validation manuelle complète (fonds/légendes, états interactifs, Contraste élevé statique et dynamique, réversibilité, ressources GDI/USER) sans défaut bloquant non résolu sur ce même binaire, changelogs synchronisés, arbre de travail propre.
