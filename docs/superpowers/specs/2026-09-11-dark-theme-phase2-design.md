# Dark Theme Phase 2 — ReBar + Boutons — Design Specification

**Date:** 2026-09-11
**Version cible:** v1.23.0.0 (Phase 2, sous-ensemble)
**Branche:** develop
**Statut:** En révision — retirer ce statut avant implémentation
**Révision:** 2 — stratégie ReBar remplacée (NM_CUSTOMDRAW invalide → SetWindowTheme/RB_SETBKCOLOR/RB_SETTEXTCOLOR), ajout du fond propre de FilterBar/FindDlg (trou identifié par revue externe), validation par pixel corrigée, limitations reclassées bloquant/cosmétique
**Dépend de:** Phase 1 (v1.22.0.0, déjà mergée) — `ThemeManager`, `DarkModeCompatibility`, `Colors`, `ThemeState`/`ThemePalette`

---

## 1. Contexte et origine

La Phase 1 (spec `2026-09-08-dark-theme-design.md`) a livré le thème sombre pour LogView, les champs Edit de FilterBar/FindDlg, et la barre de titre. Son §1 réservait explicitement à une Phase 2 ultérieure : *"Toolbar, Rebar : fond custom via owner-draw ou `WM_ERASEBKGND`"*.

Un contrôle visuel post-livraison (capture d'écran, session du 2026-09-10) a confirmé que ce périmètre Phase 1 fonctionne comme prévu : les champs Find/Filter sont bien sombres (vérifié par échantillonnage pixel : RGB(30,30,30)), mais tout ce qui les entoure — bandeau ReBar, boutons, menu, toolbar — reste au thème système clair, exactement comme documenté. Ce n'est pas un défaut ; c'est le déclencheur légitime de cette Phase 2.

**Révision 1 → 2 :** une revue technique externe a identifié un défaut bloquant dans la stratégie `NM_CUSTOMDRAW` initiale (contrat de retour Win32 violé) et un trou de périmètre (fond propre de FilterBar/FindDlg jamais traité). Les deux ont été vérifiés — l'un contre la documentation Microsoft officielle, l'autre par capture d'écran en direct sur l'application qui tourne — et corrigés ci-dessous.

## 2. Périmètre de cette spec

### Inclus dans cette Phase 2 (ce document)

- **Boutons de FilterBar** : `IDC_QUICKFILTER_CLEAR` (PUSHBUTTON), `IDC_QUICKFILTER_EXCL`, `IDC_QUICKFILTER_HIGHLIGHT`, `IDC_QUICKFILTER_TOKEN`, `IDC_QUICKFILTER_TRACK`, `IDC_QUICKFILTER_STOP` (AUTOCHECKBOX)
- **Boutons de FindDlg** : `IDC_FIND_CLEAR` (PUSHBUTTON), `IDC_NEXT` (DEFPUSHBUTTON), `IDC_PREVIOUS` (PUSHBUTTON)
- **Fond du ReBar** (`m_hWndToolBar`, le HWND du ReBar dans cette base WTL) et légendes de bande **"Find: "/"Filter: "**
- **Fond propre de `FilterBar`/`FindDlg`** (les dialogues `#32770` eux-mêmes) — zone visible entre/autour de leurs contrôles enfants, distincte du fond du ReBar (voir §5, trou identifié en révision)

### Explicitement hors périmètre (reporté à une Phase 3 séparée)

- **Barre de menu** (`m_cmdBar`, classe `WTL_CommandBar`/`CCommandBarCtrl`) — note de découverte : ce n'est **pas** un menu Win32 natif (`SetMenu(nullptr)` désactive le menu OS, `AttachMenu` l'attache à un contrôle WTL de type toolbar). L'exclusion "définitive" de la Phase 1 (§1, *"Menus : `WM_UAHDRAWMENU*`... exclus"*) visait le menu natif Win32 ; elle ne s'applique pas nécessairement à `CCommandBarCtrl`, qui pourrait répondre à la même famille de techniques que la Toolbar. **Ceci est une piste pour la Phase 3, pas une décision prise ici — aucune implémentation anticipée.**
- **Toolbar principale** (icônes `IDR_MAINFRAME`) — nécessite un remplacement d'ImageList clair/sombre, hors périmètre.
- Dialogs modaux (FilterDlg, SourcesDlg, RunDlg) — inchangé, reste hors périmètre depuis la Phase 1.

