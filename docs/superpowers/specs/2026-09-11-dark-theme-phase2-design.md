# Dark Theme Phase 2 — ReBar + Boutons — Design Specification

**Date:** 2026-09-11
**Version cible:** v1.23.0.0 (Phase 2, sous-ensemble)
**Branche:** develop
**Statut:** Prête pour implémentation — GO
**Révision:** 3 — suppression du double repaint (`ApplyRebarTheme` ne repeint plus elle-même), description exacte de ce que `RB_SETBKCOLOR`/`RB_SETTEXTCOLOR` recolorent réellement (éléments décoratifs exclus), politique de fallback explicite pour les boutons, clipping `WM_ERASEBKGND` vérifié empiriquement (pas supposé), matrice de validation étendue aux états interactifs, contraste élevé documenté
**Dépend de:** Phase 1 (v1.22.0.0, déjà mergée) — `ThemeManager`, `DarkModeCompatibility`, `Colors`, `ThemeState`/`ThemePalette`

---

## 1. Contexte et origine

La Phase 1 (spec `2026-09-08-dark-theme-design.md`) a livré le thème sombre pour LogView, les champs Edit de FilterBar/FindDlg, et la barre de titre. Son §1 réservait explicitement à une Phase 2 ultérieure : *"Toolbar, Rebar : fond custom via owner-draw ou `WM_ERASEBKGND`"*.

Un contrôle visuel post-livraison (capture d'écran, session du 2026-09-10) a confirmé que ce périmètre Phase 1 fonctionne comme prévu : les champs Find/Filter sont bien sombres (vérifié par échantillonnage pixel : RGB(30,30,30)), mais tout ce qui les entoure — bandeau ReBar, boutons, menu, toolbar — reste au thème système clair, exactement comme documenté. Ce n'est pas un défaut ; c'est le déclencheur légitime de cette Phase 2.

**Historique des révisions :**
- **Révision 1 → 2** : une revue technique a identifié un défaut bloquant dans la stratégie `NM_CUSTOMDRAW` initiale (contrat de retour Win32 violé) et un trou de périmètre (fond propre de FilterBar/FindDlg jamais traité). Vérifiés contre la documentation Microsoft officielle et par capture d'écran en direct, puis corrigés.
- **Révision 2 → 3** : une seconde revue a identifié un double repaint du ReBar, une description trop optimiste de ce que `RB_SETBKCOLOR` recolore réellement (éléments décoratifs classiques exclus), une affirmation non vérifiée sur le clipping `WM_ERASEBKGND`, une contradiction sur le fallback des boutons en cas d'échec de `DarkMode_Explorer`, et une matrice de validation incomplète sur les états interactifs. Tous vérifiés (doc Microsoft officielle + vérification empirique en direct sur l'instance qui tourne) et corrigés ci-dessous. La demande d'ajouter une matrice DPI/versions Windows a été explicitement déclinée pour cette phase (voir §7, note de portée).

## 2. Périmètre de cette spec

### Inclus dans cette Phase 2 (ce document)

- **Boutons de FilterBar** : `IDC_QUICKFILTER_CLEAR` (PUSHBUTTON), `IDC_QUICKFILTER_EXCL`, `IDC_QUICKFILTER_HIGHLIGHT`, `IDC_QUICKFILTER_TOKEN`, `IDC_QUICKFILTER_TRACK`, `IDC_QUICKFILTER_STOP` (AUTOCHECKBOX)
- **Boutons de FindDlg** : `IDC_FIND_CLEAR` (PUSHBUTTON), `IDC_NEXT` (DEFPUSHBUTTON), `IDC_PREVIOUS` (PUSHBUTTON)
- **Fond du ReBar** (`m_hWndToolBar`, le HWND du ReBar dans cette base WTL) et légendes de bande **"Find: "/"Filter: "**
- **Fond propre de `FilterBar`/`FindDlg`** (les dialogues `#32770` eux-mêmes) — zone visible entre/autour de leurs contrôles enfants, distincte du fond du ReBar (§5)

