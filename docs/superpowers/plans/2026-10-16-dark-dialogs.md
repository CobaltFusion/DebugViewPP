# Thème sombre des boîtes de dialogue — plan d'implémentation

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal :** En thème sombre, plus aucune boîte de dialogue (maison, système, messages) ne s'affiche en clair ; thème clair et contraste élevé inchangés.

**Architecture :** Un noyau sans état `DarkDialogCore` (peinture des boutons, `WM_CTLCOLOR*`, fond, barre de titre, `ApplyTree`) remplace les quatre copies de `OnButtonCustomDraw`. Un mixin `CDarkDialogImpl<T>` le branche sur les dialogues maison et s'inscrit dans un registre de `ThemeManager` pour suivre les changements de thème à chaud. Les boîtes système passent par `IFileDialog` (fichiers), des hooks `CF_/CC_ENABLEHOOK` (police, couleurs) et un `WH_CBT` borné (`DarkMessageBox`).

**Tech Stack :** C++17, WTL/ATL, MSVC (VS 2026), Boost.Test (`DebugviewppTest`), PowerShell 7 (`utils/dark-dialog-audit.ps1`).

**Spec :** `docs/superpowers/specs/2026-10-16-dark-dialogs-design.md`

## Global Constraints

- Critère d'acceptation : moins de **15 %** de pixels clairs (luminance > 180) par dialogue ouvert en thème sombre, plus contrôle visuel de la capture.
- Thème clair : le système peint (`SetMsgHandled(FALSE)`), rendu pixel pour pixel identique ; contraste élevé : aucun thème appliqué.
- Les dialogues déjà compatibles (`WhatsNewDlg`, `FindDlg`, `CFilterBar`) gardent leur fond clair actuel `COLOR_WINDOW` ; `CIconSetNameDlg` garde `COLOR_BTNFACE` (le fond clair est un paramètre de chaque dialogue, pas du noyau).
- Aucune nouvelle API privée hors de `DarkModeCompatibility` (`SetPreferredAppMode`, `AllowDarkModeForWindow`).
- Messages et libellés en anglais ; code dans `namespace fusion::debugviewpp` ; clang-format du projet (`utils/apply-clang-format.py`), Allman, 4 espaces.
- Palette : `ButtonFace`, `ButtonFaceHot`, `ButtonFacePressed`, `ButtonFaceDisabled`, `TextDisabled` dans `ThemePalette` avec accesseurs `Colors::`.
- Hors périmètre : `fusionassert`, popup `SHAutoComplete`, menus contextuels, `m_floatTip`, `darkmodelib`, hook global `#32770`.
- Chaque tâche compile, passe `bin\Release\DebugviewppTest.exe`, puis est commitée via le skill `git-commit`. La version est mise à jour selon la règle du projet à la livraison de chaque phase.

## Review Focus

- Dialogue modal ouvert pendant un changement de thème (Auto/Dark/Light) : doit suivre sans redémarrage ni fuite de HWND/HBRUSH → test du registre (fenêtre détruite ignorée) + manuel Task 4.
- Contraste élevé : aucun pinceau sombre ni couleur de la palette ne doit s'appliquer → test `ButtonColors` en `HighContrast` = couleurs système.
- Bouton par défaut (`DEFPUSHBUTTON`) et bouton désactivé : visibles et distincts en sombre → table de couleurs testée par état.
- Filtres de fichiers avec chaîne à zéros vide, sans double zéro final ou avec plusieurs extensions (`*.zip;*.7z`) : pas de crash, pas d'entrée vide → tests de `ParseFilterString`.
- `MessageBox` avec hook indisponible, sans owner ou fermé pendant le hook : retombe sur `MessageBox` direct, hook et sous-classe toujours retirés → test manuel Task 11 + garde RAII.

---

## Phase 0 — Spike

### Task 1 : Spike des contrôles natifs (code jetable)

**Files :**
- Create (non commité) : `%TEMP%\dvpp-darkprobe\spike.ps1` ou une boîte d'essai dans un projet jetable ; seul le **résultat** est conservé, dans `docs/superpowers/specs/2026-10-16-dark-dialogs-spike.md`.

