# Jeux d'icônes de la toolbar — design

Date : 2026-10-15. Statut : révisée après la revue `/code-review max` (15 constats traités), prête pour le plan d'implémentation.

## Objectif

Permettre à l'utilisateur de choisir, depuis le menu, un jeu d'icônes pour la toolbar principale de DebugView++. Les jeux sont des dossiers, posés soit à côté de l'exécutable, soit dans le profil de l'utilisateur, sans recompilation. Le choix s'applique immédiatement et est mémorisé.

Un jeu peut aussi être ajouté depuis une archive ZIP ou 7z, directement depuis le menu, sans copier de fichiers à la main.

Cas d'usage visé : remplacer les icônes bitmap d'origine (24 bits, sans alpha, mal adaptées au thème sombre) par des icônes avec transparence, sans toucher à l'exécutable.

**Deux livraisons.** La **partie A** (jeux en dossiers, menu, persistance, GDI) ne dépend d'aucune bibliothèque tierce. La **partie B** (« Add from archive… », boîte de nom, import ZIP/7z) ajoute libarchive. Si la partie B devient trop coûteuse, elle peut être coupée sans toucher à la partie A : c'est la frontière du repli décrit dans « Dépendance externe ».

## Constats sur l'existant

Vérifiés dans le code, sauf mention contraire.

- La toolbar est construite par `CreateSimpleToolBarCtrl(rebar, IDR_MAINFRAME, ...)` dans `CMainFrame::OnCreate` (`MainFrame.cpp:272`). Son `HWND` est `m_hWndMainToolBar` (`m_hWndToolBar` est le ReBar). Elle utilise **un seul bitmap**, `res\Toolbar.bmp` (240×16 px, 24 bits sans alpha, 15 icônes de 16×16), et la ressource `TOOLBAR` `IDR_MAINFRAME`.
- `TB_GETBUTTON` renvoie **19 entrées** : 15 boutons (`iBitmap` de 0 à 14) et 4 séparateurs (`idCommand` = 0, `iBitmap` = la largeur du séparateur, pas un index). Les séparateurs sont reconnus par `fsStyle & BTNS_SEP`.
- Les 15 boutons, dans l'ordre : `ID_FILE_OPEN`, `ID_FILE_SAVE_LOG`, `ID_VIEW_COPY`, `ID_LOG_CLEAR`, `ID_LOG_PAUSE`, `ID_LOG_DISPLAY_PAUSE`, `ID_VIEW_SCROLL`, `ID_VIEW_TIME`, `ID_OPTIONS_FONT`, `ID_VIEW_FILTER`, `ID_OPTIONS_LINKVIEWS`, `ID_VIEW_BOOKMARK`, `ID_VIEW_PREVIOUS_BOOKMARK`, `ID_VIEW_NEXT_BOOKMARK`, `ID_VIEW_CLEAR_BOOKMARKS`. Quatorze de ces IDs sont dans `application\DebugViewpp\resource.h`, que la bibliothèque `DebugViewppLib` ne voit pas (seul `ID_FILE_OPEN` vient de `atlres.h`).
- `AtlCreateSimpleToolBar` (WTL 10, `atlframe.h`) crée **une seule** liste d'images (normale ; ni hot ni disabled) avec `ImageList_LoadImage`, l'installe par `TB_SETIMAGELIST` et n'en garde pas le handle. Personne ne la détruit : c'est la fuite signalée par le commentaire « DrMemory: LEAK » de `MainFrame.cpp:272`. `TB_SETIMAGELIST` renvoie la liste précédente, que l'appelant doit détruire.
- Le même bitmap alimente les images des menus (`m_cmdBar.LoadImages(IDR_MAINFRAME)`). Ce chemin n'est pas modifié.
- `CDarkRebarSubclass::OnToolbarCustomDraw` (`MainFrame.h`, commit `df999f1`) relit la liste via `TB_GETIMAGELIST(0,0)` et dessine l'image `tbb.iBitmap` pour les états hot, pressed et checked en thème sombre. Une liste de remplacement doit donc avoir **l'image du bouton à l'index `iBitmap`**.
- Aucun dossier `res` n'existe à côté de l'exécutable : tout est embarqué. L'emplacement d'installation de l'exe (par exemple `Program Files`) n'a pas été vérifié.
- Le menu `View` contient le popup « Themes » (`DebugView++.rc`, lignes 143-148) avec `ID_OPTIONS_THEME_AUTO`, `_DARK`, `_LIGHT`. Aucun code ne référence ce popup par position ou par `HMENU` : les items ne sont pilotés que par ID (`UISetCheck`, handlers de commande).
- La frame vide son propre menu après l'avoir attaché à la barre de commandes (`m_cmdBar.AttachMenu(GetMenu()); SetMenu(nullptr);`). `GetMenu()` de la frame ne donne donc plus accès aux sous-menus.
- `CMainFrame` n'a **aucun** handler `WM_INITMENUPOPUP` : les coches et états grisés viennent de `CUpdateUIBase::OnInitMenuPopup`, via `CHAIN_MSG_MAP(CUpdateUI<CMainFrame>)` en fin de map. La barre de commandes relaie chaque `WM_INITMENUPOPUP` à la frame (`atlctrlw.h`, `OnInitMenuPopup`) avant de toucher aux items. Par défaut (comctl32 v6, thèmes actifs) elle prend la branche « menus Vista » (bitmaps, pas d'owner-draw) ; la branche owner-draw alloue des données par item (`_MenuItemData`) qu'elle libère à la fermeture du menu.
- La map de messages de la frame transmet **tout** `WM_COMMAND` à la `LogView` active puis retourne `TRUE` (bloc `if (uMsg == WM_COMMAND)` avant les `CHAIN_MSG_MAP`) : tout handler de commande doit être déclaré **avant** ce bloc.
- Persistance : clé `HKEY_CURRENT_USER\Software\Cobalt Fusion\DebugView++` (`RegistryPath`, `MainFrame.cpp:761`), `ATL::CRegKey` pour l'écriture (`SetStringValue`) et `Win32::RegGetStringValue` (`application\include\Win32\Registry.h`) pour la lecture. `LoadSettings` est appelé dans `OnCreate` après la création de la toolbar. L'override de thème est écrit immédiatement au changement (`SaveThemeOverride`), pas seulement dans `SaveSettings`.
- IDs : le dernier `ID_*` est `ID_OPTIONS_THEME_LIGHT` (32865), `_APS_NEXT_COMMAND_VALUE` vaut 32868, le dernier `IDD_*` est `IDD_WHATSNEW` (401), `_APS_NEXT_RESOURCE_VALUE` 404, `_APS_NEXT_CONTROL_VALUE` 801.
- Les dépendances tierces compilées par le projet viennent de NuGet (boost, Snappy, WTL, via `cmake\CMakeLists.nuget.cmake` et `utils\nuget.exe restore`) ou sont embarquées dans `application\Libraries` (docopt.cpp, PropertyGrid, TabbingFramework). Il n'y a ni vcpkg ni bibliothèque d'archives. La CI qui construit `develop` est `.github\workflows\cmake.yml` (windows-2022, `cmake -B build -DCMAKE_BUILD_TYPE=Release`, sans toolchain) ; `azure-pipelines.yml` existe aussi ; `build.bat` et `build_with_ninja.bat` font un configure nu. Le projet impose `CMAKE_MSVC_RUNTIME_LIBRARY = MultiThreaded` (/MT) et C++23.
- `version.h` est réécrit à chaque configure CMake par `UpdateBuildNr.cmd` (4ᵉ chiffre incrémenté). `application\DebugViewpp\res\CHANGELOG*.md` sont **générés** par `configure_file(... COPYONLY)` depuis les fichiers racine.
- `CRenameProcessDlg` (`IDD_RENAMEPROCESS`) est la seule boîte de saisie de nom existante : titre fixe, aucune validation, non thémée. Elle n'est pas réutilisée.
- Audit des boîtes de dialogue (2026-10-15) : seules What's New, FindDlg et FilterBar sont compatibles avec le thème sombre. La correction de l'ensemble est un chantier séparé (`TODO.md`). Le nouveau dialogue de cette spec doit être compatible dès sa création.
- L'interface est **en anglais** (menus, dialogues, `MessageBox`) ; les textes de cette spec destinés à l'utilisateur sont donnés en anglais.