## 3. Boutons — Réutilisation de `ApplyToControl`

### Motivation

Les boutons/checkboxes sont des contrôles Win32 standards. La technique déjà utilisée en Phase 1 pour ListView/Header/Edit (`AllowDarkModeForWindow` + `SetWindowTheme(hwnd, L"DarkMode_Explorer", nullptr)`) s'applique aux contrôles Button — c'est un des cas d'usage les plus documentés de cette technique dans la communauté win32-darkmode (boutons/checkboxes de Notepad, Explorer, etc.). **Précision importante :** cette technique reste une couche de compatibilité non officiellement garantie par Microsoft pour tous les contrôles et toutes les versions de Windows (`AllowDarkModeForWindow`/ordinaux privés, cf. Phase 1 `DarkModeCompatibility`) — elle n'est pas couverte par la documentation publique sur le thème sombre Win32, qui ne détaille pas le rendu de chaque contrôle standard.

### Changements

**`DarkModeCompatibility.h`** — aucun changement de signature. `NativeControlRole::Button` existe déjà dans l'enum (ajouté en Phase 1 mais jamais traité).

**`DarkModeCompatibility.cpp` — `ApplyToControl`** : ajouter `Button` à la liste de rôles qui reçoivent `AllowDarkModeForWindow`, et au `switch` qui assigne `themeName` :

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
// SetWindowTheme(hwnd, themeName, nullptr) est déjà appelé plus bas dans la
// fonction existante (Phase 1), inchangé. themeName == nullptr ici couvre
// à la fois le retour explicite au clair ET les rôles non pris en charge —
// SetWindowTheme(hwnd, nullptr, nullptr) retire toute association précédente.
```

**`FilterBar.cpp` — `RefreshThemeResources()`** : après l'appel existant sur `IDC_QUICKFILTER_TEXT`, ajouter un appel par bouton, avec garde `IsWindow` (pas seulement un test de nullité du HWND) :

```cpp
for (int id : { IDC_QUICKFILTER_CLEAR, IDC_QUICKFILTER_EXCL, IDC_QUICKFILTER_HIGHLIGHT,
                IDC_QUICKFILTER_TOKEN, IDC_QUICKFILTER_TRACK, IDC_QUICKFILTER_STOP })
{
    HWND hBtn = GetDlgItem(id);
    if (::IsWindow(hBtn))
        ThemeManager::Get().Compat().ApplyToControl(hBtn, NativeControlRole::Button, kind);
}
```

**`FindDlg.cpp` — `RefreshThemeResources()`** : même pattern pour `IDC_FIND_CLEAR`, `IDC_NEXT`, `IDC_PREVIOUS`.

`ApplyToControl` gère déjà nativement l'aller-retour clair↔sombre (l'appel est fait à chaque `RefreshThemeResources()`, y compris en mode clair où `themeName` redevient `nullptr` et retire l'association) — aucun code de restauration séparé n'est nécessaire ici, contrairement au ReBar (§4) où la restauration doit être gérée explicitement car elle touche des messages Win32 avec état (`RB_SETBKCOLOR`), pas une simple association de thème.

### Limitations — cosmétique vs bloquant

**Cosmétique, acceptée sans action :**
- Apparence du glyphe de coche `AUTOCHECKBOX` légèrement différente selon la version de Windows.
- Nuance du fond de bouton légèrement différente de `Colors::WindowBackground()` (le style visuel du contrôle peut appliquer sa propre nuance).

**Bloquant, à corriger si constaté en validation (§6) :**
- Coche invisible ou impossible à distinguer de son état inverse.
- Texte de bouton insuffisamment contrasté sur son fond.
- Rectangle de focus clavier invisible.
- État désactivé illisible.
- Fond blanc ou très clair résiduel sur un bouton en mode sombre.

Un défaut de cette seconde catégorie n'est jamais fermé comme une simple limitation de Windows — il déclenche une correction dans le fix wave de cette même phase.

### Ce que cette phase NE fait PAS

Ni `OnCtlColorBtn` ni `OnCtlColorStatic` ne sont ajoutés : contrairement à l'Edit control (Phase 1), les boutons/checkboxes themés via `SetWindowTheme("DarkMode_Explorer")` gèrent leur propre fond/texte par le style visuel, sans nécessiter de brush manuel — `WM_CTLCOLORBTN` ne permet de toute façon pas de recolorer correctement un bouton themé par styles visuels ; une personnalisation complète nécessiterait un owner-draw entier, explicitement hors périmètre (sur-ingénierie par rapport au gain visuel pour cette phase).

## 4. ReBar — Fond et légendes de bande

### Stratégie rejetée : `NM_CUSTOMDRAW`

La révision 1 de cette spec proposait un handler `NM_CUSTOMDRAW` qui combinait `CDDS_PREERASE`/`CDDS_PREPAINT` avec un retour `CDRF_NOTIFYITEMDRAW | CDRF_SKIPDEFAULT`. **Ce code est invalide** : d'après la documentation Microsoft (`nm-customdraw-rebar`, `nm-customdraw`), `CDRF_NOTIFYITEMDRAW` n'est un retour valide qu'au stade `CDDS_PREPAINT`, et `CDRF_SKIPDEFAULT` qu'au stade `CDDS_ITEMPREPAINT` — les deux combinés au même retour violent le contrat documenté. `CDDS_PREERASE` n'apparaît d'ailleurs dans aucun des retours documentés pour le ReBar. Un `CDRF_SKIPDEFAULT` renvoyé au mauvais stade risquait de supprimer le dessin des légendes, grippers, séparateurs et chevrons, ou de laisser le rendu natif repeindre le fond clair par-dessus le remplissage sombre. Cette approche est abandonnée.

### Stratégie retenue : désactivation du style visuel + `RB_SETBKCOLOR`/`RB_SETTEXTCOLOR`

`RB_SETBKCOLOR` (documentation Microsoft, `rb-setbkcolor`) : *"When visual styles are enabled, this message has no effect."* — confirmé. Il faut donc désactiver le style visuel du ReBar avant que ce message ait un quelconque effet.

`SetWindowTheme(hwnd, L"", L"")` (documentation Microsoft, `setwindowtheme`) : une chaîne vide *"does not match any section entries"*, ce qui empêche l'application de tout style visuel à cette fenêtre précise — sans affecter les fenêtres enfants (CommandBar, Toolbar, FindDlg, FilterBar restent des HWND séparés, chacun avec sa propre association de thème). `SetWindowTheme(hwnd, nullptr, nullptr)` retire l'association précédente et rétablit le comportement par défaut de la classe — c'est ce qu'on utilise pour revenir au clair.

**Vérifié dans le code réel (`atlframe.h` de WTL, `AddSimpleReBarBandCtrl`) :** `rbBand.fMask` ne contient jamais `RBBIM_COLORS` — aucune des 4 bandes (CommandBar, Toolbar, Find, Filter) ne pose de couleur individuelle. `RB_SETBKCOLOR` s'applique donc uniformément aux 4, sans conflit. Le même fichier confirme aussi, via son `ATLASSERT` de debug, que le HWND passé est bien de classe `REBARCLASSNAME` (`ReBarWindow32`) — cohérent avec l'énumération de fenêtres faite en direct sur l'instance qui tourne (`hwnd class=ReBarWindow32`).

### Décision de périmètre visuel

Le fond de **tout** le ReBar est repeint (pas seulement les bandes Find/Filter), pour une cohérence visuelle en attendant la Phase 3 — une bande sombre isolée entre deux bandes claires (CommandBar/Toolbar) serait plus étrange qu'un fond uniforme sombre sous des icônes encore claires. Recolorer le fond du ReBar **ne repeint pas** les contrôles enfants eux-mêmes (CommandBar, Toolbar, FindDlg, FilterBar se peignent chacun séparément) — uniquement le chrome propre du ReBar : bordures, espaces entre bandes, grippers, chevrons, et la zone de légende de texte des bandes Find/Filter.

**Limitation acceptée :** désactiver le style visuel du ReBar fait perdre son rendu moderne (grippers/séparateurs/chevrons passent en rendu classique non-thémé) au profit d'un rendu déterministe à couleur unie. C'est un compromis délibéré pour cette phase — un rendu "à l'ancienne" mais fiable plutôt qu'un rendu moderne mais indéterminé sous styles visuels actifs.

### Changements

**`MainFrame.h`** — nouvelle méthode déclarée (pas de handler `NM_CUSTOMDRAW`) :

```cpp
void RefreshRebarTheme();
```

**`MainFrame.cpp`** :

```cpp
void CMainFrame::RefreshRebarTheme()
{
    if (!::IsWindow(m_hWndToolBar))
        return;

    const bool dark = ThemeManager::Get().IsDark();

    if (dark)
    {
        // RB_SETBKCOLOR/RB_SETTEXTCOLOR sont ignorés tant que le ReBar a un
        // style visuel actif (doc Microsoft RB_SETBKCOLOR) — on le désactive
        // d'abord pour cette fenêtre précise, sans toucher aux enfants.
        ::SetWindowTheme(m_hWndToolBar, L"", L"");
        ::SendMessage(m_hWndToolBar, RB_SETBKCOLOR, 0,
                      static_cast<LPARAM>(Colors::WindowBackground()));
        ::SendMessage(m_hWndToolBar, RB_SETTEXTCOLOR, 0,
                      static_cast<LPARAM>(Colors::Text()));
    }
    else
    {
        ::SendMessage(m_hWndToolBar, RB_SETBKCOLOR, 0,
                      static_cast<LPARAM>(::GetSysColor(COLOR_BTNFACE)));
        ::SendMessage(m_hWndToolBar, RB_SETTEXTCOLOR, 0,
                      static_cast<LPARAM>(::GetSysColor(COLOR_BTNTEXT)));
        ::SetWindowTheme(m_hWndToolBar, nullptr, nullptr);
    }

    ::RedrawWindow(m_hWndToolBar, nullptr, nullptr,
                   RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
}
```

**Appel** : depuis `CMainFrame::OnThemeRefresh()` (Phase 1 §10), après les appels `RefreshThemeResources()` de FilterBar/FindDlg et avant le `RedrawWindow` global de fin de fonction (voir §6, flux de rafraîchissement révisé).

## 5. Fond propre de `FilterBar`/`FindDlg` — trou identifié en révision

### Constat

`CFilterBar`/`CFindDlg` sont des `DIALOGEX` (`WS_CHILD`), donc des fenêtres avec leur propre classe dialogue standard (`#32770`) qui peint son propre fond (brush de fond de classe, typiquement `COLOR_BTNFACE`) sur toute sa surface cliente — recolorer le ReBar (§4) ne touche **pas** cette surface, puisque ces dialogues sont des fenêtres enfants distinctes qui couvrent entièrement leur bande (leur `cx`/`cxMinChild` correspond à leur propre taille, cf. `AddSimpleReBarBandCtrl`).

**Vérifié empiriquement** : capture d'écran en direct de la bande Find/Filter sur l'instance qui tourne (`PrintWindow` sur la fenêtre principale, bande recadrée) — le fond derrière/entre les checkboxes et boutons (Excl/Highlight/Token/Track/Stop, X/Next/Previous) est une zone visible et uniforme, clairement distincte des zones edit (déjà sombres depuis la Phase 1) et du chrome du ReBar (§4). Sans traitement, cette zone resterait claire après le §4, créant des îlots clairs entre les boutons sombres.

### Traitement

`WM_ERASEBKGND` dans `CFilterBar` et `CFindDlg`, en réutilisant le brush déjà mis en cache par `RecreateThemeBrush()` (Phase 1 — `m_darkBrush`, déjà créé/détruit à chaque changement de thème pour `OnCtlColorEdit`) : **aucune nouvelle allocation GDI**, on peint simplement avec le brush existant.

**`FilterBar.h`/`FindDlg.h`** — nouveau handler déclaré + entrée message map :

```cpp
BOOL OnEraseBkgnd(CDCHandle dc);
```
```cpp
MSG_WM_ERASEBKGND(OnEraseBkgnd)
```

**`FilterBar.cpp`/`FindDlg.cpp`** :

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

Le fallback `m_darkBrush == nullptr` (échec de création GDI) suit le même principe que celui déjà établi en Phase 1 pour `OnCtlColorEdit` : ne jamais peindre de texte/fond sombre partiel, laisser le traitement par défaut gérer entièrement l'apparence plutôt que de risquer un rendu incohérent.

`WM_ERASEBKGND` d'une fenêtre parente n'efface que la zone non couverte par ses fenêtres enfants (Windows exclut automatiquement les régions des contrôles enfants) — ce handler ne repeint donc que les espaces/marges entre l'Edit, les boutons et les checkboxes, sans interférer avec le rendu propre de chaque bouton (§3).

## 6. Flux de rafraîchissement — ordre révisé

La révision 1 affirmait "aucun changement" au cycle existant. C'est inexact pour deux raisons : (1) `RB_SETBKCOLOR`/`SetWindowTheme` sur le ReBar (§4) doivent être appelés explicitement — rien ne les déclenche automatiquement — et (2) `RDW_ALLCHILDREN` seul, sans `RDW_ERASE`, ne garantit pas qu'un fond nouvellement changé soit effectivement effacé et repeint.

Ordre dans `CMainFrame::OnThemeRefresh()` (Phase 1 §10, complété) :

1. `ThemeManager::ConsumeRefresh()` a déjà mis à jour `ThemeState`/`ThemePalette` et appelé `Colors::Refresh()` (Phase 1, inchangé).
2. Pour chaque vue, `FilterBar`, `FindDlg` : appel `RefreshThemeResources()` existant (Phase 1) — couvre déjà Edit (Phase 1) et désormais les boutons (§3).
3. **Nouveau** : `RefreshRebarTheme()` (§4).
4. `RedrawWindow(nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN)` — **ajout de `RDW_ERASE`** par rapport à la Phase 1, nécessaire maintenant que des fonds de fenêtres changent (ReBar, FilterBar, FindDlg) et pas seulement du texte/des brushes déjà gérés par `WM_CTLCOLOREDIT`.

`RefreshRebarTheme()` (§4) invalide déjà spécifiquement le ReBar en interne ; le `RedrawWindow` global de fin de cycle reste nécessaire pour couvrir LogView/titre (Phase 1) et le nouveau `WM_ERASEBKGND` de FilterBar/FindDlg (§5), qui se déclenche naturellement dès que ces fenêtres sont invalidées avec effacement.

## 7. Validation manuelle (remplace les tests automatisés)

Aucune nouvelle logique pure — uniquement du rendu Win32. Pas de nouveau cas Boost.Test. Méthode : échantillonnage pixel en direct (Phase 1, Task 8), avec les corrections suivantes par rapport à la révision 1 :

- **Ne pas échantillonner le centre géométrique** d'un bouton/checkbox (peut tomber sur le texte, le glyphe, le rectangle de focus ou une zone de survol). Échantillonner un point intérieur déterminé, à l'écart du texte/glyphe/bordure (ex. un coin interne du bouton, quelques pixels en retrait des bords).
- **Ne pas exiger `(30,30,30)` pour tout contrôle natif.** Cette valeur reste la référence uniquement pour les surfaces explicitement peintes avec `Colors::WindowBackground()` (LogView, Edit, désormais ReBar et fond FilterBar/FindDlg). Un bouton/checkbox thémé par styles visuels peut légitimement utiliser une nuance différente, tant qu'elle reste sombre et contrastée avec son texte.

### Liste de vérification

1. Forcer Dark → échantillonner une zone intérieure de chaque bouton/checkbox (FilterBar ×6, FindDlg ×3) → sombre, texte contrasté et lisible, coche/glyphe distinguable.
2. Forcer Dark → échantillonner le chrome du ReBar (bordure/gripper, hors bande) → RGB(30,30,30) (peint via `RB_SETBKCOLOR`/`Colors::WindowBackground()`).
3. Forcer Dark → confirmer que les légendes "Find: "/"Filter: " restent lisibles (texte clair sur fond sombre).
4. Forcer Dark → échantillonner une zone entre deux boutons/checkboxes de FilterBar (le trou identifié en révision) → sombre, plus de zone claire résiduelle.
5. **Réversibilité** : Dark → Light → Dark → Light, à chaque étape confirmer que le rendu Light final est visuellement identique au rendu Light initial (pas de couleur sombre résiduelle sur le ReBar ou les fonds FilterBar/FindDlg).
6. Focus clavier : Tab jusqu'à `IDC_NEXT` (DEFPUSHBUTTON) et une checkbox → rectangle de focus visible en mode sombre.
7. État désactivé : si un des boutons peut être désactivé dans le flux normal de l'appli, vérifier sa lisibilité en mode sombre (sinon, noter "non applicable — aucun état désactivé atteignable pour ces contrôles").
8. Ressources GDI/USER (`GetGuiResources`) : démarrer l'appli, effectuer ~10 bascules Dark/Light pour stabiliser les ressources différées, relever une première mesure, puis 50 à 100 bascules supplémentaires, relever une seconde mesure → pas de croissance continue (une variation ponctuelle non-monotone n'est pas un défaut, une croissance à chaque cycle en est un).
9. Redimensionner la fenêtre pendant que Dark est actif (le ReBar recalcule ses bandes) → pas de flash blanc résiduel après stabilisation.