### Explicitement hors périmètre (reporté à une Phase 3 séparée)

- **Barre de menu** (`m_cmdBar`, classe `WTL_CommandBar`/`CCommandBarCtrl`) — note de découverte : ce n'est **pas** un menu Win32 natif (`SetMenu(nullptr)` désactive le menu OS, `AttachMenu` l'attache à un contrôle WTL de type toolbar). L'exclusion "définitive" de la Phase 1 (§1, *"Menus : `WM_UAHDRAWMENU*`... exclus"*) visait le menu natif Win32 ; elle ne s'applique pas nécessairement à `CCommandBarCtrl`, qui pourrait répondre à la même famille de techniques que la Toolbar. **Ceci est une piste pour la Phase 3, pas une décision prise ici — aucune implémentation anticipée.**
- **Toolbar principale** (icônes `IDR_MAINFRAME`) — nécessite un remplacement d'ImageList clair/sombre, hors périmètre.
- Dialogs modaux (FilterDlg, SourcesDlg, RunDlg) — inchangé, reste hors périmètre depuis la Phase 1.
- **Validation DPI (100/150/200%) et multi-versions Windows** — décision explicite, pas un oubli. Voir §7, note de portée.

## 3. Boutons — Réutilisation de `ApplyToControl`

### Motivation

Les boutons/checkboxes sont des contrôles Win32 standards. La technique déjà utilisée en Phase 1 pour ListView/Header/Edit (`AllowDarkModeForWindow` + `SetWindowTheme(hwnd, L"DarkMode_Explorer", nullptr)`) s'applique aux contrôles Button — c'est un des cas d'usage les plus documentés de cette technique dans la communauté win32-darkmode (boutons/checkboxes de Notepad, Explorer, etc.). **Précision importante :** cette technique reste une couche de compatibilité non officiellement garantie par Microsoft pour tous les contrôles et toutes les versions de Windows — elle n'est pas couverte par la documentation publique sur le thème sombre Win32, qui ne détaille pas le rendu de chaque contrôle standard.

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

**`FilterBar.cpp` — `RefreshThemeResources()`** : après l'appel existant sur `IDC_QUICKFILTER_TEXT`, ajouter un appel par bouton, avec garde `IsWindow` :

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

### Politique de fallback si `DarkMode_Explorer` est insuffisant sur un bouton

`DarkMode_Explorer` est la **seule** stratégie prévue pour les boutons dans le périmètre initial de cette phase. Si un défaut bloquant (voir liste ci-dessous) est constaté en validation (§7) sur une version de Windows officiellement supportée par DebugView++, la Phase 2 **ne peut pas être close en l'état**. Une décision de conception explicite doit alors être prise entre :

1. étendre la Phase 2 avec un owner-draw ciblé pour le seul type de contrôle défaillant (pas une réécriture générale) ;
2. retirer temporairement ce type de contrôle du périmètre sombre (il reste au rendu système, comme avant cette phase) ;
3. reporter son traitement à une phase ultérieure, avec une entrée explicite dans les limitations (§9).

Aucun owner-draw n'est ajouté implicitement sans repasser par une mise à jour de cette spec — ce n'est pas une clause "à ajuster si besoin", c'est une règle de décision : le choix (1)/(2)/(3) est fait par le contrôleur du plan au moment où le défaut est constaté, jamais improvisé par l'implémenteur en cours de tâche.

### Limitations — cosmétique vs bloquant

**Cosmétique, acceptée sans action :**
- Apparence du glyphe de coche `AUTOCHECKBOX` légèrement différente selon la version de Windows.
- Nuance du fond de bouton légèrement différente de `Colors::WindowBackground()` (le style visuel du contrôle peut appliquer sa propre nuance).
- Petites différences de rendu entre versions de Windows n'affectant pas la lisibilité.