## Décisions

| Sujet | Décision |
|---|---|
| Emplacements des jeux | Deux racines, par ordre de priorité : **locale** `<dossier de l'exe>\res\`, puis **profil utilisateur** `%LOCALAPPDATA%\DebugView++\res\` (`SHGetKnownFolderPath(FOLDERID_LocalAppData)`). Le nom du sous-dossier est le nom du jeu. |
| Doublon de nom | Un nom présent dans les deux racines n'apparaît qu'une fois. **La racine locale l'emporte toujours** pour ce jeu entier, sans fusion fichier par fichier. Seuls les **dossiers** comptent : un fichier du même nom ne masque rien. |
| Nom d'un fichier | `<ID de commande>.ico`, par exemple `ID_FILE_OPEN.ico`. |
| Format | ICO uniquement (alpha 32 bits, plusieurs tailles possibles). Chargé avec `LoadImage(LR_LOADFROMFILE)`. |
| Jeu par défaut | Les icônes embarquées dans l'exe, listées en premier sous « Default (built-in) ». Représenté dans le registre par une valeur `IconSet` **absente** (une chaîne vide est aussi lue comme « Default »). |
| Menu | `View > Themes > Color Theme ▸ (Auto (System) / Always Dark / Always Light)` et `View > Themes > Icon Set ▸ (Default, jeux…, séparateur, « Add from archive… »)`. Les trois IDs de commande de thème sont inchangés. « Add from archive… » n'existe qu'avec la partie B. |
| Coche | **Un seul item coché : le jeu appliqué** (« Default » inclus). Si le registre nomme un jeu absent, « Default » est coché (le jeu demandé n'est pas affiché). |
| Rafraîchissement de la liste | À chaque ouverture du sous-menu « Icon Set ». |
| Application | Immédiate, sans redémarrage. |
| Persistance | Valeur de registre `IconSet` (HKCU), écrite **uniquement sur choix explicite** de l'utilisateur, immédiatement (comme l'override de thème). |
| Icône absente d'un jeu | Repli par icône sur l'icône embarquée du même bouton. |
| Plafond | Plage de 64 IDs de commande réservée pour les items de jeux. Les jeux au-delà du 64ᵉ (ordre alphabétique) sont ignorés. |
| Périmètre | Toolbar principale uniquement. |
| Alphabet des noms | **ASCII uniquement** pour les noms de jeux (voir `ToolbarIconSet`), 64 caractères au plus. Un dossier posé à la main dont le nom sort de cet alphabet n'est pas proposé. |
| Langue des messages | Anglais, comme le reste de l'interface. |

Décisions de la partie B :

| Sujet | Décision |
|---|---|
| Import d'archive | Item « Add from archive… » en bas du sous-menu ; sélecteur de fichier filtré sur `*.zip;*.7z`. Formats : ZIP et 7z. Bibliothèque : libarchive, fournie par un manifeste vcpkg. |
| Nom du jeu importé | Nom du fichier sans la dernière extension, validé comme les autres noms. S'il est invalide ou déjà pris (dans l'une des deux racines), une boîte dédiée demande un autre nom, jusqu'à un nom valide et libre. Annuler abandonne l'import sans rien créer. |
| Destination de l'import | **Mode local** si la création d'un dossier temporaire à côté de l'exe réussit : `<dossier de l'exe>\res\<nom>\`. Sinon **mode profil utilisateur** : `%LOCALAPPDATA%\DebugView++\res\<nom>\`. La racine retenue est créée si besoin. Le mode est déterminé par cette tentative réelle, pas par lecture des droits d'accès ; seul un échec de cette création déclenche le repli. Un échec ultérieur (disque plein, etc.) est une erreur, sans repli silencieux dans l'autre racine. |
| Contenu extrait | Seulement les fichiers réguliers dont le nom de base (insensible à la casse, ASCII) est l'un des noms attendus et dont l'en-tête est une signature ICO valide. Les chemins internes de l'archive sont ignorés. Le premier doublon est retenu. |
| Limites d'import | 1 Mio par fichier retenu, **1000 entrées examinées au plus**. Le parcours s'arrête dès que tous les noms attendus sont trouvés. Atteindre 1000 entrées sans avoir tout trouvé n'est pas une erreur : on garde ce qui a été trouvé (jeu partiel, ou « aucune icône reconnue » si rien). |
| Archive chiffrée | Erreur « encrypted archive », même si une partie seulement des entrées est chiffrée (voir « Algorithme »). |
| Après l'import | Le nouveau jeu est appliqué immédiatement et enregistré. Un jeu partiel est accepté, avec un message. |