**Interfaces :**
- Produces : un tableau « contrôle → recette sombre retenue » (classe de thème `DarkMode_Explorer` / `DarkMode_CFD` / `DarkMode_ItemsView` / `SetWindowTheme("","")` / peinture manuelle) pour `SysTabControl32`, `COMBOBOX` (`CBS_DROPDOWNLIST`), `SysIPAddress32`, case à cocher, radio, `DEFPUSHBUTTON`, groupbox. Task 6 et Task 8 l'utilisent pour étendre `ApplyToControl`.

- [ ] **Step 1 :** Créer une boîte d'essai contenant un exemplaire de chacun des sept contrôles, fond sombre `Colors::ChromeBackground()`, `AllowDarkModeForWindow` + `SetTitleBarDark` appliqués.
- [ ] **Step 2 :** Pour chaque contrôle, essayer les trois classes de thème puis `SetWindowTheme("","")`, capturer par `PrintWindow`, mesurer la part de pixels clairs (luminance > 180).
- [ ] **Step 3 :** Écrire `2026-10-16-dark-dialogs-spike.md` : une ligne par contrôle (recette retenue, pixels clairs mesurés, ou « peinture manuelle requise »). Un contrôle dont aucune recette ne passe sous 15 % est marqué « manuel » et devient une sous-tâche de Task 8.
- [ ] **Step 4 :** Commit du seul fichier de résultat.

---

## Phase 1 — Noyau, mixin, registre

### Task 2 : Couleurs de boutons dans la palette (pur, testé)

**Files :**
- Modify : `application/include/DebugViewppLib/ThemePalette.h`, `application/DebugViewppLib/ThemePalette.cpp:35-51`, `application/include/DebugViewppLib/Colors.h`, `application/DebugViewppLib/Colors.cpp`
- Create : `application/include/DebugViewppLib/ButtonColors.h`, `application/DebugViewppLib/ButtonColors.cpp` (ajouter à `DebugViewppLib/CMakeLists.txt`)
- Test : `application/DebugViewppTest/DebugView++Test.cpp`

**Interfaces :**
- Produces : champs `ThemePalette::buttonFace`, `buttonFaceHot`, `buttonFacePressed`, `buttonFaceDisabled`, `textDisabled` (`COLORREF`) ; accesseurs `Colors::ButtonFace()`, `ButtonFaceHot()`, `ButtonFacePressed()`, `ButtonFaceDisabled()`, `TextDisabled()`.
- Produces : `enum class ButtonState { Normal, Hot, Pressed, Disabled }` ; `struct ButtonColors { COLORREF face; COLORREF text; COLORREF border; }` ; `ButtonColors GetButtonColors(const ThemePalette&, ButtonState, bool isDefault)`. Pour `isDefault`, `border = selectionBackground` ; sinon `separator`.

- [ ] **Step 1 : tests en échec** (`BOOST_AUTO_TEST_CASE`), avec `BuildThemePalette(ThemeKind::Dark, SystemColors{})` :
  - `ButtonColors_Dark_FaceByState` : `Normal`→`RGB(51,51,51)`, `Hot`→`RGB(65,65,65)`, `Pressed`→`RGB(40,40,40)`, `Disabled`→`RGB(35,35,35)` (valeurs des copies actuelles).
  - `ButtonColors_Dark_DisabledText` : texte `RGB(120,120,120)`, texte normal = `p.text`.
  - `ButtonColors_Dark_DefaultBorderIsAccent` : `GetButtonColors(p, Normal, true).border == p.selectionBackground` et `!= GetButtonColors(p, Normal, false).border`.
  - `ButtonColors_HighContrast_UsesSystemColors` : avec `SystemColors` aux valeurs non défaut (`buttonFace=RGB(1,2,3)`, `buttonText=RGB(4,5,6)`, `grayText=RGB(7,8,9)`), `Normal` → face `RGB(1,2,3)`, texte `RGB(4,5,6)` ; `Disabled` → texte `RGB(7,8,9)`.
  - `ButtonColors_Light_UsesSystemButtonFace` : idem en `Light`, face `Normal` = `buttonFace`.
