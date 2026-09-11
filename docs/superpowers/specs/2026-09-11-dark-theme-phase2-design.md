# Dark Theme Phase 2 — ReBar + Boutons — Design Specification

**Date:** 2026-09-11
**Version cible:** v1.23.0.0 (Phase 2, sous-ensemble)
**Branche:** develop
**Statut:** En révision — retirer ce statut avant implémentation
**Dépend de:** Phase 1 (v1.22.0.0, déjà mergée) — `ThemeManager`, `DarkModeCompatibility`, `Colors`, `ThemeState`/`ThemePalette`

---

## 1. Contexte et origine

La Phase 1 (spec `2026-09-08-dark-theme-design.md`) a livré le thème sombre pour LogView, les champs Edit de FilterBar/FindDlg, et la barre de titre. Son §1 réservait explicitement à une Phase 2 ultérieure : *"Toolbar, Rebar : fond custom via owner-draw ou `WM_ERASEBKGND`"*.

Un contrôle visuel post-livraison (capture d'écran, session du 2026-09-10) a confirmé que ce périmètre Phase 1 fonctionne comme prévu : les champs Find/Filter sont bien sombres (vérifié par échantillonnage pixel : RGB(30,30,30)), mais tout ce qui les entoure — bandeau ReBar, boutons, menu, toolbar — reste au thème système clair, exactement comme documenté. Ce n'est pas un défaut ; c'est le déclencheur légitime de cette Phase 2.

## 2. Périmètre de cette spec

### Inclus dans cette Phase 2 (ce document)

- **Boutons de FilterBar** : `IDC_QUICKFILTER_CLEAR` (PUSHBUTTON), `IDC_QUICKFILTER_EXCL`, `IDC_QUICKFILTER_HIGHLIGHT`, `IDC_QUICKFILTER_TOKEN`, `IDC_QUICKFILTER_TRACK`, `IDC_QUICKFILTER_STOP` (AUTOCHECKBOX)
- **Boutons de FindDlg** : `IDC_FIND_CLEAR` (PUSHBUTTON), `IDC_NEXT` (DEFPUSHBUTTON), `IDC_PREVIOUS` (PUSHBUTTON)
- **Fond du ReBar** (`m_hWndToolBar`, le HWND du ReBar dans cette base WTL) et légendes de bande **"Find: "/"Filter: "** (captions `RBBIM_TEXT` posées par `AddSimpleReBarBand`, pas des contrôles enfants)

### Explicitement hors périmètre (reporté à une Phase 3 séparée)

- **Barre de menu** (`m_cmdBar`, classe `WTL_CommandBar`/`CCommandBarCtrl`) — note de découverte : ce n'est **pas** un menu Win32 natif (`SetMenu(nullptr)` désactive le menu OS, `AttachMenu` l'attache à un contrôle WTL de type toolbar). L'exclusion "définitive" de la Phase 1 (§1, *"Menus : `WM_UAHDRAWMENU*`... exclus"*) visait le menu natif Win32 ; elle ne s'applique pas nécessairement à `CCommandBarCtrl`, qui pourrait répondre à la même famille de techniques que la Toolbar. **Ceci est une piste pour la Phase 3, pas une décision prise ici.**
- **Toolbar principale** (icônes `IDR_MAINFRAME`) — nécessite un remplacement d'ImageList clair/sombre, hors périmètre.
- Dialogs modaux (FilterDlg, SourcesDlg, RunDlg) — inchangé, reste Phase 1's "hors spec".

## 3. Boutons — Réutilisation de `ApplyToControl`

### Motivation

Les boutons/checkboxes sont des contrôles Win32 standards. La technique déjà utilisée en Phase 1 pour ListView/Header/Edit (`AllowDarkModeForWindow` + `SetWindowTheme(hwnd, L"DarkMode_Explorer", nullptr)`) s'applique nativement aux contrôles Button — c'est en réalité l'un des cas d'usage les plus documentés de cette technique dans la communauté win32-darkmode (boutons/checkboxes de Notepad, Explorer, etc.). Aucun nouveau mécanisme n'est nécessaire, seulement une extension du rôle existant.

### Changements

**`DarkModeCompatibility.h`** — aucun changement de signature. `NativeControlRole::Button` existe déjà dans l'enum (ajouté en Phase 1 mais jamais traité).

**`DarkModeCompatibility.cpp` — `ApplyToControl`** : ajouter `Button` à la liste de rôles qui reçoivent `AllowDarkModeForWindow`, et au `switch` qui assigne `themeName = L"DarkMode_Explorer"` :