## Composants

### `ToolbarIconSet` (`DebugViewppLib`, sans UI, testable)

Fichiers : `application/include/DebugViewppLib/ToolbarIconSet.h`, `application/DebugViewppLib/ToolbarIconSet.cpp`. Uniquement `std::filesystem` et `std::wstring`.

- **Racines.** Une `std::vector<std::filesystem::path>` ordonnée par priorité (locale d'abord). Les fonctions ci-dessous n'ont aucun accès au registre ni à l'UI.
- `ListSets(roots)` : noms des sous-dossiers directs de chaque racine. Les fichiers sont ignorés, `.` et `..` exclus, une racine absente ou illisible est ignorée (aucune exception ne sort : les surcharges `std::error_code` sont utilisées). Un dossier dont le nom est invalide (voir ci-dessous) n'est pas listé. Résultat sans doublon (comparaison insensible à la casse ASCII), trié de la même façon, plafonné à 64.
- `ResolveSetDir(roots, setName)` : retourne le dossier du jeu dans la première racine qui contient un **dossier** de ce nom, sinon rien. Un nom invalide donne rien.
- `ResolveIcon(setDir, commandName)` : retourne `setDir\commandName.ico` si c'est un **fichier** régulier, sinon rien.
- `IsValidSetName(name)` : liste blanche ASCII : lettres `A-Z a-z`, chiffres `0-9`, espace, `-`, `_`, `.`, `(`, `)`, `+`. Refus : nom vide, plus de 64 caractères, nom qui commence par un point (préfixe réservé aux dossiers temporaires d'import), qui se termine par un point ou un espace, `.` et `..`, et les noms réservés Windows `CON`, `PRN`, `AUX`, `NUL`, `COM1`-`COM9`, `LPT1`-`LPT9` (chiffres ASCII uniquement), avec ou sans extension, insensible à la casse. Le caractère `&` est donc exclu : aucun échappement n'est nécessaire dans le texte du menu.
- **Longueur de chemin.** `IsValidSetName` ne connaît pas la racine ; `ValidateNewSetName` refuse (`Invalid`) un nom pour lequel `<racine>\<nom>\ID_VIEW_PREVIOUS_BOOKMARK.ico` (le plus long nom de fichier) dépasserait 240 caractères dans l'**une** des racines (l'exe n'est pas `longPathAware`).
- `ValidateNewSetName(name, roots)` : retourne `Ok`, `Invalid` ou `AlreadyExists` (comparaison insensible à la casse ASCII, dans toutes les racines, dossiers **et** fichiers du même nom). Après résolution, le chemin du jeu doit être un enfant direct de la racine.

### `IconSetImporter` (`DebugViewppLib`, partie B ; dépend de libarchive)

Fichiers : `application/include/DebugViewppLib/IconSetImporter.h`, `application/DebugViewppLib/IconSetImporter.cpp`.

- `ImportArchive(archivePath, roots, setName, expectedNames, cancel)` — `expectedNames` : les 15 noms de fichiers attendus, **fournis par l'appelant** (la table de l'exe) ; la bibliothèque n'a pas sa propre liste et dérive le « N sur M » de leur nombre. `cancel` : un `std::atomic<bool>&` consulté entre deux entrées. Retourne un résultat : racine utilisée, nombre d'icônes importées, liste des noms manquants, ou une erreur avec son message anglais. **Aucune exception ne sort** : tout est attrapé et converti en erreur.
- Racine d'écriture : la première de `roots`, par priorité, dans laquelle le dossier temporaire peut être créé.
- Seuls les lecteurs ZIP et 7z de libarchive sont activés (`archive_read_support_format_zip`, `archive_read_support_format_7zip`).
- Les noms d'entrées sont lus avec `archive_entry_pathname_w` ; l'archive est ouverte avec `archive_read_open_filename_w`. **Si `archive_entry_pathname_w` retourne `NULL`, l'entrée est ignorée** (nom non convertible). Pour un ZIP sans bit UTF-8, la conversion dépend de la locale du processus : le comportement testé est « l'entrée est ignorée ou retrouvée sous son nom ASCII », jamais un plantage.

#### Algorithme (codes de retour libarchive)

Boucle d'`archive_read_next_header` :
- `ARCHIVE_EOF` : fin normale, on sort de la boucle.
- `ARCHIVE_OK` : on traite l'entrée.
- `ARCHIVE_WARN` : l'entrée est traitée si son nom n'est pas `NULL`, sinon ignorée.
- `ARCHIVE_RETRY` : un seul nouvel essai ; s'il échoue, traité comme `ARCHIVE_FATAL`.
- `ARCHIVE_FAILED` : l'entrée est abandonnée, on poursuit.
- `ARCHIVE_FATAL` ou tout autre code négatif : erreur, import arrêté.

Pour chaque entrée : fichier régulier seulement (pas de dossier ni de lien), nom de base seulement (séparateurs `/` et `\`), comparaison insensible à la casse ASCII avec `expectedNames`, premier doublon retenu, taille connue et ≤ 1 Mio. **Chiffrement** : avant toute lecture, `archive_entry_is_data_encrypted` (ou `archive_entry_is_metadata_encrypted`) est testé ; une entrée **retenue** chiffrée, ou un `ARCHIVE_FAILED`/`ARCHIVE_FATAL` de `archive_read_data` dont le message contient « assphrase » ou « ncrypted », arrête l'import avec l'erreur « encrypted archive ». À la fin, `archive_read_has_encrypted_entries` > 0 avec zéro icône importée donne aussi cette erreur plutôt que « no icon recognized ». `archive_read_data` renvoie un nombre d'octets (0 en fin d'entrée) ou un code négatif : on lit jusqu'à 0, le total doit égaler la taille déclarée. Le contenu est lu en mémoire ; l'en-tête est vérifié (`00 00 01 00`).

- Écriture dans un dossier temporaire `<racine>\.import-<guid>\`, puis renommage vers `<racine>\<setName>`. Un jeu n'est jamais à moitié écrit. Le dossier temporaire est supprimé en cas d'erreur ou d'annulation. Un dossier `.import-*` laissé par un arrêt brutal n'apparaît pas dans le menu (nom commençant par un point) et est supprimé par le prochain import s'il a plus d'un jour.
- Aucune icône reconnue : erreur, rien n'est créé.

### Boîte `CIconSetNameDlg` (`DebugViewpp`, partie B)

- Titre « Add icon set ». Un champ prérempli avec le nom proposé et une ligne de message.
- Validation à chaque modification du champ avec `ValidateNewSetName` : OK est désactivé tant que le nom est invalide ou pris, avec un message en clair (« Invalid name », « This name already exists »).
- Compatible avec le thème sombre dès sa création, sur le modèle de `WhatsNewDlg` et `FindDlg` : `m_darkBrush` et `RecreateThemeBrush()`, `OnEraseBkgnd`, `WM_CTLCOLOREDIT`/`WM_CTLCOLORSTATIC`, `NM_CUSTOMDRAW` des boutons `IDOK` et `IDCANCEL`, `Compat().SetTitleBarDark`, `Compat().ApplyToControl` pour l'édit et les boutons. `RefreshThemeResources()` est appelé dans `OnInitDialog` ; un modal court n'a pas besoin de rafraîchissement à chaud. Pas de base commune de dialogues sombres tant que le chantier de `TODO.md` n'existe pas.

### Intégration (`DebugViewpp`)

- **Table `commande → nom`.** Un tableau statique construit par une macro qui stringifie l'ID : `{ID_FILE_OPEN, L"ID_FILE_OPEN"}`… Elle sert à `ResolveIcon` et fournit `expectedNames` à l'importeur.
- **Menu (`DebugView++.rc`).** Le popup « Themes » reçoit deux sous-menus : « Color Theme » (les trois entrées actuelles) et « Icon Set » (un item sentinelle « Default (built-in) » avec son ID propre). L'item « Filters… » reste au niveau de « View ».
- **IDs (`resource.h`).** `ID_ICONSET_DEFAULT` = 32868, plage de 64 : `ID_ICONSET_FIRST` = 32869 à `ID_ICONSET_LAST` = 32932, `ID_ICONSET_ADD_ARCHIVE` = 32933 (partie B) ; `_APS_NEXT_COMMAND_VALUE` passe à 32934. Avant de figer ces valeurs, vérifier qu'`atlres.h` ne définit rien dans 32868-32933. `IDD_ICONSETNAME` = 404 (partie B), `_APS_NEXT_RESOURCE_VALUE` à 405.
- **Sous-menu dynamique.**
  - Le `HMENU` du popup « Icon Set » est mémorisé une fois, après `AttachMenu` et avant `SetMenu(nullptr)`, en le retrouvant par son item sentinelle `ID_ICONSET_DEFAULT`.
  - Un handler `MESSAGE_HANDLER(WM_INITMENUPOPUP, OnInitMenuPopup)` est ajouté **avant** les `CHAIN_MSG_MAP`. Il compare `wParam` au `HMENU` mémorisé, reconstruit les items (suppression des anciens, ajout des jeux, séparateur, « Add from archive… »), puis **laisse toujours passer le message** (`bHandled = FALSE` / `SetMsgHandled(FALSE)`) : sans cela `CUpdateUI` ne met plus à jour aucun menu. Les items sont (re)créés dans ce handler, donc avant toute conversion owner-draw par la barre de commandes : pas de fuite.
  - La coche est posée directement à la reconstruction (`CheckMenuRadioItem` ou `MF_CHECKED`) sur le jeu appliqué ; pas d'entrée dans la `UPDATE_UI_MAP` (les IDs de plage n'y sont pas).
  - Pendant un import, les items de jeux et « Add from archive… » sont créés grisés.
  - Aucun item n'est jamais modifié depuis un handler de commande.
- **Handlers de commande.** `COMMAND_ID_HANDLER_EX(ID_ICONSET_DEFAULT, …)`, `COMMAND_ID_HANDLER_EX(ID_ICONSET_ADD_ARCHIVE, …)` et `COMMAND_RANGE_HANDLER_EX(ID_ICONSET_FIRST, ID_ICONSET_LAST, …)`, tous **avant** le bloc `if (uMsg == WM_COMMAND)`. L'index reçu est borné sur la liste capturée à la dernière ouverture du menu ; un index hors liste est ignoré.
- **État.** Deux membres : le jeu **demandé** (lu du registre, modifié par un choix explicite) et le jeu **appliqué**. Seul le choix explicite écrit le registre.
- **Démarrage.** Dans `OnCreate`, après `LoadSettings` : la liste d'images d'origine est capturée (`TB_GETIMAGELIST`) ; si le jeu demandé est « Default » ou vide, **on ne fait rien de plus**. Sinon `ApplyIconSet`. Tout appel de la partie A dans `OnCreate` est protégé par un `try/catch (...)` local : en cas d'échec, le jeu appliqué reste « Default », sans message, et `OnCreate` continue (sans quoi `BEGIN_MSG_MAP2` afficherait une `MessageBox` et sauterait `AddIdleHandler`, `SubscribeToUpdate` et `Resume`).
- `ApplyIconSet(name)` : construit la liste (voir « Construction ») et l'installe. Aucune exception ne sort.
- Partie B : `OnAddIconSetFromArchive()` : sélecteur de fichier, nom proposé, boîte de nom si besoin, import sur un thread, application du jeu au résultat.

## Construction de la liste d'images

Entrée : la liste des boutons lue avec `TB_GETBUTTON` sur `m_hWndMainToolBar`.

1. Ne retenir que les entrées qui ne sont **pas** des séparateurs (`!(fsStyle & BTNS_SEP)`). Soit `n = 1 + max(iBitmap)` de ces entrées (15).
2. Créer une liste 32 bits vide : `ImageList_Create(w, h, ILC_COLOR32, n, 0)` où `w, h` sont ceux de la liste d'origine (`ImageList_GetIconSize`).
3. Pour chaque index `i` de 0 à `n-1`, trouver le bouton dont `iBitmap == i` ; son nom vient de la table. `ResolveIcon` puis `LoadImage(IMAGE_ICON, w, h, LR_LOADFROMFILE)`. Le `HICON` est ajouté par `ImageList_AddIcon` puis détruit par `DestroyIcon`, y compris sur les chemins d'erreur.
4. Fichier absent ou illisible : l'icône embarquée du même index, obtenue par `ImageList_GetIcon(liste d'origine, i, ILD_NORMAL)`, ajoutée puis **également détruite** par `DestroyIcon`.
5. Toute étape qui échoue (création, ajout) détruit la liste en cours de construction et abandonne : la toolbar n'est pas modifiée.

Les séparateurs ne produisent aucune image. L'ordre des images suit `iBitmap`, ce qui préserve `OnToolbarCustomDraw` du thème sombre.

## Gestion des ressources GDI

- **Liste d'origine** (`m_builtinImages`) : la liste créée par WTL, capturée au démarrage. Elle appartient désormais à `CMainFrame` (ce qui corrige aussi la fuite historique).
- **Liste personnalisée active** (`m_customImages`) : celle construite pour un jeu non « Default », ou `nullptr`.
- **Application d'un jeu personnalisé** : `old = TB_SETIMAGELIST(0, nouvelle)` ; la précédente liste personnalisée (l'ancienne `m_customImages`) est détruite **après** l'installation de la nouvelle ; `m_customImages = nouvelle`. La liste d'origine n'est jamais détruite à cette occasion. Si `old` ne correspond ni à `m_builtinImages` ni à `m_customImages`, elle est ignorée (pas de double destruction).
- **Application de « Default »** : `TB_SETIMAGELIST(0, m_builtinImages)` (pas de duplication), puis destruction de `m_customImages`.
- **Destruction** : dans `OnDestroy`, `TB_SETIMAGELIST(0, nullptr)` d'abord (la toolbar enfant existe encore), puis destruction de `m_customImages` et de `m_builtinImages`.
- Aucun `HICON` ne survit à la fonction qui l'a obtenu.

## Flux

1. **Démarrage.** Voir « Intégration ». Le démarrage ne lit que les 15 fichiers du jeu demandé et n'énumère aucun dossier.
2. **Clic dans le menu.** `ApplyIconSet`, mise à jour du jeu demandé et du jeu appliqué, écriture immédiate du registre (`CRegKey::SetStringValue` ; « Default » = `DeleteValue`), repaint de la toolbar.

## Flux d'import (partie B)

1. L'utilisateur choisit « Add from archive… » : sélecteur de fichier (`*.zip;*.7z`). Annuler arrête tout.
2. Le nom proposé est celui du fichier sans la dernière extension. Si `ValidateNewSetName` ne retourne pas `Ok`, `CIconSetNameDlg` s'ouvre ; elle boucle jusqu'à un nom `Ok`. Annuler abandonne l'import.
3. L'import s'exécute sur un **thread de travail** qui possède son état par `std::shared_ptr` (chemin, racines, noms, indicateur d'annulation, résultat). Le thread est **détaché** et n'est jamais attendu :
   - Pendant l'import, un indicateur `m_importing` de la frame interdit un second import et grise les items du menu ; le texte du volet par défaut de la barre d'état indique « Importing icon set… » et est restauré à la fin.
   - Le thread attrape toutes les exceptions et produit toujours un résultat. Il le poste à la frame par `PostMessage(WM_APP_ICONSET_IMPORTED, …)` avec un résultat alloué sur le tas ; si `IsWindow` est faux ou si `PostMessage` échoue, il libère lui-même le résultat. Le handler de la frame prend la propriété du résultat, efface `m_importing` et applique le jeu.
   - **Fermeture pendant un import** : `OnDestroy` positionne l'indicateur d'annulation et **ne joint pas** le thread. L'extraction en cours peut se poursuivre brièvement ; le processus se termine normalement, les threads restants étant arrêtés à la sortie du processus. Le dossier temporaire éventuel est nettoyé par le prochain import (voir plus haut). Fermer la fenêtre ou terminer la session n'est donc jamais bloqué par un import.
4. Succès : le jeu est appliqué comme un choix explicite du menu (donc enregistré). Message de fin : « Icon set '<name>' installed next to the executable. » ou « … in your user profile. ». Si des icônes manquent : « N of M icons imported; the others use the built-in icons. ».
5. Erreur : message avec la cause (« unreadable archive », « encrypted archive », « no icon recognized », « disk full », « access denied »). Rien n'est créé ni modifié.

## Cas d'erreur

- Aucune racine, ou racines vides : seul « Default » est proposé.
- Le registre pointe vers un jeu disparu ou invalide : le jeu appliqué est « Default », sans message d'erreur ; le jeu **demandé** et la valeur du registre sont conservés (le jeu peut être sur un support amovible), et aucun écrasement n'a lieu à la fermeture.
- Nom de jeu invalide : traité comme un jeu absent.
- Plus de 64 jeux : les suivants sont ignorés.
- Une exception pendant la lecture des dossiers ou la construction de la liste (partie A) ne sort jamais de `ApplyIconSet` ni de `OnCreate` ; l'état reste « Default ».
- Import : écriture refusée à côté de l'exe : repli sur le profil utilisateur (ce n'est pas une erreur). Archive illisible, chiffrée, sans icône reconnue, `ARCHIVE_FATAL` (erreurs) ; entrée trop grosse ou nom `NULL` (ignorée) ; échec d'écriture ou de renommage une fois la racine choisie (erreur, dossier temporaire supprimé, pas de second essai dans l'autre racine).

## Tests

Les tests automatisés vivent dans `DebugviewppTest` (Boost.Test, un seul fichier) et ne couvrent que la bibliothèque. Chaque test crée une racine temporaire **unique** (`std::filesystem::temp_directory_path() / <guid>`), nettoyée par RAII, et ne touche jamais au registre.

- `ListSets` : fichiers ignorés, `.` et `..` absents, tri insensible à la casse, racine absente ou illisible, deux racines avec un nom en commun (une seule occurrence), plus de 64 dossiers (plafond), dossier au nom refusé (non proposé), dossier temporaire d'import (non proposé), dossier non ASCII (non proposé).
- `ResolveSetDir` et `ResolveIcon` : la racine locale l'emporte ; fichier présent, absent ; `ID_*.ico` qui est un dossier ; **fichier du nom du jeu dans la racine locale ne masque pas le dossier du profil** ; noms invalides (`..`, `C:x`, `NUL`, `CON.txt`, séparateurs, point ou espace final, point initial, nom vide, 65 caractères).
- `IsValidSetName` / `ValidateNewSetName` : `Ok`, `Invalid`, `AlreadyExists` (casse différente, nom présent seulement côté exe, fichier du même nom) ; nom trop long pour une racine profil longue (> 240 caractères de chemin) → `Invalid`.
- Partie B, `IconSetImporter`, avec de très petites archives ZIP et 7z générées par le test ou stockées sous forme de tableaux d'octets : cas nominal ; chemins piégés (`..\..\evil.ico`, chemin absolu, séparateurs mixtes) ; entrée trop grosse ; nom correct mais contenu non ICO ; préfixe de dossier ; doublons (le premier gagne) ; archive vide ; archive sans icône reconnue ; ZIP chiffré (erreur « encrypted ») et ZIP partiellement chiffré (erreur) ; plus de 1000 entrées avec le jeu complet en tête (réussite, arrêt anticipé) ; plus de 1000 entrées sans le jeu (jeu partiel ou « no icon recognized », pas d'erreur de limite) ; noms d'entrées non ASCII (ZIP avec bit UTF-8, et 7z) ; nom de fichier invalide dans l'archive → entrée ignorée, pas de plantage ; mode local quand la racine locale est créable ; **repli profil quand la racine locale n'est pas créable** (la racine locale pointe sous un fichier ordinaire, jamais un « dossier en lecture seule », sans effet sous Windows) ; échec d'écriture en cours d'extraction (erreur, sans repli dans l'autre racine) ; absence de dossier temporaire résiduel après erreur ou annulation ; annulation entre deux entrées.
- Manuel, partie A, avec un jeu d'essai : rendu des états normal, désactivé, survol, coché et appuyé, y compris en thème sombre ; changement à chaud ; persistance après redémarrage ; jeu supprimé entre deux lancements puis restauré (le choix est retrouvé) ; coche radio du sous-menu « Icon Set » et des trois items de « Color Theme » ; les coches et états grisés des **autres** menus restent à jour (le handler laisse passer `WM_INITMENUPOPUP`) ; nombre d'objets GDI et USER stable après une série de changements de jeu ; jeu partiel (icônes de repli opaques, bonnes positions autour des séparateurs). **Avant les essais**, noter la valeur HKCU `IconSet` (clé `Software\Cobalt Fusion\DebugView++`) et la restaurer ensuite.
- Manuel, partie B : archive ZIP et archive 7z valides ; nom déjà pris puis nouveau nom ; annulation à chaque étape ; archive partielle ; boîte de nom en thème sombre et en thème clair ; **fermeture de la fenêtre pendant un import long** (la fenêtre se ferme, le processus se termine, une nouvelle instance démarre) ; commandes d'import ignorées pendant un import ; premier lancement après la mise à jour : la boîte What's New s'ouvre une fois.

