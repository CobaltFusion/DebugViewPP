# Thème sombre de toutes les boîtes de dialogue — design

Date : 2026-10-16. Statut : écrit, en attente de relecture. Remplace l'ordre proposé dans `TODO.md` (« Thème sombre : rendre toutes les boîtes de dialogue compatibles »), dont il reprend l'audit.

## Objectif

En thème sombre, plus aucune boîte de dialogue de DebugView++ ne s'affiche en clair : les dialogues de l'application, les boîtes système (fichiers, police, couleurs) et les messages. En thème clair et en contraste élevé, rien ne change visuellement.

Critère d'acceptation mesurable : pour chaque dialogue ouvert en thème sombre, moins de **15 %** de pixels clairs (luminance > 180, mesure de l'audit du 2026-10-15), plus un contrôle visuel de la capture.

## Constats

### Audit du 2026-10-15 (`TODO.md`)

Seuls `WhatsNewDlg`, `FindDlg`, `FilterBar` et `CIconSetNameDlg` sont compatibles. Tout le reste est entièrement clair (88 à 96 % de pixels clairs : About, History, Filter, RegEx, Run, Sources, Source, Police, boîtes de fichiers).

### Inventaire du code (2026-10-16)

- **Quatre copies divergentes de `OnButtonCustomDraw`** (`FilterBar.cpp`, `FindDlg.cpp`, `WhatsNewDlg.cpp`, `IconSetNameDlg.cpp`). Seule celle de `FindDlg` change la **face** du bouton à l'état désactivé ; aucune ne gère le bouton par défaut (`DEFPUSHBUTTON`), les cases à cocher ni les radios. Les couleurs de face (51, 65, 40, 35, 120) sont codées en dur dans chaque copie.
- **`WM_CTLCOLOR*`** : quatre implémentations différentes. **Fond clair** : `COLOR_WINDOW` (WhatsNew, Find, FilterBar) ou `COLOR_BTNFACE` (IconSetName).
- **Pas de rafraîchissement à chaud des dialogues.** `ThemeManager` n'a pas de registre de fenêtres ; `CMainFrame::OnThemeRefresh` ne rafraîchit en dur que les vues, `m_filterBar`, `m_findDlg`, la rebar, la barre d'état, la barre de commandes, la toolbar et les onglets. Un dialogue modal ouvert pendant un changement de thème ne suit pas.
- **`DarkModeCompatibility::ApplyToControl`** : les rôles `Edit`, `Button`, `ListView`, `Header`, `StatusBar` reçoivent `AllowDarkModeForWindow` puis `SetWindowTheme("DarkMode_Explorer")` ; `Toolbar` reçoit seulement `AllowDarkModeForWindow` ; `Tab`, `Rebar`, `Tooltip`, `Dialog`, `MainWindow` ne reçoivent rien. Le rôle `Tab` est ignoré parce que l'onglet principal est un `CDarkTabCtrl` qui se dessine lui-même ; le **`SysTabControl32` de `FilterDlg` n'est donc pas thémé**. Aucun rôle pour `COMBOBOX`, `SysIPAddress32`, `GROUPBOX`.
- **Les dialogues** : `AboutDlg` (icône, groupbox, deux `CHyperLink`), `HistoryDlg` (edit numérique, case à cocher), `RunDlg` (redimensionnable, `SHAutoComplete` sur `IDC_RUN`, ouvre un `CFileDialog`), `RenameProcessDlg` (`DoModal(nullptr)`, handler `IDC_TYPE` mort), `SourceDlg` (`COMBOBOX` + `SysIPAddress32`), `SourcesDlg` (`CPropertyGridCtrl`), `RegExDlg` (modeless, environ 60 statiques et 6 groupbox), `FilterDlg` (`SysTabControl32` + deux `CFilterPage`), `FilterPage` (`CPropertyGridCtrl`).
- **`CPropertyGridCtrl`** (`application/Libraries/PropertyGrid`) : couleurs figées sur `GetSysColor` à la construction, custom-draw propre, éditeurs in-place superclassés (`WTL_InplacePropertyEdit`, `Combo`, `List` en `WS_POPUP`, `Button`).
- **Sites système** : 10 `CFileDialog` (dont `CFileOptionDlg`, avec un hook et une case à cocher « Keep file open »), 1 `CFontDialog` (`OnViewFont`), 1 `ColorDialog` (dérive de `CColorDialogImpl`, ajoute une case « Auto » à un `RECT` codé en dur), 8 `MessageBox(`, plus `MessageBoxA/W` dans `CobaltFusion/fusionassert.cpp`.

### Sondage des boîtes système (2026-10-16, Windows 11 build 26200, apps en sombre)

Part de pixels clairs mesurée dans un processus jetable, sans puis avec `SetPreferredAppMode(ForceDark)` :