```cpp
if (m_fnAllowDarkModeForWindow &&
    (role == NativeControlRole::ListView || role == NativeControlRole::Header ||
     role == NativeControlRole::Edit || role == NativeControlRole::Button))
{
    m_fnAllowDarkModeForWindow(hwnd, dark ? TRUE : FALSE);
}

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
        return;
    }
}
```

**`FilterBar.cpp` — `RefreshThemeResources()`** : après l'appel existant sur `IDC_QUICKFILTER_TEXT`, ajouter un appel par bouton :

```cpp
for (int id : { IDC_QUICKFILTER_CLEAR, IDC_QUICKFILTER_EXCL, IDC_QUICKFILTER_HIGHLIGHT,
                IDC_QUICKFILTER_TOKEN, IDC_QUICKFILTER_TRACK, IDC_QUICKFILTER_STOP })
{
    HWND hBtn = GetDlgItem(id);
    if (hBtn)
        ThemeManager::Get().Compat().ApplyToControl(hBtn, NativeControlRole::Button, kind);
}
```

**`FindDlg.cpp` — `RefreshThemeResources()`** : même pattern pour `IDC_FIND_CLEAR`, `IDC_NEXT`, `IDC_PREVIOUS`.

### Risque accepté

Le glyphe de coche natif des `AUTOCHECKBOX` peut rester visuellement clair même avec `"DarkMode_Explorer"` appliqué, selon la version de Windows — limitation connue de cette technique sur ce sous-type de contrôle, pas un bug d'implémentation. Aucun owner-draw n'est prévu dans cette phase pour corriger ce détail (sur-ingénierie par rapport au gain visuel).

### Ce que cette phase NE fait PAS

Ni `OnCtlColorBtn` ni `OnCtlColorStatic` ne sont ajoutés : contrairement à l'Edit control (Phase 1), les boutons/checkboxes themés via `SetWindowTheme("DarkMode_Explorer")` gèrent leur propre fond/texte par le thème visuel, sans nécessiter de brush manuel. Si la validation manuelle (§6) révèle un besoin, ce sera traité comme une correction dans le fix wave de cette même phase, pas une nouvelle spec.

## 4. ReBar — Fond et légendes de bande via `NM_CUSTOMDRAW`

### Motivation

`AddSimpleReBarBand(m_findDlg, L"Find: ", 0, 320)` et l'équivalent pour `m_filterBar` posent une légende (`RBBIM_TEXT`) dessinée par le ReBar lui-même — ce n'est pas un contrôle enfant, donc `ApplyToControl` ne peut rien y faire. Le ReBar notifie déjà `CMainFrame` (`rebar.SetNotifyWnd(*this)`, `MainFrame.cpp:273`), donc `WM_NOTIFY`/`NM_CUSTOMDRAW` y arrive déjà — il suffit d'ajouter un handler.

### Décision de périmètre visuel

Le fond de **tout** le ReBar est repeint (pas seulement les bandes Find/Filter), pour une cohérence visuelle en attendant la Phase 3 — une bande sombre isolée entre deux bandes claires (CommandBar/Toolbar) serait plus étrange qu'un fond uniforme sombre sous des icônes encore claires. **Ceci ne repeint pas les contrôles enfants** (CommandBar, Toolbar, FindDlg, FilterBar sont des fenêtres séparées qui se peignent elles-mêmes) — uniquement le chrome propre du ReBar (bordures, espaces entre bandes, zone de légende).

### Changements

**`MainFrame.h`** — nouveau handler déclaré :

```cpp
LRESULT OnRebarCustomDraw(NMHDR* pnmh);
```

**Message map (`MainFrame.cpp`)** — ajouter avant `CHAIN_MSG_MAP(TabbedFrame)` :

```cpp
NOTIFY_CODE_HANDLER_EX(NM_CUSTOMDRAW, OnRebarCustomDraw)
```

**`OnRebarCustomDraw`** — invariant obligatoire : filtrer sur `hwndFrom` avant tout traitement, car `NM_CUSTOMDRAW` est émis par plusieurs contrôles du frame (le ListView actif le fait déjà pour son propre rendu) :