- [ ] **Step 2 :** Build + lancer `DebugviewppTest.exe --run_test=ButtonColors*` → échec de compilation (symboles absents).
- [ ] **Step 3 :** Ajouter les cinq champs à `ThemePalette` et les renseigner dans `BuildThemePalette` (sombre : valeurs ci-dessus ; clair et contraste élevé : dérivés de `SystemColors` — `buttonFace`, `buttonFace` éclairci/assombri ou égal pour hot/pressed, `grayText`), implémenter `GetButtonColors` et les accesseurs `Colors::`.
- [ ] **Step 4 :** Build + tests → tous PASS (y compris les tests de palette existants).
- [ ] **Step 5 :** Commit `feat(theme): add button colors to ThemePalette`.

### Task 3 : Registre de fenêtres thème (pur, testé)

**Files :**
- Create : `application/DebugViewpp/ThemeWindowRegistry.h` (header seul)
- Modify : `application/DebugViewpp/ThemeManager.h/.cpp`
- Test : `application/DebugViewppTest/DebugView++Test.cpp`

**Interfaces :**
- Produces : `class ThemeWindowRegistry { public: using IsAliveFn = bool(*)(HWND); explicit ThemeWindowRegistry(IsAliveFn = &DefaultIsAlive); void Add(HWND); void Remove(HWND); std::vector<HWND> Snapshot(); size_t Size() const; }`. `Snapshot()` purge les fenêtres mortes (selon `IsAliveFn`) avant de retourner ; `Add` d'un doublon est sans effet.
- Produces : `ThemeManager::RegisterThemeWindow(HWND)`, `UnregisterThemeWindow(HWND)` ; `ThemeManager::BroadcastThemeRefresh()` poste `WM_APP_THEME_REFRESH_DIALOG` (nouvelle constante dans `ThemeMessages.h`, `WM_APP + 3`) à chaque fenêtre de `Snapshot()`.

- [ ] **Step 1 : tests en échec** avec un `IsAliveFn` de test (ensemble statique de HWND « vivants », HWND fabriqués par `reinterpret_cast<HWND>(n)`) :
  - `ThemeWindowRegistry_AddRemove` : Add(1), Add(2) → `Size()==2` ; Remove(1) → `Size()==1`.
  - `ThemeWindowRegistry_DuplicateAddIgnored` : Add(1) deux fois → `Size()==1`.
  - `ThemeWindowRegistry_DeadWindowPurgedOnSnapshot` : Add(1), Add(2), marquer 2 mort → `Snapshot()` == `{1}` et `Size()==1`.
  - `ThemeWindowRegistry_RemoveUnknownIsNoop` : Remove(9) sur registre vide, pas d'exception.
- [ ] **Step 2 :** Build + `--run_test=ThemeWindowRegistry*` → échec.
- [ ] **Step 3 :** Implémenter le header ; `DefaultIsAlive` = `::IsWindow`. Ajouter un membre `ThemeWindowRegistry m_windows` à `ThemeManager` et les trois méthodes.
- [ ] **Step 4 :** Tests → PASS.
- [ ] **Step 5 :** Dans `CMainFrame::OnThemeRefresh` (`MainFrame.cpp:~2129`), appeler `ThemeManager::Get().BroadcastThemeRefresh()` après le rafraîchissement de la frame.
- [ ] **Step 6 :** Commit `feat(theme): add theme window registry`.

### Task 4 : `DarkDialogCore` et `CDarkDialogImpl`

**Files :**
- Create : `application/DebugViewpp/DarkDialogCore.h/.cpp`, `application/DebugViewpp/DarkDialog.h` (mixin) ; ajouter `DarkDialogCore.cpp` à `DebugViewpp/CMakeLists.txt`
- Modify : `application/DebugViewpp/DarkModeCompatibility.h/.cpp` (rôles ajoutés selon Task 1)
- Test : `application/DebugViewppTest/DebugView++Test.cpp` (seulement la partie pure : classe de fenêtre → rôle)