| Boîte | Sans opt-in | Avec ForceDark |
|---|---|---|
| Ouvrir / Enregistrer (`IFileDialog`) | 2–3 % | 2 % : **sombre d'office** |
| Police (`ChooseFont`) | 90 % | 91 % |
| Couleurs (`ChooseColor`) | 73 % | 73 % |
| `MessageBox` | 82 % | 81 % |

`CFileDialog` de WTL passe par `GetOpenFileName` avec un hook (`OFN_ENABLEHOOK`), donc par la boîte « ancienne génération », claire. Cela explique les 88 % de l'audit.

### Documentation et communauté

- Documentation Microsoft ([Support Dark and Light themes in Win32 apps](https://learn.microsoft.com/windows/apps/desktop/modernize/ui/apply-windows-themes)) : aucune API publique pour assombrir ces boîtes, seulement la barre de titre via `DWMWA_USE_IMMERSIVE_DARK_MODE`. Aucune page ne mentionne un support sombre de `MessageBox`, `ChooseFont` ou `ChooseColor`.
- `ChooseFont` et `ChooseColor` acceptent un hook (`CF_ENABLEHOOK`, `CC_ENABLEHOOK`) ; `MessageBox` n'en a pas.
- [Stack Overflow 77338300](https://stackoverflow.com/questions/77338300) : seule la variante moderne d'`OpenFileDialog` (`IFileDialog`) suit le thème sombre ; `ShowReadOnly` ou `ShowHelp` ramènent l'ancienne boîte.
- [Forum AutoIt](https://www.autoitscript.com/forum/topic/213785-custom-dark-mode-choosecolor-dialog-hook/) : un hook `ChooseColor` sombre qui fonctionne (barre de titre DWM, pinceau sombre dans `WM_INITDIALOG`).
- [darkmodelib](https://github.com/ozone10/win32-darkmodelib) (README : utilisée par Notepad++, 7-Zip, SumatraPDF, WinMerge) annonce le support des boîtes Couleurs, Police et Task dialog. [SFTRS/DarkTaskDialog](https://github.com/SFTRS/DarkTaskDialog) écrit que Windows 10 et 11 n'ont pas de mode sombre pour `TaskDialog`.
- Limites : seul le poste de développement (build 26200) a été mesuré ; le rendu sombre par hook de Police et de Couleurs, et le thème d'un `MessageBox` par hook borné, restent à vérifier (phases 0, 4 et 5).

## Décisions

| Sujet | Décision |
|---|---|
| Approche | **Noyau commun + mixin + hooks bornés** : un `DarkDialogCore` sans état, un mixin `CDarkDialogImpl<T>` pour les dialogues maison, des hooks `CF_`/`CC_ENABLEHOOK` pour Police et Couleurs, un `WH_CBT` borné à l'appel pour `MessageBox`, `IFileDialog` pour les fichiers. Rejetées : mixin seul avec `MessageBox` entièrement maison (plus de code d'interface), hook global `#32770` (fragile, effets de bord sur tout le processus). |
| Fichiers | Remplacer `CFileDialog` par `IFileOpenDialog` / `IFileSaveDialog` : sombre d'office, sans dessin maison. |
| Police, Couleurs | Hook qui applique le noyau ; repli sur un dialogue maison si le test montre qu'un hook ne suffit pas. |
| `MessageBox` | `DarkMessageBox::Show(owner, text, caption, flags)` ; repli sur une boîte maison si le thème du `MessageBox` système n'est pas propre. |
| Rafraîchissement à chaud | Registre de fenêtres dans `ThemeManager` ; `OnThemeRefresh` rediffuse. |
| Thème clair et contraste élevé | Identiques à aujourd'hui : en contraste élevé, aucun thème appliqué, les couleurs système prévalent. En clair, le fond d'un dialogue reste celui qu'il a aujourd'hui (voir « Compatibilité clair »). |
| Palette | Les couleurs de boutons passent dans `ThemePalette` (`ButtonFace`, `ButtonFaceHot`, `ButtonFacePressed`, `ButtonFaceDisabled`, `TextDisabled`) avec des accesseurs `Colors::`. |
| Langue | Messages et libellés en anglais, comme le reste de l'interface. |

## Composants

### `DarkDialogCore` (`application/DebugViewpp/DarkDialogCore.h/.cpp`)

Fonctions sans état par dialogue, utilisées par le mixin, par les hooks de boîtes système et par le `MessageBox` thémé.

- `void ApplyTree(HWND dlg)` : parcourt les enfants et applique, selon la classe de fenêtre (`GetClassName`) et le style :
  - `Edit` : rôle `Edit` ; pour un petit `EDITTEXT` à `WS_BORDER`, `SetWindowTheme("", "")` en sombre (sinon `DarkMode_Explorer` dessine une bordure quasi blanche, constat de `FindDlg`/`FilterBar`) ;
  - `Button` : bouton poussoir → peint par le noyau (custom draw) ; case à cocher, radio, groupbox → rôle `Button` natif, texte par `WM_CTLCOLORSTATIC`/`BTN` ;
  - `ComboBox`, `SysTabControl32`, `SysIPAddress32`, `SysListView32` : nouveaux rôles ou peinture dédiée selon le résultat du spike (phase 0).
- `bool EraseBackground(HWND, HDC)` : remplit avec le pinceau sombre ; en clair, laisse le système peindre (fond du dialogue d'origine).
- `LRESULT HandleCtlColor(UINT msg, HDC, HWND ctrl, bool& handled)` : texte `Colors::Text()` (ou `TextDisabled`), fond `Colors::ChromeBackground()`, pinceau du noyau.
- `LRESULT PaintPushButton(NMCUSTOMDRAW&)` : peinture complète au stade `CDDS_PREPAINT` : états normal, survol, appuyé, **désactivé** (face et texte), **par défaut** (bordure accentuée), focus. C'est l'unique implémentation, qui remplace les quatre copies.
- `void SetTitleBar(HWND)` : `Compat().SetTitleBarDark`.
- `DarkResources` : pinceaux (fond chrome, fond contenu) recréés par `Refresh()`, détruits proprement.

### `CDarkDialogImpl<T, TBase = CDialogImpl<T>>`

Mince mixin : sa map traite `WM_INITDIALOG` (titre, pinceau, `ApplyTree`, inscription au registre, puis laisse passer à la classe dérivée), `WM_ERASEBKGND`, `WM_CTLCOLOR*`, `NM_CUSTOMDRAW` des boutons, `WM_DESTROY` (désinscription) et le message de rafraîchissement. Les dialogues dérivent de lui et enchaînent par `CHAIN_MSG_MAP`. Point d'extension `OnThemeApplied()` appelé après chaque application (utilisé par les grilles et par `FindDlg`/`FilterBar` pour leurs cas particuliers, comme le pinceau d'erreur de regex).

### Registre de fenêtres dans `ThemeManager`

`RegisterThemeWindow(HWND)` / `UnregisterThemeWindow(HWND)`. `OnThemeRefresh` rediffuse un message privé aux fenêtres inscrites après avoir rafraîchi la frame. Aucune fenêtre n'est conservée si elle n'existe plus (`IsWindow`).

### Boîtes système

- **`FileDialogs.h`** : `OpenFileName(HWND, filtres, extension par défaut, nom initial, options)` et `SaveFileName(...)` sur `CShellFileOpenDialog`/`CShellFileSaveDialog`. Les filtres de `CFileDialog` (chaîne à zéros) sont convertis en `COMDLG_FILTERSPEC`. Les 10 sites sont migrés. La case « Keep file open » de `CFileOptionDlg` devient `IFileDialogCustomize::AddCheckButton`, lue via `GetCheckButtonState` après `Show`. `CoInitialize` est vérifié (l'application est STA via la boucle de messages).
- **`CDarkFontDialog`** : dérive de `CFontDialogImpl`, hook sur `WM_INITDIALOG` qui appelle `ApplyTree`, `SetTitleBar`, et traite `WM_CTLCOLOR*`/`NM_CUSTOMDRAW` pour la boîte.
- **`ColorDialog`** (`PropertyColorItem.h`) : même chaînage ; la case « Auto » est peinte par le noyau.
- **`DarkMessageBox::Show(HWND owner, const wchar_t* text, const wchar_t* caption, UINT flags)`** : installe un `SetWindowsHookEx(WH_CBT)` limité au thread, détecte la création de la boîte `#32770`, la sous-classe (`SetWindowSubclass`) pour appliquer le noyau (fond, texte, boutons, barre de titre), appelle `MessageBox`, puis retire hook et sous-classe. Hors thème sombre : `MessageBox` direct. En cas d'échec d'installation du hook : `MessageBox` direct. Les 8 sites `MessageBox(` passent par lui.

### `CPropertyGridCtrl`

La palette devient injectable (`SetColors` ou lecture de `Colors::` à chaque thème), pour les couleurs figées de `PropertyGrid.h`. `UpdateGridColors` de `FilterPage` est étendu. Les éditeurs in-place et les popups `WS_POPUP` reçoivent le même thème dans `OnThemeApplied()`.

## Compatibilité clair

Aujourd'hui les dialogues sans thème s'affichent avec le fond système (`COLOR_BTNFACE`). En thème clair, le noyau laisse le système peindre (`SetMsgHandled(FALSE)`), donc ces dialogues restent **pixel pour pixel** ce qu'ils sont. Les dialogues déjà compatibles (`WhatsNewDlg`, `FindDlg`, `FilterBar`) conservent leur fond clair actuel (`COLOR_WINDOW`) : le choix est un paramètre de la migration de chacun, pas du noyau.

## Phases

Chaque phase compile, se teste et se mesure.

0. **Spike** (code jetable, aucune API conservée) : sur une boîte d'essai, vérifier le rendu sombre d'un `SysTabControl32`, d'un `COMBOBOX` (`CBS_DROPDOWNLIST`), d'un `SysIPAddress32`, de cases à cocher et radios, d'un bouton par défaut, d'une groupbox ; essayer les classes de thème candidates (`DarkMode_Explorer`, `DarkMode_CFD`, `DarkMode_ItemsView`) et la peinture manuelle. Le résultat fixe les rôles ajoutés à `ApplyToControl`.
1. **Noyau + mixin + registre.** Migration de `WhatsNewDlg`, `FindDlg`, `FilterBar` (`CFilterBar`), `CIconSetNameDlg` ; suppression des quatre copies ; palette de boutons ; tests unitaires.
2. **Dialogues simples** : About (couleurs des `CHyperLink`), History, Run (avec `SHAutoComplete`), Rename process (parent explicite, handler mort retiré), Source (liste déroulante et IP), RegEx.
3. **Filter, FilterPage, Sources** : onglets (`SysTabControl32`), `CPropertyGridCtrl`.
4. **Fichiers, Police, Couleurs** : `FileDialogs.h` et les 10 sites, `CFileOptionDlg`, `CDarkFontDialog`, `ColorDialog`.
5. **`MessageBox`** : `DarkMessageBox` et les 8 sites ; repli maison si besoin.
6. **Clôture** : `utils/dark-dialog-audit.ps1` finalisé, entrée de changelog FR/EN, mise à jour du `TODO.md` (retrait de l'item ou restes), `CLAUDE.md` (section Dark theme).

Chaque phase met à jour la version selon la règle du projet au moment de livrer.

## Tests

- **Unitaires** (`DebugviewppTest`, sans UI) : table état du bouton → couleurs (normal, survol, appuyé, désactivé, par défaut) pour sombre et clair ; correspondance classe de fenêtre → rôle ; accesseurs de palette ; filtres de `FileDialogs` (conversion de la chaîne à zéros en `COMDLG_FILTERSPEC`, extension par défaut) ; registre de fenêtres (inscription, désinscription, fenêtre détruite ignorée).
- **Capture automatisée** : `utils/dark-dialog-audit.ps1` (PowerShell 7) ouvre chaque dialogue en thème sombre dans `Debugviewpp.exe` par messages `WM_COMMAND`, capture la fenêtre par `PrintWindow`, mesure la part de pixels clairs et enregistre l'image. La session de développement n'ayant pas d'écran capturable, la capture se fait par `PrintWindow` sur la fenêtre elle-même, comme l'audit du 15/10. Seuil : moins de 15 %.
- **Manuel** : basculer le thème (Auto/Dark/Light) pendant qu'un dialogue modal est ouvert ; contraste élevé ; thème clair inchangé ; un `MessageBox` par site ; `Police`, `Couleurs` et un enregistrement de fichier ; chaque dialogue redimensionnable après un changement de thème.

## Risques

1. **Rendu sombre de composants** (onglets, liste déroulante, IP, cases) : levé par la phase 0 ; sinon peinture manuelle, plus longue.
2. **`MessageBox` thémé par hook borné** : le plus fragile (sous-classement d'une boîte de `user32`, ordre de création des enfants, DPI). Repli : boîte maison.
3. **`IFileDialog` sombre sur d'autres versions de Windows** : mesuré seulement sur le build 26200. Sur une version où il serait clair, le dialogue reste fonctionnel mais clair (aucune régression par rapport à l'état actuel).
4. **`CPropertyGridCtrl`** : couleurs et éditeurs figés ; la phase 3 est la plus longue.
5. **Régressions en thème clair** : contrôlées par la règle « le système peint », les tests de capture en clair et la comparaison avant/après.
6. **API privées** (`SetPreferredAppMode`, `AllowDarkModeForWindow`) : déjà utilisées et protégées par `DarkModeCompatibility` (capacités selon le build) ; aucune nouvelle API privée n'est ajoutée sans passer par cette classe.

## Hors périmètre

- `fusionassert` (`MessageBoxA/W` des assertions internes, propriétaire nul).
- Fenêtre d'autocomplétion de `SHAutoComplete` (popup de l'OS).
- Menus contextuels (`TrackPopupMenu` de `MainFrame` et `LogView`) et ballon d'aide (`m_floatTip`) : à auditer dans une seconde passe.
- Adopter `darkmodelib` (dépendance tierce, API privées et hooks IAT) : écarté.
- Hook global de toutes les fenêtres `#32770` : écarté.

## Questions ouvertes

Aucune à ce stade ; les incertitudes de rendu sont des tâches de la phase 0, pas des questions.