```cpp
LRESULT CMainFrame::OnRebarCustomDraw(NMHDR* pnmh)
{
    if (pnmh->hwndFrom != m_hWndToolBar || !ThemeManager::Get().IsDark())
    {
        SetMsgHandled(FALSE);
        return CDRF_DODEFAULT;
    }

    auto* pcd = reinterpret_cast<NMCUSTOMDRAW*>(pnmh);
    switch (pcd->dwDrawStage)
    {
    case CDDS_PREERASE:
    case CDDS_PREPAINT:
    {
        CDCHandle dc(pcd->hdc);
        CRect rc(pcd->rc);
        dc.FillSolidRect(&rc, Colors::WindowBackground());
        return CDRF_NOTIFYITEMDRAW | CDRF_SKIPDEFAULT;
    }
    case CDDS_ITEMPREPAINT:
    {
        // Légende de bande ("Find: "/"Filter: ") — dessinée par défaut,
        // seule la couleur de texte doit changer.
        CDCHandle dc(pcd->hdc);
        dc.SetTextColor(Colors::Text());
        dc.SetBkMode(TRANSPARENT);
        return CDRF_DODEFAULT;
    }
    default:
        return CDRF_DODEFAULT;
    }
}
```

*(Signatures indicatives — l'implémenteur doit vérifier `CDCHandle`/`CRect` déjà inclus dans ce fichier, et le comportement exact de `CDDS_ITEMPREPAINT` pour la couleur de texte de légende sur cette version de comctl32 ; ajuster si `SetTextColor` seul ne suffit pas à faire apparaître le texte en clair sur fond sombre.)*

### Nouvel invariant global (à ajouter à la liste de contraintes du plan)

Tout handler `NM_CUSTOMDRAW` ajouté sur `CMainFrame` **doit** filtrer sur `pnmh->hwndFrom` avant de traiter la notification — plusieurs contrôles (ListView actif, ReBar) partagent ce message.

## 5. Flux de données — Aucun changement

Le cycle existant (`ThemeManager::ConsumeRefresh()` → `RedrawWindow(nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN)` dans `OnThemeRefresh`, Phase 1 §10) déclenche déjà un repaint de toute la hiérarchie de fenêtres, y compris le ReBar — donc `OnRebarCustomDraw` sera naturellement invoqué sans modification de `ThemeManager` ou `OnThemeRefresh`. Les appels `ApplyToControl` sur les boutons sont ajoutés dans les `RefreshThemeResources()` déjà appelées par ce même cycle (Phase 1 §11).

## 6. Validation manuelle (remplace les tests automatisés)

Aucune nouvelle logique pure — uniquement du rendu Win32. Validation par échantillonnage pixel en direct (méthode Phase 1, Task 8), pas par inspection visuelle seule :

1. Forcer Dark → échantillonner le pixel central de chaque bouton/checkbox de FilterBar et FindDlg → attendu proche de `Colors::WindowBackground()` (30,30,30), pas blanc.
2. Forcer Dark → échantillonner un pixel du ReBar hors bande (zone de bordure/gripper) → attendu (30,30,30).
3. Forcer Dark → confirmer visuellement/pixel que "Find: "/"Filter: " restent lisibles (texte clair sur fond sombre, pas texte sombre sur fond sombre).
4. Forcer Light puis Dark plusieurs fois de suite → pas de fuite de handles GDI/USER (`GetGuiResources`), même méthode que Task 8 item 13.
5. Redimensionner la fenêtre pendant que Dark est actif (le ReBar recalcule ses bandes) → pas de flash blanc résiduel.
6. Vérifier qu'un `NM_CUSTOMDRAW` provenant du ListView actif n'est pas intercepté par erreur par `OnRebarCustomDraw` (l'invariant `hwndFrom` tient) — inspection de code suffit, pas de test live nécessaire.

## 7. Fichiers affectés

- Modifier : `application/DebugViewpp/DarkModeCompatibility.cpp` (+`Button` au rôle)
- Modifier : `application/DebugViewpp/FilterBar.cpp` (boucle `ApplyToControl` sur 6 boutons)
- Modifier : `application/DebugViewpp/FindDlg.cpp` (boucle `ApplyToControl` sur 3 boutons)
- Modifier : `application/DebugViewpp/MainFrame.h` (déclaration `OnRebarCustomDraw`)
- Modifier : `application/DebugViewpp/MainFrame.cpp` (message map + implémentation `OnRebarCustomDraw`)

Aucun nouveau fichier. Aucun changement à `CMakeLists.txt`.

## 8. Limitations volontairement acceptées — Phase 2

- Glyphe de coche AUTOCHECKBOX potentiellement non uniformément sombre selon la version Windows (voir §3).
- Menu (`CCommandBarCtrl`) et Toolbar (icônes) restent non thémés — Phase 3 séparée.
- Dialogs modaux (FilterDlg, SourcesDlg, RunDlg) restent non thémés — hors périmètre depuis la Phase 1.