## Risques à vérifier au début de l'implémentation

Le risque « menu dynamique » est réduit par la lecture de WTL (voir « Constats ») ; il reste à confirmer à l'exécution.

1. **Menu dynamique.** Confirmer à l'exécution que les items ajoutés dans le handler de la frame s'affichent et se cochent correctement sur les **deux** branches de `CCommandBarCtrl` (menus Vista par défaut ; branche owner-draw avec `CBR_EX_NOVISTAMENUS` pour tester l'absence de fuite).
2. **Boutons désactivés.** Le rendu grisé d'une liste 32 bits par la toolbar n'a pas été vérifié (aucune liste « disabled » n'existe ; comctl32 fabrique le grisé).
3. **Autres listes d'images.** Aucune liste hot, disabled ou pressed n'est créée par WTL ; vérifier à l'exécution (`TB_GETHOTIMAGELIST`, etc.) qu'aucune n'a été posée ailleurs.
4. **Emplacement d'installation.** Vérifier où l'installeur place l'exe, pour savoir si le mode local sera possible en pratique (un exe sous `Program Files` n'est pas inscriptible sans élévation). La priorité de la racine locale reste valable.
5. **Plage d'IDs.** Vérifier qu'`atlres.h` ne définit rien dans 32868-32933 avant de figer la plage.
6. **Build avec vcpkg (partie B).** Voir « Dépendance externe ».
7. **Capacités de libarchive (partie B).** Vérifier que ZIP (deflate, stored) et 7z (LZMA, LZMA2, filtres éventuels) se lisent avec zlib et liblzma seuls, et ce que renvoient réellement une archive chiffrée et une compression non prise en charge (le comportement dépend de la version).
8. **Taille et licences (partie B).** Mesurer l'impact sur `Debugviewpp.exe` et relever les licences de libarchive, zlib et liblzma pour les notices.

## Version, changelog et What's New

- **Version.** Seule la ligne `VERSION` de `application\DebugViewpp\version.h` est maintenue à la main : **deuxième chiffre incrémenté (nouvelle fonctionnalité visible : 1.23.x → 1.24.0)**, troisième et quatrième remis à 0 (la boîte What's New ne s'ouvre automatiquement que si les trois premiers chiffres dépassent ceux de la version déjà vue). Le quatrième chiffre est réécrit à chaque configure CMake par `UpdateBuildNr.cmd` (+1) : sa valeur n'est pas fixée par cette spec. `version.wxi` est régénéré de la même façon et n'est pas édité à la main.
- **Changelog FR et EN.** Une entrée dans `CHANGELOG.md` et `CHANGELOG.en.md` **à la racine**. Les copies de `application\DebugViewpp\res\` sont générées par `configure_file(... COPYONLY)` et ne sont jamais éditées à la main. Contenu : jeux d'icônes de la toolbar (dossiers à côté de l'exe ou dans le profil), item « Add from archive… » (ZIP et 7z) si la partie B est livrée, sous-menu « Color Theme » créé dans « Themes ».
- **What's New.** Aucun code : la boîte lit le changelog embarqué (`IDR_CHANGELOG_EN` pour l'anglais). L'entrée du changelog est ce que l'utilisateur voit au premier lancement après la mise à jour.

## Dépendance externe : vcpkg et libarchive (partie B)

Le spec voisin (`2026-09-17-quickfilter-ux-enhancements-design.md`) pose « No new external dependencies. » pour ses propres fonctionnalités. Cette spec introduit une dépendance que cette règle excluait : un second gestionnaire de paquets (vcpkg, en plus de NuGet) et une bibliothèque tierce (libarchive, avec zlib et liblzma). Ce n'est pas une contradiction entre les deux fonctionnalités mais un écart assumé, accepté pour l'import ZIP/7z (alternative écartée : miniz + décodeur 7z du SDK LZMA, plus de code à maintenir).

- **Manifeste.** `vcpkg.json` à la racine : `libarchive` sans fonctionnalités par défaut mais avec `lzma` (zlib est une dépendance dure ; les fonctionnalités par défaut incluent `crypto` (OpenSSL), `bzip2`, `lz4`, `zstd` et `xar`, inutiles), un `builtin-baseline` figé. La version obtenue est celle du baseline choisi à l'implémentation (le registre vcpkg fournit libarchive 3.8.9 au 2026-09-29, qui inclut les correctifs du lecteur 7z de 3.8.2 à 3.8.8) ; elle est notée dans le message de commit. Aucune version minimale n'est imposée (décision de l'utilisateur).
- **Triplet.** `x64-windows-static` (CRT statique), pour s'aligner sur `CMAKE_MSVC_RUNTIME_LIBRARY = MultiThreaded`.
- **Toolchain.** Passé à CMake par `-DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake` ; sur le poste de développement `VCPKG_ROOT` n'est pas défini, vcpkg peut venir de l'installation de Visual Studio. Sur GitHub Actions, l'image `windows-2022` fournit `C:\vcpkg` (`VCPKG_INSTALLATION_ROOT`).
- **Fichiers à mettre à jour** : `.github\workflows\cmake.yml` (la CI de `develop`), `azure-pipelines.yml`, `build.bat`, `build_with_ninja.bat`, et la section Build de `CLAUDE.md`. Comme `DebugViewppLib` est liée par `DebugViewConsole`, `DebugviewppTest` et `Debugviewpp`, libarchive est requise à l'édition de liens de ces trois exécutables.
- **Conséquences** : durée du premier configure (compilation de zlib, liblzma et libarchive, à mesurer), taille de l'exécutable, licences, surface d'attaque des lecteurs d'archives.
- **Repli.** Couper la partie B (importeur, boîte de nom, item « Add from archive… », `vcpkg.json`, changements de CI) ne touche pas la partie A.

## Icône principale de l'application (ajout du 2026-11-03)

- **Nom.** `IDR_MAINFRAME.ico`, constante `kApplicationIconName` (`ToolbarIconNames.h`). Ce n'est pas une commande : elle reste hors des tables `GetIconCommands()` et `GetMenuIconCommands()`. Elle est facultative dans un jeu (à la racine ou dans `dark` / `light` d'un jeu double) et passée à l'importeur dans `optionalNames` : une archive sans elle donne un jeu valide.
- **Ordre de résolution** (`CMainFrame::ApplyApplicationIcon`) : l'icône du jeu choisi, puis `IDR_MAINFRAME.ico` à la racine du dossier `res` à côté de l'exécutable (racine locale avant celle du profil), puis l'icône embarquée. Un fichier absent, un dossier du même nom ou un ICO illisible fait passer au niveau suivant sans message.
- **Où elle s'applique.** Fenêtre (grande et petite icône, tailles prises au DPI de la fenêtre), barre des tâches, Alt+Tab, zone de notification (`NIM_MODIFY` si elle existe) et boîte « À propos » (`STM_SETICON` à partir de l'icône de la fenêtre). « Default (built-in) » rétablit l'icône embarquée ; un changement de thème ou de DPI recharge l'icône.
- **Icône embarquée.** Depuis le 2026-10-28, `res\DebugView++.ico` est la nouvelle icône (l'ancienne reste dans l'historique git) : les raccourcis, l'Explorateur et la barre des tâches avant chargement lisent l'icône embarquée, qu'un jeu ne peut pas remplacer.
- **Livraison.** `application\DebugViewpp\res\IDR_MAINFRAME.ico` est copié à côté de l'exécutable par une étape post-build CMake (si le fichier existe à la configuration) et installé dans `bin/res`. L'installeur WiX (`companions\DebugViewppSetup\Product.wxs`) ne l'installe pas, par décision du 2026-11-03 : l'icône embarquée est déjà la nouvelle, le fichier ne sert que de surcharge.
- **Limite.** La boîte « À propos » reçoit l'icône de la fenêtre sans copie : si le jeu change pendant que cette boîte modale est ouverte, son icône reste vide.

## Limites acceptées

- L'énumération des dossiers (ouverture du menu) et le chargement des icônes (démarrage) se font sur le thread UI. Un support lent ou un partage réseau déconnecté peut figer brièvement le démarrage ou l'ouverture du menu.
- Aucun plafond sur la taille de l'archive elle-même et aucune version minimale de libarchive imposée (décision de l'utilisateur, 2026-10-15). La limite de 1 Mio par fichier ne borne ni la mémoire ni le temps pour un 7z : une entrée ignorée est tout de même décompressée et libarchive alloue d'après les tailles déclarées dans l'en-tête. Un 7z forgé peut occuper le thread de travail et la mémoire ; l'interface reste réactive et la fermeture n'est pas bloquée. Risque à rouvrir si l'import vise des archives de source non fiable.
- Un thread d'import abandonné à la fermeture n'est pas interrompu en plein décodage (libarchive n'offre pas de point d'annulation dans `archive_read_open_filename_w`) ; il est arrêté à la sortie du processus.
- Au-delà de 64 jeux, les suivants ne sont pas accessibles depuis le menu.

## Hors périmètre

- Icônes des menus (`m_cmdBar.LoadImages`).
- Jeux liés au thème de couleurs sombre ou clair.
- Jeux livrés avec l'installeur (aucun jeu n'est fourni ; un jeu d'essai sera créé pour les tests manuels).
- Rechargement automatique par surveillance du dossier.
- Travail spécifique sur le DPI élevé, au-delà du choix de la meilleure entrée de l'`.ico`.
- Export d'un jeu vers une archive, archives chiffrées, autres formats (RAR, TAR, etc.).
- Barre de progression ou annulation par l'utilisateur de l'extraction en cours.
- Bitmap 32 bits 240×16 remplaçant `Toolbar.bmp` (écarté : les jeux restent des fichiers ICO uniquement).
- Correction des autres boîtes de dialogue pour le thème sombre (chantier séparé, issu de l'audit).

## Questions ouvertes

Aucune à ce stade.