**Bloquant, déclenche la politique de fallback ci-dessus :**
- Coche invisible ou impossible à distinguer de son état inverse.
- Texte de bouton insuffisamment contrasté sur son fond.
- Rectangle de focus clavier invisible.
- État désactivé illisible.
- Fond blanc ou très clair résiduel sur un bouton en mode sombre.

### Ce que cette phase NE fait PAS

Ni `OnCtlColorBtn` ni `OnCtlColorStatic` ne sont ajoutés : contrairement à l'Edit control (Phase 1), les boutons/checkboxes themés via `SetWindowTheme("DarkMode_Explorer")` gèrent leur propre fond/texte par le style visuel, sans nécessiter de brush manuel — `WM_CTLCOLORBTN` ne permet de toute façon pas de recolorer correctement un bouton themé par styles visuels. Un owner-draw complet reste hors périmètre par défaut (sur-ingénierie par rapport au gain visuel), sauf déclenchement explicite de la politique de fallback ci-dessus.

## 4. ReBar — Fond et légendes de bande

### Stratégie rejetée : `NM_CUSTOMDRAW`

La révision 1 proposait un handler `NM_CUSTOMDRAW` combinant `CDDS_PREERASE`/`CDDS_PREPAINT` avec un retour `CDRF_NOTIFYITEMDRAW | CDRF_SKIPDEFAULT`. **Ce code est invalide** : d'après la documentation Microsoft (`nm-customdraw-rebar`, `nm-customdraw`), `CDRF_NOTIFYITEMDRAW` n'est un retour valide qu'au stade `CDDS_PREPAINT`, et `CDRF_SKIPDEFAULT` qu'au stade `CDDS_ITEMPREPAINT` — les deux combinés au même retour violent le contrat documenté. `CDDS_PREERASE` n'apparaît d'ailleurs dans aucun des retours documentés pour le ReBar. Cette approche est abandonnée.

### Stratégie retenue : désactivation du style visuel + `RB_SETBKCOLOR`/`RB_SETTEXTCOLOR`

`RB_SETBKCOLOR` (documentation Microsoft, `rb-setbkcolor`) : *"When visual styles are enabled, this message has no effect."* — confirmé texto. `RB_SETTEXTCOLOR` (documentation Microsoft, `rb-settextcolor`) ne contient **pas** cette clause explicitement — sa documentation ne dit ni qu'il est affecté par les styles visuels, ni qu'il ne l'est pas. On désactive le style visuel du ReBar dans les deux cas, par cohérence et parce que c'est nécessaire pour `RB_SETBKCOLOR`, sans supposer un comportement de `RB_SETTEXTCOLOR` que Microsoft ne documente pas.

`SetWindowTheme(hwnd, L"", L"")` (documentation Microsoft, `setwindowtheme`) : une chaîne vide *"does not match any section entries"*, ce qui empêche l'application de tout style visuel à cette fenêtre précise — sans affecter les fenêtres enfants (CommandBar, Toolbar, FindDlg, FilterBar restent des HWND séparés, chacun avec sa propre association de thème). `SetWindowTheme(hwnd, nullptr, nullptr)` retire l'association précédente et rétablit le comportement par défaut de la classe — utilisé pour revenir au clair.

**Vérifié dans le code réel (`atlframe.h` de WTL, `AddSimpleReBarBandCtrl`) :** `rbBand.fMask` ne contient jamais `RBBIM_COLORS` — aucune des 4 bandes (CommandBar, Toolbar, Find, Filter) ne pose de couleur individuelle. `RB_SETBKCOLOR` s'applique donc uniformément aux 4, sans conflit. Le même fichier confirme, via son `ATLASSERT` de debug, que le HWND passé est bien de classe `REBARCLASSNAME` (`ReBarWindow32`) — cohérent avec l'énumération de fenêtres faite en direct sur l'instance qui tourne.

### Ce que `RB_SETBKCOLOR`/`RB_SETTEXTCOLOR` recolorent réellement — précision obligatoire