## 8. Fichiers affectés

- Modifier : `application/DebugViewpp/DarkModeCompatibility.cpp` (+`Button` au rôle, §3)
- Modifier : `application/DebugViewpp/FilterBar.h`/`.cpp` (boucle `ApplyToControl` sur 6 boutons §3 ; `OnEraseBkgnd` §5)
- Modifier : `application/DebugViewpp/FindDlg.h`/`.cpp` (boucle `ApplyToControl` sur 3 boutons §3 ; `OnEraseBkgnd` §5)
- Modifier : `application/DebugViewpp/MainFrame.h` (déclaration `RefreshRebarTheme()`)
- Modifier : `application/DebugViewpp/MainFrame.cpp` (implémentation `RefreshRebarTheme()`, appel dans `OnThemeRefresh()`, ajout `RDW_ERASE`)

Aucun nouveau fichier. Aucun changement à `CMakeLists.txt` attendu (Phase 1 lie déjà `uxtheme`/`dwmapi`) — à confirmer par l'implémenteur en relisant `CMakeLists.txt` avant de clore la tâche, pas supposé a priori.

## 9. Limitations volontairement acceptées — Phase 2

- Rendu classique (non-thémé) du chrome du ReBar en mode sombre — grippers/séparateurs/chevrons perdent le rendu moderne des styles visuels (§4, compromis délibéré pour un fond déterministe).
- Glyphe de coche `AUTOCHECKBOX` potentiellement non uniformément sombre selon la version Windows (§3, cosmétique).
- Menu (`CCommandBarCtrl`) et Toolbar (icônes) restent non thémés — Phase 3 séparée, non anticipée ici.
- Dialogs modaux (FilterDlg, SourcesDlg, RunDlg) restent non thémés — hors périmètre depuis la Phase 1.