**Interfaces :**
- Consumes : `GetButtonColors`, `ButtonState` (Task 2) ; `ThemeManager::RegisterThemeWindow/UnregisterThemeWindow`, `WM_APP_THEME_REFRESH_DIALOG` (Task 3).
- Produces (namespace `DarkDialogCore`) :
  - `enum class ControlKind { Edit, PushButton, CheckOrRadio, GroupBox, ComboBox, Tab, IpAddress, ListView, Other }` ; `ControlKind ClassifyControl(const wchar_t* className, DWORD style)` (pur : `BS_PUSHBUTTON`/`BS_DEFPUSHBUTTON` → `PushButton`, `BS_AUTOCHECKBOX`/`BS_CHECKBOX`/`BS_RADIOBUTTON`/`BS_AUTORADIOBUTTON` → `CheckOrRadio`, `BS_GROUPBOX` → `GroupBox` ; classes `Edit`, `ComboBox`, `SysTabControl32`, `SysIPAddress32`, `SysListView32`, comparaison insensible à la casse).
  - `void ApplyTree(HWND dlg)` ; `bool EraseBackground(HWND, HDC, COLORREF lightFallbackSysColorIndex)` (retourne false en clair → le système peint) ; `LRESULT HandleCtlColor(UINT msg, HDC, HWND ctrl, bool& handled)` ; `LRESULT PaintPushButton(NMCUSTOMDRAW&, bool isDefault)` (stade `CDDS_PREPAINT`, retourne `CDRF_SKIPDEFAULT`, `CDRF_DODEFAULT` hors sombre) ; `void SetTitleBar(HWND)` ; `HBRUSH ChromeBrush()`, `HBRUSH ContentBrush()` ; `void RefreshResources()` (recrée les pinceaux, appelé à chaque refresh de thème).
- Produces : `template <class T, class TBase = CDialogImpl<T>> class CDarkDialogImpl : public TBase` avec `BEGIN_MSG_MAP` traitant `WM_INITDIALOG` (titre, `ApplyTree`, `RegisterThemeWindow`, puis `SetMsgHandled(FALSE)`), `WM_ERASEBKGND`, `WM_CTLCOLOR{DLG,STATIC,EDIT,LISTBOX,BTN}`, `NM_CUSTOMDRAW` des boutons, `WM_DESTROY` (désinscription), `WM_APP_THEME_REFRESH_DIALOG` ; point d'extension `virtual void OnThemeApplied() {}` ; membre protégé `void SetLightBackground(int sysColorIndex)` (défaut `COLOR_BTNFACE`).