D'après la documentation Microsoft (`rb-setbkcolor`, `rb-settextcolor`), ces messages contrôlent respectivement **le fond par défaut du ReBar et de ses bandes** (celles sans couleur individuelle — vérifié : c'est le cas des 4 bandes ici) et **la couleur de texte par défaut des légendes de bande**. Ils ne documentent aucune garantie sur les éléments décoratifs classiques — **grippers, séparateurs, bordures, chevrons** — qui, une fois le style visuel désactivé, se rendent avec les couleurs système classiques (typiquement dérivées de `COLOR_BTNSHADOW`/`COLOR_BTNHIGHLIGHT`), potentiellement différentes de `Colors::WindowBackground()`.

**Critère d'acceptation** : ces éléments décoratifs peuvent utiliser des nuances classiques différentes du fond sombre, mais ne doivent produire ni grande zone claire, ni contraste agressif, ni élément illisible. Si leur rendu est jugé inacceptable en validation (§7), la stratégie ReBar doit être réévaluée — ce n'est pas fermable automatiquement comme une simple variation cosmétique, à la différence des boutons (§3) où une nuance différente est explicitement acceptée.

### Décision de périmètre visuel

Le fond de **tout** le ReBar est repeint (pas seulement les bandes Find/Filter), pour une cohérence visuelle en attendant la Phase 3 — une bande sombre isolée entre deux bandes claires (CommandBar/Toolbar) serait plus étrange qu'un fond uniforme sombre sous des icônes encore claires. Recolorer le fond du ReBar **ne repeint pas** les contrôles enfants eux-mêmes (CommandBar, Toolbar, FindDlg, FilterBar se peignent chacun séparément).

**Limitation acceptée :** désactiver le style visuel du ReBar fait perdre son rendu moderne au profit d'un rendu déterministe pour le fond et les légendes, avec un rendu classique pour les éléments décoratifs (voir critère d'acceptation ci-dessus). Compromis délibéré pour cette phase.

### Changements

**`MainFrame.h`** — nouvelle méthode déclarée (pas de handler `NM_CUSTOMDRAW`). Nommée `ApplyRebarTheme` (pas `RefreshRebarTheme`) pour signaler explicitement qu'elle **modifie l'état sans provoquer elle-même de repaint** — le repaint est unique et centralisé en fin de cycle (§6) :

```cpp
void ApplyRebarTheme();
```

**`MainFrame.cpp`** :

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
    // en fin de CMainFrame::OnThemeRefresh() (§6).
}
```

**Appel** : depuis `CMainFrame::OnThemeRefresh()` (Phase 1 §10), voir ordre exact en §6.

## 5. Fond propre de `FilterBar`/`FindDlg`

### Constat

`CFilterBar`/`CFindDlg` sont des `DIALOGEX` (`WS_CHILD`), donc des fenêtres avec leur propre classe dialogue standard (`#32770`) qui peint son propre fond sur toute sa surface cliente — recolorer le ReBar (§4) ne touche **pas** cette surface, puisque ces dialogues sont des fenêtres enfants distinctes qui couvrent entièrement leur bande.

**Vérifié empiriquement** : capture d'écran en direct de la bande Find/Filter sur l'instance qui tourne (`PrintWindow`, bande recadrée) — le fond derrière/entre les checkboxes et boutons (Excl/Highlight/Token/Track/Stop, X/Next/Previous) est une zone visible et uniforme, clairement distincte des zones edit (déjà sombres depuis la Phase 1) et du chrome du ReBar (§4). Sans traitement, cette zone resterait claire après le §4, créant des îlots clairs entre les boutons sombres.

### Traitement

`WM_ERASEBKGND` dans `CFilterBar` et `CFindDlg`, en réutilisant le brush déjà mis en cache par `RecreateThemeBrush()` (Phase 1 — `m_darkBrush`) : **aucune nouvelle allocation GDI**.

**`FilterBar.h`/`FindDlg.h`** :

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

Appliquer la même logique à `CFindDlg::OnEraseBkgnd`.

**Fallback `m_darkBrush == nullptr`** : ce n'est pas un fallback qui "évite toujours un rendu partiel" — si la création du brush a échoué plus tôt (Phase 1, `RecreateThemeBrush`), les Edit et Button de la même fenêtre peuvent déjà avoir reçu leur thème sombre pendant que le fond reste clair : le résultat est une interface **partiellement** thémée, pas une dégradation propre. Ce cas doit être détectable en build Debug (`ATLTRACE`/assertion sur l'échec de `CreateSolidBrush`, déjà remonté par `RecreateThemeBrush` en Phase 1) — il empêcherait de considérer la validation de cette phase comme concluante s'il se produisait réellement, pas seulement un défaut cosmétique à ignorer.

### Clipping des contrôles enfants — vérifié, pas supposé

`WM_ERASEBKGND` remplit la région de dessin fournie par Windows. Les zones occupées par les fenêtres enfants (Edit, boutons, checkboxes) ne sont exclues automatiquement de cette région que si la fenêtre parente possède le style `WS_CLIPCHILDREN` — sans ce style, le parent peut momentanément peindre derrière ses enfants (lesquels sont ensuite repeints par-dessus, fonctionnellement correct mais source possible de scintillement).

**Vérifié en direct sur l'instance qui tourne** (`GetWindowLong(hwnd, GWL_STYLE)`) : `CFilterBar` et `CFindDlg` ont toutes deux `WS_CLIPCHILDREN` actif au runtime (`style=0x5208004C`), bien que ce style ne figure pas explicitement dans le `STYLE` du template `.rc` — il est ajouté automatiquement par ATL/WTL à la création du dialogue. `OnEraseBkgnd` peut donc remplir tout `GetClientRect()` sans risque de peindre par-dessus les contrôles enfants. Ce point était vérifiable directement dans ce codebase — ce n'est pas une hypothèse laissée à l'implémenteur.

## 6. Flux de rafraîchissement — ordre révisé, repaint unique

Deux corrections par rapport à la révision 1 : (1) `ApplyRebarTheme()` (§4) doit être appelée explicitement — rien ne la déclenche automatiquement — et (2) un seul `RedrawWindow` global en fin de cycle, pas un `RedrawWindow` ciblé sur le ReBar suivi d'un second global (la révision 2 avait ce double repaint, superflu et source de scintillement supplémentaire).

Ordre dans `CMainFrame::OnThemeRefresh()` (Phase 1 §10, complété) :

1. `ThemeManager::ConsumeRefresh()` a déjà mis à jour `ThemeState`/`ThemePalette` et appelé `Colors::Refresh()` (Phase 1, inchangé).
2. Pour chaque vue, `FilterBar`, `FindDlg` : appel `RefreshThemeResources()` existant (Phase 1) — couvre Edit (Phase 1) et désormais les boutons (§3). Le nouveau `WM_ERASEBKGND` (§5) n'est pas appelé ici : il se déclenche naturellement lors de l'invalidation de l'étape 4.
3. **Nouveau** : `ApplyRebarTheme()` (§4) — applique l'état sans repeindre.
4. Une seule invalidation globale : `RedrawWindow(nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN)` — **ajout de `RDW_ERASE`** par rapport à la Phase 1, nécessaire maintenant que des fonds de fenêtres changent (ReBar, FilterBar, FindDlg) et pas seulement du texte/des brushes déjà gérés par `WM_CTLCOLOREDIT`.

## 7. Validation manuelle (remplace les tests automatisés)

Aucune nouvelle logique pure — uniquement du rendu Win32. Pas de nouveau cas Boost.Test. Méthode : échantillonnage pixel en direct (Phase 1, Task 8).