- [ ] **Step 1 : tests en échec** : `ClassifyControl_ByClassAndStyle` — `(L"Button", BS_DEFPUSHBUTTON)`→`PushButton`, `(L"BUTTON", BS_AUTOCHECKBOX)`→`CheckOrRadio`, `(L"Button", BS_GROUPBOX)`→`GroupBox`, `(L"SysTabControl32", 0)`→`Tab`, `(L"Static", 0)`→`Other`.
- [ ] **Step 2 :** Build + `--run_test=ClassifyControl*` → échec. (`DarkDialogCore.cpp` n'est pas lié aux tests : exposer `ClassifyControl` dans `DarkDialogClassify.h/.cpp` séparé, ajouté à `DebugviewppTest/CMakeLists.txt` comme `ThemeState.cpp`.)
- [ ] **Step 3 :** Implémenter `ClassifyControl`, puis le reste du noyau. `PaintPushButton` reprend le dessin de `CFindDlg::OnButtonCustomDraw` (fond, rectangle `border`, texte centré, `DrawFocusRect` déflaté de 3 px si `CDIS_FOCUS`) mais avec `GetButtonColors` ; `isDefault` dessine la bordure en accent. `ApplyTree` : `Edit` → rôle `Edit` (petit `EDITTEXT` à `WS_BORDER` → `SetWindowTheme(h, L"", L"")`) ; `CheckOrRadio`/`GroupBox` → rôle `Button` natif ; autres contrôles selon le tableau de Task 1 (étendre `NativeControlRole` et `ApplyToControl` si besoin, `Tab` inclus pour le `SysTabControl32` des dialogues — pas pour le `CDarkTabCtrl` principal).
- [ ] **Step 4 :** Build complet + tests → PASS ; build Release de `Debugviewpp.exe` sans warning nouveau.
- [ ] **Step 5 :** Commit `feat(theme): add DarkDialogCore and CDarkDialogImpl`.

### Task 5 : Migration des quatre dialogues compatibles

**Files :**
- Modify : `WhatsNewDlg.h/.cpp:327`, `FindDlg.h/.cpp:134`, `IconSetNameDlg.h/.cpp:134`, `FilterBar.h/.cpp:276`

**Interfaces :**
- Consumes : `CDarkDialogImpl<T>`, `SetLightBackground`, `OnThemeApplied` (Task 4).

- [ ] **Step 1 :** Pour chaque dialogue : dériver de `CDarkDialogImpl<T>`, ajouter `CHAIN_MSG_MAP`, appeler `SetLightBackground(COLOR_WINDOW)` (`IconSetNameDlg` : `COLOR_BTNFACE`), supprimer `OnButtonCustomDraw`, `OnEraseBkgnd`, `m_darkBrush`/`RecreateThemeBrush` devenus inutiles.
- [ ] **Step 2 :** Conserver les cas particuliers dans `OnThemeApplied()` : pinceau d'erreur de regex de `FindDlg` et `FilterBar`, `SetWindowTheme("","")` des cases de `FilterBar` (constat `FilterBar.cpp:95-100`), `m_floatTip` non touché.
- [ ] **Step 3 :** Build + tests ; lancer `Debugviewpp.exe`, ouvrir chacun des quatre en Dark/Light : rendu identique à avant, bouton désactivé de `FindDlg` inchangé. Basculer le thème avec le dialogue ouvert : il suit.
- [ ] **Step 4 :** Commit `refactor(theme): migrate compatible dialogs to CDarkDialogImpl`.

---

## Phase 2 — Dialogues simples

### Task 6 : About, History, Run, Rename process, Source, RegEx

**Files :**
- Modify : `AboutDlg`, `HistoryDlg`, `RunDlg`, `RenameProcessDlg`, `SourceDlg`, `RegExDlg` (`.h/.cpp`)

**Interfaces :**
- Consumes : `CDarkDialogImpl<T>` (Task 4), recettes de Task 1.

- [ ] **Step 1 :** Dériver chacun de `CDarkDialogImpl<T>` (`RegExDlg` modeless : l'inscription au registre se fait dans `WM_INITDIALOG`, la désinscription dans `WM_DESTROY`, donc rien de spécial).
- [ ] **Step 2 :** `AboutDlg` : couleurs des deux `CHyperLink` lues dans `OnThemeApplied()` (`SetColors` avec `Colors::SelectionBackground()` pour le lien, `Colors::Text()` pour visité) ; `RenameProcessDlg` : parent explicite à la place de `DoModal(nullptr)`, retirer le handler mort `IDC_TYPE` ; `RunDlg` : l'autocomplétion `SHAutoComplete` reste claire (hors périmètre), le `CFileDialog` sera migré en Task 10.
- [ ] **Step 3 :** `SourceDlg` : appliquer `COMBOBOX` et `SysIPAddress32` d'après Task 1 (peinture manuelle en `OnThemeApplied()` si requis).
- [ ] **Step 4 :** Build + tests ; `utils/dark-dialog-audit.ps1` (créé en Task 13) n'existe pas encore : mesurer ces six dialogues avec le script de sondage de `%TEMP%\dvpp-darkprobe\probe.ps1`, attendre < 15 %.
- [ ] **Step 5 :** Contrôle manuel clair/sombre/contraste élevé, redimensionnement de `RunDlg` après un changement de thème.
- [ ] **Step 6 :** Commit `feat(theme): dark theme for About, History, Run, Rename, Source and RegEx dialogs`.

---

## Phase 3 — Filter, FilterPage, Sources

### Task 7 : Palette injectable de `CPropertyGridCtrl`

**Files :**
- Modify : `application/Libraries/PropertyGrid/include/PropertyGrid.h:941-948` (+ éditeurs in-place `WTL_InplacePropertyEdit`, `Combo`, `List`, `Button`)
- Modify : `FilterPage.cpp` (`UpdateGridColors`)
- Test : manuel (la bibliothèque n'est pas liée aux tests)

**Interfaces :**
- Produces : `void CPropertyGridCtrl::SetColors(const PropertyGridColors&)` avec `struct PropertyGridColors { COLORREF background, text, selectionBackground, selectionText, category, separator, disabledText; }` ; les anciennes valeurs `GetSysColor` restent le défaut (thème clair inchangé).

- [ ] **Step 1 :** Remplacer les couleurs figées par des membres initialisés avec les valeurs `GetSysColor` actuelles ; `SetColors` les remplace puis invalide.
- [ ] **Step 2 :** Les éditeurs in-place et popups `WS_POPUP` reçoivent texte/fond depuis ces membres (pinceau recréé dans `SetColors`).
- [ ] **Step 3 :** Étendre `UpdateGridColors` de `FilterPage` pour appeler `SetColors` avec les valeurs `Colors::` ; appel dans `OnThemeApplied()`.
- [ ] **Step 4 :** Build ; grille en clair identique à avant (comparaison de captures), en sombre lisible.
- [ ] **Step 5 :** Commit `feat(propertygrid): injectable color palette`.

### Task 8 : `FilterDlg`, `FilterPage`, `SourcesDlg`

**Files :**
- Modify : `FilterDlg.h/.cpp`, `FilterPage.h/.cpp`, `SourcesDlg.h/.cpp`

**Interfaces :**
- Consumes : `CDarkDialogImpl<T>`, `CPropertyGridCtrl::SetColors` (Task 7), rôle `Tab` (Task 4).

- [ ] **Step 1 :** `CFilterDlg` dérive du mixin ; son `SysTabControl32` reçoit le thème (recette Task 1) ; `CFilterPage` (créée avec `m_tabCtrl` en parent) applique `ApplyTree` sur elle-même et propage le refresh depuis `CFilterDlg::OnThemeApplied()` — pas d'inscription directe au registre pour les pages.
- [ ] **Step 2 :** `CSourcesDlg` dérive du mixin, `OnThemeApplied()` met à jour sa grille.
- [ ] **Step 3 :** Build + tests ; mesure < 15 % de Filter (chaque onglet), Sources ; bascule de thème avec Filter ouvert.
- [ ] **Step 4 :** Commit `feat(theme): dark theme for Filter and Sources dialogs`.

---

## Phase 4 — Fichiers, police, couleurs

### Task 9 : `FileDialogs.h` (conversion des filtres, testée)

**Files :**
- Create : `application/DebugViewpp/FileDialogs.h`, `application/DebugViewpp/FileDialogFilter.h/.cpp` (partie pure ; ajouter le `.cpp` à `DebugviewppTest/CMakeLists.txt` et à `DebugViewpp/CMakeLists.txt`)
- Test : `application/DebugViewppTest/DebugView++Test.cpp`

**Interfaces :**
- Produces : `struct FilterEntry { std::wstring name; std::wstring pattern; }` ; `std::vector<FilterEntry> ParseFilterString(const wchar_t* zeroSeparated)` (paires nom/motif séparées par `\0`, terminées par `\0\0` ; entrée orpheline ignorée).
- Produces : `std::wstring OpenFileName(HWND owner, const wchar_t* filter, const wchar_t* defExt, const wchar_t* initialName)` et `std::wstring SaveFileName(...)` (mêmes paramètres ; chaîne vide si annulé), basés sur `CShellFileOpenDialog`/`CShellFileSaveDialog` ; `OpenFileName` / `SaveFileName` ont un paramètre `DWORD fosFlags` optionnel (défaut `FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST` en ouverture, `FOS_OVERWRITEPROMPT` en enregistrement).

- [ ] **Step 1 : tests en échec** :
  - `ParseFilterString_TwoEntries` : `L"Icon set archives (*.zip;*.7z)\0*.zip;*.7z\0All\0*.*\0"` → 2 entrées, `[0].pattern == L"*.zip;*.7z"`.
  - `ParseFilterString_Null_Empty` : `nullptr` et `L"\0"` → vecteur vide.
  - `ParseFilterString_OrphanName_Ignored` : `L"Name only\0"` → vecteur vide.
- [ ] **Step 2 :** Build + `--run_test=ParseFilterString*` → échec.
- [ ] **Step 3 :** Implémenter `ParseFilterString`, puis `OpenFileName`/`SaveFileName` : `COMDLG_FILTERSPEC` construit depuis `FilterEntry` (les `std::wstring` restent vivants pendant `Show`), `SetDefaultExtension` sans le point initial, `SetFileName`, retour via `GetResult` + `SIGDN_FILESYSPATH`. `CoInitializeEx` non appelé ici (STA de la boucle de messages).
- [ ] **Step 4 :** Tests → PASS.
- [ ] **Step 5 :** Commit `feat(dialogs): IFileDialog wrappers with filter parsing`.

### Task 10 : Migration des 10 sites `CFileDialog` et `CFileOptionDlg`

**Files :**
- Modify : `MainFrame.cpp` (lignes ~1286, 1809, 1823, 1836, 1849, 1861), `FilterDlg.cpp` (~210, ~243), `RunDlg.cpp:49`, `FileOptionDlg.h/.cpp`

**Interfaces :**
- Consumes : `OpenFileName`, `SaveFileName` (Task 9).
- Produces : `struct FileOptionResult { std::wstring path; bool keepOpen = false; }` ; `FileOptionResult OpenFileWithKeepOpen(HWND owner, const wchar_t* filter, ...)` remplaçant `CFileOptionDlg` : case « Keep file open » via `IFileDialogCustomize::AddCheckButton`, lue par `GetCheckButtonState` après `Show`.

- [ ] **Step 1 :** Remplacer chaque `CFileDialog dlg(...)` par l'appel équivalent (mêmes filtres, extensions par défaut, noms initiaux, options : `OFN_OVERWRITEPROMPT`→`FOS_OVERWRITEPROMPT`, `OFN_FILEMUSTEXIST`→`FOS_FILEMUSTEXIST`, `OFN_HIDEREADONLY` : supprimé, sans équivalent nécessaire).
- [ ] **Step 2 :** Supprimer `CFileOptionDlg` ; ses appelants utilisent `OpenFileWithKeepOpen`. Corriger le `DoModal(nullptr)` : l'owner est passé.
- [ ] **Step 3 :** Build + tests ; manuel : ouvrir, enregistrer log, vue, sélection, charger/enregistrer configuration, import d'archive ZIP, parcourir de `RunDlg`, enregistrer/charger un filtre, « Keep file open » — chaque boîte est sombre (< 15 %), annuler ne modifie rien.
- [ ] **Step 4 :** Commit `feat(dialogs): replace CFileDialog with IFileDialog`.

### Task 11 : `CDarkFontDialog` et `ColorDialog`

**Files :**
- Create : `application/DebugViewpp/DarkFontDialog.h`
- Modify : `MainFrame.cpp:2660` (`OnViewFont`), `PropertyColorItem.h` (`ColorDialog`)

**Interfaces :**
- Consumes : `DarkDialogCore::ApplyTree`, `SetTitleBar`, `HandleCtlColor`, `PaintPushButton`, `RefreshResources`.
- Produces : `class CDarkFontDialog : public CFontDialogImpl<CDarkFontDialog>` (même constructeur que `CFontDialog` : `(LPLOGFONT, DWORD flags)`, ajoute `CF_ENABLEHOOK`) ; message map : `WM_INITDIALOG`, `WM_CTLCOLOR*`, `NM_CUSTOMDRAW`, `CHAIN_MSG_MAP`.

- [ ] **Step 1 :** Implémenter `CDarkFontDialog` et l'utiliser dans `OnViewFont`.
- [ ] **Step 2 :** `ColorDialog` : même chaînage (`CC_ENABLEHOOK`), la case « Auto » (RECT codé en dur) est peinte par le noyau.
- [ ] **Step 3 :** Mesurer police et couleurs en sombre. Si un hook ne suffit pas (> 15 % de pixels clairs sur `ChooseFont`/`ChooseColor`), marquer le résultat dans le spike et remplacer par un dialogue maison (nouvelle tâche, après accord de l'utilisateur).
- [ ] **Step 4 :** Manuel : choisir une police, une couleur, annuler ; clair et contraste élevé inchangés.
- [ ] **Step 5 :** Commit `feat(theme): dark theme for font and color dialogs`.

---

## Phase 5 — MessageBox

### Task 12 : `DarkMessageBox` et les 8 sites

**Files :**
- Create : `application/DebugViewpp/DarkMessageBox.h/.cpp`
- Modify : `FilterDlg.cpp:339`, `MainFrame.cpp` (~1265, 1332, 1347, 1369, 2259, 2275, 2301)

**Interfaces :**
- Consumes : `DarkDialogCore` (Task 4), `ThemeManager::IsDark()`.
- Produces : `int DarkMessageBox::Show(HWND owner, const wchar_t* text, const wchar_t* caption, UINT flags)` ; garde RAII interne `ScopedCbtHook` (`SetWindowsHookExW(WH_CBT, ..., GetCurrentThreadId())`, `UnhookWindowsHookEx` au destructeur) et sous-classe via `SetWindowSubclass`/`RemoveWindowSubclass` sur la boîte `#32770` à `HCBT_CREATEWND`/`HCBT_ACTIVATE` ; hors sombre ou `SetWindowsHookEx` en échec : `::MessageBoxW` direct.

- [ ] **Step 1 :** Implémenter ; la sous-classe applique `SetTitleBar`, fond `ChromeBrush`, `WM_CTLCOLORSTATIC`/`BTN`, `ApplyTree` des boutons ; retirée à `WM_NCDESTROY`.
- [ ] **Step 2 :** Remplacer les 8 appels `MessageBox(` par `DarkMessageBox::Show(*this, ...)` (même texte, légende, drapeaux).
- [ ] **Step 3 :** Mesurer un `MessageBox` en sombre (< 15 %). Sinon : repli par boîte maison via `CDarkDialogImpl` (nouvelle tâche, accord préalable).
- [ ] **Step 4 :** Manuel : un message par site ; owner fermé avant retour, DPI 150 %, clair inchangé, contraste élevé inchangé ; vérifier qu'aucun hook ne reste installé après fermeture (message suivant normal).
- [ ] **Step 5 :** Commit `feat(theme): dark MessageBox via bounded CBT hook`.

---

## Phase 6 — Clôture

### Task 13 : Audit automatisé, documentation, TODO

**Files :**
- Create : `utils/dark-dialog-audit.ps1`
- Modify : `CHANGELOG.md` (entrées FR/EN), `TODO.md`, `CLAUDE.md` (section Dark theme), version selon la règle du projet

**Interfaces :**
- Produces : `utils/dark-dialog-audit.ps1 -Exe <chemin> -OutDir <dossier> [-Threshold 15]` (PowerShell 7) : lance `Debugviewpp.exe` en thème sombre, ouvre chaque dialogue par `WM_COMMAND`, capture par `PrintWindow`, écrit un PNG par dialogue et un résumé « nom — % clair — OK/ÉCHEC » ; code de sortie 1 si un dialogue dépasse `-Threshold`.

- [ ] **Step 1 :** Écrire le script (validation `blinter-validation` / PSScriptAnalyzer exigée par le projet pour les `.ps1`).
- [ ] **Step 2 :** Exécuter : tous les dialogues listés dans le spec < 15 %, joindre le résumé au commit.
- [ ] **Step 3 :** Changelog FR/EN, retrait de l'item dans `TODO.md` (ou liste des restes), mise à jour de la section Dark theme de `CLAUDE.md` (`DarkDialogCore`, `CDarkDialogImpl`, registre, `DarkMessageBox`, `FileDialogs`).
- [ ] **Step 4 :** Passe manuelle finale du spec (bascule Auto/Dark/Light avec dialogue modal ouvert, contraste élevé, thème clair inchangé).
- [ ] **Step 5 :** Commit `docs: complete dark dialogs (audit script, changelog, TODO)`.

---

## Auto-revue

- Couverture du spec : noyau (T4), mixin (T4), registre (T3), palette de boutons (T2), compatibilité clair (T4/T5), fichiers (T9/T10), police/couleurs (T11), `MessageBox` (T12), `CPropertyGridCtrl` (T7/T8), audit et documentation (T13), spike (T1), dialogues simples (T6).
- Cohérence des noms : `GetButtonColors`/`ButtonState` (T2→T4), `RegisterThemeWindow`/`WM_APP_THEME_REFRESH_DIALOG` (T3→T4), `ClassifyControl` (T4), `OpenFileName`/`SaveFileName`/`OpenFileWithKeepOpen` (T9→T10), `SetColors` (T7→T8).
- Risque assumé : T11 et T12 peuvent basculer vers un repli maison ; chacun l'indique comme tâche supplémentaire soumise à accord, pas comme un écart silencieux.