**Note de portée — DPI et versions Windows délibérément exclus de cette phase :** la Phase 1 (plus grosse, plus risquée : barre de titre DWM, ListView/Header/Edit, machine à états `ThemeManager`) n'a jamais été validée sur une matrice DPI/versions Windows — seulement du pixel-sampling pragmatique sur la machine de développement. Imposer cette exigence à la seule Phase 2, qui réutilise la même infrastructure sans changer aucun calcul de taille/position (uniquement des couleurs/flags de thème), créerait une incohérence de rigueur entre phases sans corréler à un risque nouveau introduit ici. Cette exclusion est une décision, pas un oubli — si le niveau d'exigence doit changer, ce doit être une politique globale du projet, pas une exigence ad hoc sur cette phase.

- **Ne pas échantillonner le centre géométrique** d'un bouton/checkbox (peut tomber sur le texte, le glyphe, le rectangle de focus ou une zone de survol). Échantillonner un point intérieur déterminé, à l'écart du texte/glyphe/bordure.
- **Ne pas échantillonner un pixel de bordure/gripper/séparateur/chevron et exiger `(30,30,30)`** — ces éléments décoratifs ne sont pas gouvernés par `RB_SETBKCOLOR` (§4). Échantillonner une zone de fond du ReBar réellement vide et uniforme, à l'écart de ces éléments.
- **Ne pas exiger `(30,30,30)` pour tout contrôle natif.** Cette valeur reste la référence uniquement pour les surfaces explicitement peintes avec `Colors::WindowBackground()` (LogView, Edit, fond du ReBar hors décoratif, fond FilterBar/FindDlg). Un bouton/checkbox thémé par styles visuels peut légitimement utiliser une nuance différente.

### Liste de vérification

**Fonds et légendes**
1. Forcer Dark → échantillonner une zone de fond du ReBar vide et uniforme (hors légende/bordure/gripper/chevron) → proche de `(30,30,30)`.
2. Forcer Dark → confirmer visuellement que les grippers/séparateurs/chevrons ne créent ni grande zone claire, ni contraste agressif, ni élément illisible (critère d'acceptation §4 — contrôle visuel, pas de pixel exact imposé).
3. Forcer Dark → confirmer que les légendes "Find: "/"Filter: " restent lisibles (texte clair sur fond sombre).
4. Forcer Dark → échantillonner une zone de fond libre entre deux boutons/checkboxes de FilterBar et FindDlg (le trou §5) → proche de `(30,30,30)`, plus de zone claire résiduelle.

**États interactifs des boutons/checkboxes** — testés séparément, pas résumés en un seul contrôle global :

5. Pour chaque `PUSHBUTTON`/`DEFPUSHBUTTON` (`IDC_QUICKFILTER_CLEAR`, `IDC_FIND_CLEAR`, `IDC_NEXT`, `IDC_PREVIOUS`) en mode Dark : état normal lisible, état survolé lisible, état pressé lisible, rectangle de focus clavier visible (Tab), activation à la souris fonctionnelle, activation au clavier (`Entrée` pour `IDC_NEXT`, `Espace`/`Entrée` pour les autres) fonctionnelle. Pour `IDC_NEXT` spécifiquement : la bordure de bouton par défaut (`DEFPUSHBUTTON`) reste visible et cohérente en mode sombre.
6. Pour chaque `AUTOCHECKBOX` (`IDC_QUICKFILTER_EXCL/HIGHLIGHT/TOKEN/TRACK/STOP`) en mode Dark : **état coché et état décoché testés séparément** (pas juste "coche distinguable") — les deux doivent être non ambigus, état survolé lisible, état pressé lisible, rectangle de focus clavier visible, activation par `Espace` fonctionnelle.
7. État désactivé : si un des boutons/checkboxes ci-dessus peut être désactivé dans le flux normal de l'appli, vérifier sa lisibilité en mode sombre ; sinon noter explicitement "non applicable — aucun état désactivé atteignable pour ces contrôles" plutôt que de laisser un vide.

**Contraste élevé**

8. `ThemeManager` fait déjà gagner le Contraste élevé sur toute préférence utilisateur (Phase 1, invariant non-négociable, testé : `Resolve_HighContrast_Wins_*`). `ApplyRebarTheme()` et `ApplyToControl(Button)` ne dupliquent aucune détection de Contraste élevé — ils lisent uniquement `ThemeManager::Get().IsDark()`, qui est déjà `false` sous Contraste élevé (le kind résolu est `ThemeKind::HighContrast`, jamais `Dark`). Validation : activer le Contraste élevé Windows pendant que l'app tourne, confirmer que le ReBar et les boutons restent au rendu système (pas de fond sombre forcé par-dessus les couleurs d'accessibilité choisies par l'utilisateur) — comportement attendu sans code additionnel, à confirmer empiriquement une fois l'implémentation faite.

**Réversibilité et ressources**

9. Dark → Light → Dark → Light : à chaque étape, le rendu Light doit être visuellement identique au rendu Light initial (pas de couleur sombre résiduelle sur le ReBar ou les fonds FilterBar/FindDlg).
10. Ressources GDI/USER (`GetGuiResources`) : démarrer l'appli, ~10 bascules Dark/Light pour stabiliser les ressources différées, relever une première mesure, puis 50 à 100 bascules supplémentaires, relever une seconde mesure → pas de croissance continue (une variation ponctuelle non-monotone n'est pas un défaut, une croissance à chaque cycle en est un).
11. Redimensionner la fenêtre pendant que Dark est actif (le ReBar recalcule ses bandes) → pas de flash blanc résiduel après stabilisation.

## 8. Fichiers affectés

- Modifier : `application/DebugViewpp/DarkModeCompatibility.cpp` (+`Button` au rôle, §3)
- Modifier : `application/DebugViewpp/FilterBar.h`/`.cpp` (boucle `ApplyToControl` sur 6 boutons §3 ; `OnEraseBkgnd` §5)
- Modifier : `application/DebugViewpp/FindDlg.h`/`.cpp` (boucle `ApplyToControl` sur 3 boutons §3 ; `OnEraseBkgnd` §5)
- Modifier : `application/DebugViewpp/MainFrame.h` (déclaration `ApplyRebarTheme()`)
- Modifier : `application/DebugViewpp/MainFrame.cpp` (implémentation `ApplyRebarTheme()`, appel dans `OnThemeRefresh()`, ajout `RDW_ERASE` au `RedrawWindow` global)

Aucun nouveau fichier. Aucun changement à `CMakeLists.txt` attendu (Phase 1 lie déjà `uxtheme`/`dwmapi`) — à confirmer par l'implémenteur en relisant `CMakeLists.txt` avant de clore la tâche, pas supposé a priori.

## 9. Limitations volontairement acceptées — Phase 2

- Rendu classique (non-thémé) des éléments décoratifs du ReBar (grippers/séparateurs/bordures/chevrons) en mode sombre — couleurs système classiques, pas garanties identiques à `Colors::WindowBackground()` (§4, compromis délibéré, sous réserve du critère d'acceptation §4/§7).
- Glyphe de coche `AUTOCHECKBOX` potentiellement non uniformément sombre selon la version Windows (§3, cosmétique).
- Échec de création de `m_darkBrush` (rare, épuisement GDI) peut produire une interface partiellement thémée sur `FilterBar`/`FindDlg` — détectable en build Debug, pas silencieusement toléré (§5).
- Menu (`CCommandBarCtrl`) et Toolbar (icônes) restent non thémés — Phase 3 séparée, non anticipée ici.
- Dialogs modaux (FilterDlg, SourcesDlg, RunDlg) restent non thémés — hors périmètre depuis la Phase 1.
- Validation DPI (100/150/200%) et multi-versions Windows explicitement hors périmètre de cette phase (§7) — décision de portée, pas un oubli.
