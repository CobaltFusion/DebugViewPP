# DebugView++ — Notes de version

## v1.31.9.30 — 2026-11-26

### Thème sombre

- **Correctif** : quand le thème **Dark** est forcé dans **Options > Theme** alors que Windows est en mode clair, les menus déroulants de la barre de menus et les menus contextuels s'affichent sombres au lieu de rester blancs. Ils suivaient le réglage « Mode d'application » de Windows.

### Installateur

- Le fichier d'installation `.msi` est un seul fichier (cabine intégrée, plus de `.cab` à côté) et porte le numéro de version de l'application.

## v1.31.9.29 — 2026-11-25

### Jeux d'icônes

- Le jeu d'icônes **Flat Mono Duo** (dossiers `dark` et `light`) est livré avec l'application, dans le dossier `res` à côté de `Debugviewpp.exe`, dans l'archive ZIP et dans l'installateur, et il est actif tant que vous n'en avez pas choisi un autre. **Default (built-in)** reste disponible : ce choix est mémorisé. Si le dossier est absent (exécutable copié seul), l'application démarre avec les icônes intégrées.

### Onglets et vues

- **Correctif** : fermer la dernière vue ne plante plus l'application : la dernière vue ne peut pas être fermée et **Fermer** est grisé dans le menu de l'onglet.
- **Correctif** : pendant une pause d'affichage, la file d'attente n'est plus relancée à chaque ligne reçue, ce qui occupait inutilement le fil de l'interface sous un fort débit.

### Filtres

- **Correctif** : un filtre **Once** n'est plus consommé par une ligne que le filtre rapide masque : la première ligne visible est bien affichée.
- **Correctif** : le menu contextuel ouvert au clavier sur une liste vide s'ouvre à un endroit défini.

### Thème sombre

- **Correctif** : dans les boîtes **Ouvrir/Enregistrer**, seule la boîte elle-même est masquée pendant son ouverture : la confirmation d'écrasement n'est plus invisible pendant quelques secondes.

## v1.31.9.28 — 2026-11-25

### Jeux d'icônes

- **Correctif** : l'import d'une archive ZIP/7z n'échoue plus quand un antivirus ou un indexeur tient le dossier créé ouvert un instant : le renommage final est réessayé pendant environ une seconde avant d'abandonner.

## v1.31.9.27 — 2026-11-25

### Processus

- Le menu contextuel d'une ligne (colonne **Process**) a une entrée **Kill process...** qui termine le processus de la ou des lignes sélectionnées. Elle est placée sous **Once**, avant **Clear View**.

## v1.31.9.25 — 2026-11-03

### Nouvelle icône de l'application

- L'application a une nouvelle icône à plat (insecte bleu aux marques ambre) à la place de l'ancienne icône ronde cyan : fenêtre, barre des tâches, raccourcis, Alt+Tab, zone de notification et boîte **À propos** (About).
- Un jeu d'icônes (et le dossier `res` à côté de `Debugviewpp.exe`, ou `%LOCALAPPDATA%\DebugView++\res\`) peut fournir sa propre icône d'application sous la forme d'un fichier facultatif **`IDR_MAINFRAME.ico`** (16 à 256 px). Ordre d'utilisation : le jeu d'icônes en place, puis `res\IDR_MAINFRAME.ico`, puis l'icône embarquée ; un fichier absent ou illisible est ignoré sans message.
- L'icône suit le thème (dossiers `dark` / `light` d'un jeu), l'échelle d'affichage et **Default (built-in)** sans redémarrage, y compris quand la fenêtre est cachée dans la zone de notification. L'import d'une archive ZIP/7z prend `IDR_MAINFRAME.ico` s'il est présent et ne le signale jamais comme manquant.

### Thème sombre

- Les couleurs pastel (couleurs de processus, surlignages) sont adaptées dans l'espace colorimétrique Oklab : même teinte, luminosité dans une seule bande sombre, chroma adoucie, pour que le texte reste lisible sur toutes les couleurs.
- La liste déroulante de chaque liste modifiable (combo box) prend les couleurs du thème, avec une animation de déroulement ; les champs **Find** et **Filter** gardent un historique (30 entrées, suggestions à la frappe, liste redimensionnable par son bord bas). Le réglage système de l'animation est rétabli après une sortie anormale.
- Les cases à cocher, les flèches de liste et l'éditeur de texte de la grille de propriétés, les info-bulles, les messages d'exception et la poignée de redimensionnement des boîtes redimensionnables sont sombres ; l'onglet **+** est dessiné par deux barres centrées.
- Les boîtes **Ouvrir/Enregistrer** ne clignotent plus en blanc avant de devenir sombres.

### Filtres

- Le menu contextuel d'une ligne (colonne **Process**, et texte surligné de la colonne **Message**) a une entrée **Clear filter** : **Include**, **Exclude** et **Clear filter** forment un groupe au-dessus de **Highlight**. Elle retire les filtres Include et Exclude actifs de la vue (les autres types de filtre et le filtre rapide sont conservés) et est grisée quand il n'y en a pas. **Undo** (Ctrl+Z) les rétablit.
- Un clic droit dans la zone vide de la liste (par exemple quand les filtres cachent toutes les lignes) ouvre un petit menu avec **Clear filter**, **Reset View** et **Clear View**.
- Les filtres ajoutés depuis un menu contextuel (Include, Exclude, Highlight, Track, Once, Token, Exclude line(s)) durent le temps de l'exécution : ils ne sont plus enregistrés dans le registre et un redémarrage repart sans eux. Les filtres de la boîte **Filter** restent enregistrés.

### Correctifs

- **Correctif** : la restauration de la fenêtre depuis la barre des tâches ne montre plus de flash blanc, et la liste des messages n'affiche plus de zone vide quand la fenêtre est restaurée ou que le défilement automatique est réactivé (thème sombre).
- **Correctif** : au démarrage, l'animation d'ouverture du système est de nouveau jouée (la fenêtre n'est plus occultée), et la liste est créée avec les couleurs sombres.
- **Correctif** : le DPI est enregistré avec les largeurs de colonnes et la taille de « What's New », et les largeurs sont mises à l'échelle quand la fenêtre s'ouvre à une autre échelle.
- **Correctif** : l'info-bulle de la colonne Message ne s'affiche que pour un texte coupé par la colonne ou contenant un saut de ligne, et suit l'échelle de l'écran.
- **Changement** : le texte du filtre rapide n'est plus enregistré ni restauré d'une exécution à l'autre (l'historique du champ l'est).
- **Performance** : la capture par `OutputDebugString` n'ouvre plus le processus émetteur à chaque message (150 000 messages : environ 2 s avant, environ 0,2 s maintenant), et la liste est dessinée avec moins de messages et d'appels GDI (environ 460 à environ 310 µs par ligne dessinée).
- **Build** : la compilation ferme un DebugView++ en cours par `WM_CLOSE` (réglages enregistrés) au lieu de le tuer, attend environ 15 s et s'arrête en erreur s'il tourne encore.

## v1.31.9.0 — 2026-10-19

### Jeux d'icônes clair/sombre

- Un jeu d'icônes peut contenir un sous-dossier **`dark`** et/ou **`light`** (majuscules ou minuscules), chacun avec la série `ID_*.ico` : l'entrée du menu porte le nom du dossier et la barre d'outils affiche la variante du thème courant.
- La variante est rechargée immédiatement quand le thème change (**Auto**, **Always Dark**, **Always Light** ou réglage de Windows), sans redémarrage.
- Dès qu'un dossier contient `dark` ou `light`, les icônes posées à sa racine sont ignorées. Si la variante du mode courant manque, ou en contraste élevé, les icônes d'origine sont utilisées ; un jeu simple (`ID_*.ico` à la racine) reste utilisé dans tous les modes.
- L'import d'une archive ZIP/7z place les entrées `dark/ID_*.ico` et `light/ID_*.ico` (éventuellement sous un dossier englobant unique) dans les sous-dossiers correspondants, les autres à la racine. Les chemins avec `..` sont ignorés.
- Le message « N of M icons imported » compte, pour chaque variante présente dans l'archive (racine, `dark`, `light`), les 15 icônes de la barre d'outils ; les icônes de menu sont facultatives et ne sont jamais signalées comme manquantes.
- Les icônes s'affichent aussi dans **tous les menus** (barre de menus et menus contextuels), avec le même nommage `ID_<COMMANDE>.ico` que la barre d'outils (par exemple `ID_APP_EXIT.ico`) ; ces icônes sont facultatives : sans fichier, la commande garde son icône d'origine si elle en a une, sinon aucune.
- La taille des icônes suit la mise à l'échelle de l'affichage (DPI), pour la barre d'outils comme pour les menus, y compris les icônes d'origine ; une icône qui ne contient qu'une image de 16 px est simplement redimensionnée.

### Boîtes de dialogue en thème sombre

- Un noyau commun (`DarkDialogCore`, `CDarkDialogImpl`) remplace les quatre copies du dessin des boutons : la barre Find, la barre Filter, « What's New » et le nom d'un jeu d'icônes l'utilisent. **About**, **Log History** et **Run** sont désormais sombres ; **Rename process**, **Source** (liste déroulante et adresse IP) et **RegEx** utilisent le noyau mais n'ont pas été contrôlés.
- Un bouton désactivé a sa propre couleur de face ; le bouton par défaut a une bordure accentuée ; les couleurs des boutons sont dans la palette du thème.
- Une boîte ouverte suit un changement de thème (Auto, Always Dark, Always Light) sans être fermée.
- **Filter** (grille, en-tête et onglets) et **Input Sources** sont sombres ; les boîtes **Ouvrir/Enregistrer** utilisent les boîtes de dialogue d'éléments communs du système (`IFileDialog`), sombres elles aussi ; les messages passent par `DarkMessageBox` (crochet `WH_CBT` limité à l'appel).
- Le choix de la police a sa propre boîte (nom, taille, gras, italique, aperçu) : celle du système a des listes dessinées avec les couleurs système, donc claires. Le choix d'une couleur garde la boîte du système avec le thème appliqué (non contrôlée en direct).
- Le script `utils/dark-dialog-audit.ps1` ouvre les boîtes en thème sombre et mesure la part de pixels clairs (seuil 15 %).

### Fusion avec la 1.30 du remote

- Fusion avec la v1.30 du dépôt amont (remote) ; ses notes sont reprises plus bas, des entrées **v1.31.0.0** à **v1.21.0.0**.
- L'ancienne valeur de registre `DarkTheme` (thème sombre simple de la v1.22 amont) est migrée vers le nouveau réglage de thème.
- Le Quick Filter utilise PCRE2 comme les filtres : un motif valide en ECMAScript mais pas en PCRE2 est affiché comme invalide.
- Boost.Test est remplacé par GoogleTest.
- La copie d'une vue conserve le Quick Filter.
- La barre d'état affiche le panneau « Log ».

### Correctifs

- **Correctif** : le démarrage ne montre plus de flash blanc en thème sombre.
- **Correctif** : l'interface se redimensionne correctement lors d'un changement d'échelle d'affichage à chaud (barre de menus, barre d'outils, onglets, en-tête de liste).
- **Correctif** : les champs Find et Filter de la barre d'outils sont plus larges (Find +50 %, Filter +50 % de plus) et leurs boutons Next/Previous ne sont plus cachés en écran à forte mise à l'échelle ; les largeurs des bandes suivent l'échelle d'affichage dès le démarrage.
- **Correctif** : après un changement d'échelle à chaud, les contrôles des barres Find et Filter n'étaient plus mis à l'échelle deux fois (police et hauteur trop grandes) ; la fenêtre restaurée sur un écran à forte échelle ne double plus de taille au démarrage.
- **Correctif** : le texte de l'en-tête de liste en thème sombre utilise la police de la liste (et non la petite police système), et le bouton de fermeture des onglets suit la mise à l'échelle.
- **Correctif** : la boîte « What's New » suit la mise à l'échelle de l'écran (le texte était affiché à l'échelle du système).
- **Correctif** : une position de fenêtre enregistrée plus grande que l'écran, ou à cheval sur deux écrans, est ramenée dans la zone de travail de l'écran qui en contient le plus ; les menus s'ouvrent alors à la même échelle que la fenêtre.
- **Correctif** : au démarrage sur un écran dont l'échelle diffère de celle du système, la barre de menus, les onglets et la barre d'état utilisent l'échelle de la fenêtre (ils restaient minuscules).
- **Correctif** : dans la grille de **Filter**, la cellule en cours d'édition est sombre en thème sombre ; les largeurs des colonnes suivent l'échelle d'affichage et la colonne « Filter » prend toute la largeur restante, y compris quand la boîte est redimensionnée.
- **Correctif** : la capture continue après un datagramme UDP plus grand que le tampon (il est conservé tronqué au lieu d'arrêter toute la capture) ou après l'échec d'une source : l'erreur est écrite dans le log et la boucle d'écoute continue ; un rafraîchissement de l'affichage qui échoue ne bloque plus les suivants.
- **Correctif** : réduire la taille de l'historique (Log, History...) retire aussi, dans chaque vue, les lignes qui renvoient aux messages supprimés ; déposer un script `.cmd` ou `.bat` sur la fenêtre demande confirmation avant de l'exécuter ; une source de type non pris en charge ne lève plus d'exception ; TCP n'est plus proposé dans la boîte d'une source (non implémenté) ; un dépôt vide ou de plusieurs fichiers est ignoré ; le nom d'un filtre chargé n'a plus d'accents corrompus.
- **Correctif** : la lecture d'un ancien fichier XML de configuration refuse les éléments imbriqués sur plus de 128 niveaux (erreur claire au lieu d'un débordement de pile sur un fichier corrompu).
- **Correctif** : les icônes avec transparence (32 bits) ou avec masque sont lues de façon fiable : GDI est vidé (`GdiFlush`) avant la lecture des pixels du bitmap des icônes de menu et de barre d'outils.
- **Correctif** : `DebugViewConsole` : les options `-q` (compteur de performance) et `-t` (onglets) étaient inversées.
- **Correctif** : un fichier de log suivi peut désormais être renommé (rotation) ou supprimé pendant qu'il est ouvert dans DebugView++.
- **Correctif** : un fichier chargé sans suivi affiche sa dernière ligne même sans retour à la ligne, et n'est plus gardé ouvert.
- **Correctif** : les fichiers UTF-16 et UTF-8 (avec BOM) sont désormais réellement suivis (les lignes ajoutées apparaissent), sans bloquer la capture pendant leur lecture ; le BOM n'est plus affiché.
- **Correctif** : la recherche des processus est instantanée, même avec des milliers de sources distinctes (par exemple une source UDP avec un port source différent par message).
- **Performance** : le filtre rapide « mot1 AND mot2 » est nettement plus rapide (le motif est évalué une fois par ligne au lieu d'une fois par caractère), et le filtrage lit le texte et le nom du processus sans construire un message complet (environ 6 fois plus rapide à la lecture).

## v1.31.8.0 — 2026-10-16

### Jeux d'icônes de la barre d'outils

- Le menu **View > Themes > Icon Set** permet de choisir le jeu d'icônes de la barre d'outils principale. Un jeu est un dossier contenant des fichiers `ID_*.ico` (par exemple `ID_FILE_OPEN.ico`), posé soit dans `res\` à côté de `Debugviewpp.exe`, soit dans `%LOCALAPPDATA%\DebugView++\res\`. Les icônes avec transparence (alpha 32 bits) sont prises en charge, ce qui convient au thème sombre.
- Le choix s'applique immédiatement, sans redémarrage, et est mémorisé. Une icône absente d'un jeu est remplacée par l'icône d'origine du même bouton ; **Default (built-in)** restaure les icônes d'origine. Le jeu actif est coché dans le menu.
- Si un même nom de jeu existe dans les deux emplacements, celui qui se trouve à côté de l'exécutable est utilisé. Seuls les dossiers comptent : un fichier du même nom ne masque pas un jeu.
- Noms de jeux : lettres ASCII, chiffres, espace et `- _ . ( ) +`, 64 caractères au plus ; les noms réservés de Windows (`CON`, `NUL`, `COM1`...) sont refusés. Un dossier dont le nom ne respecte pas ces règles n'est pas proposé dans le menu, qui liste au plus 64 jeux.
- Si le jeu demandé a disparu (par exemple sur un support amovible), les icônes d'origine sont utilisées sans message d'erreur ; le choix reste mémorisé et est retrouvé quand le jeu revient.
- Les trois choix de thème de couleurs (**Auto**, **Always Dark**, **Always Light**) sont regroupés dans le sous-menu **View > Themes > Color Theme**.

### Import d'un jeu d'icônes depuis une archive

- **View > Themes > Icon Set > Add from archive...** importe un jeu depuis une archive **ZIP** ou **7z** (bibliothèque libarchive). Seuls les fichiers `ID_*.ico` reconnus sont extraits : les chemins internes de l'archive sont ignorés, chaque fichier fait 1 Mio au plus et doit être un vrai fichier ICO, et le premier fichier d'un même nom est retenu.
- Le nom du jeu est celui du fichier d'archive. S'il est invalide ou déjà pris, la boîte **Add icon set** (compatible thème sombre) demande un autre nom : le bouton OK reste désactivé tant que le nom n'est pas valide et libre.
- Le jeu est installé à côté de l'exécutable si ce dossier est inscriptible, sinon dans `%LOCALAPPDATA%\DebugView++\res\`, puis appliqué immédiatement. Il n'est jamais écrit à moitié : extraction dans un dossier temporaire, puis renommage.
- Une archive partielle est acceptée (message « N of M icons imported ») ; une archive chiffrée, illisible ou sans icône reconnue est refusée avec un message, sans rien créer.
- L'import s'exécute en arrière-plan : l'interface reste réactive et fermer la fenêtre n'est jamais bloqué par un import en cours.

### Correctifs

- **Correctif** : la liste d'images de la barre d'outils n'était jamais libérée à la fermeture.
- **Correctif** : au démarrage, la fenêtre est repositionnée avant la création des contrôles, ce qui évite un second recalcul de la disposition visible (fenêtre ou vue qui « saute » à sa place).
- **Correctif** : la bande derrière les onglets de vues redevenait blanche en thème sombre après un message système de changement de réglages (par exemple émis par l'Explorateur, comme un changement de fond d'écran) ; le thème sombre est maintenant réappliqué juste après.

### Compilation

- libarchive 3.8.9 est fournie par vcpkg (manifeste `vcpkg.json`, triplet `x64-windows-static`). Le `CMakeLists.txt` choisit lui-même le toolchain vcpkg ; voir la section Build de `CLAUDE.md`. Le premier configure compile zlib, liblzma et libarchive (environ 5 minutes).

## v1.31.7.0 — 2026-10-09

### Instance unique

- Lancer DebugView++ alors qu'une instance est déjà ouverte ne crée plus une seconde fenêtre : l'instance existante est restaurée (si minimisée) et ramenée au premier plan.

### Thème sombre — barre d'outils

- **Correctif** : les boutons de la barre d'outils principale (Open, Save, Pause, Stop Capture...) affichaient un fond bleu clair natif Windows au survol en thème sombre ; les boutons bascule persistants (ex. Clock Time) gardaient ce même bleu natif à l'état coché. Les deux utilisent désormais des couleurs du thème sombre avec coins arrondis (gris neutre au survol, bleu-gris plus clair à l'état coché).

### Thème sombre — correctifs complémentaires

- **Correctif** : le thème sombre pouvait rester figé en clair après un rechargement natif du moteur de styles visuels Windows (`WM_THEMECHANGED` — reprise de veille, reconnexion RDP, fin d'initialisation au logon) sans que la couleur système n'ait réellement changé ; le ré-appliquage complet aux vues et contrôles était sauté à tort dans ce cas.
- **Correctif** : la boîte **What's New** (notes de version) ne suivait pas du tout le thème sombre — RichEdit, barre de titre, scrollbar et bouton **Fermer** restaient en clair quel que soit le thème actif.

### Onglets de vues

- **Largeur des onglets** : un onglet fermable fait au moins 100 px (mis à l'échelle du DPI) et s'élargit avec son texte, au lieu de l'ancienne heuristique (largeur naturelle × 3). L'onglet **+** garde une largeur carrée fixe, indépendante du texte, et son glyphe (désormais ✚) est dessiné en noir ou blanc pur plutôt qu'en gris atténué d'onglet inactif.
- Le marqueur « * » d'onglet modifié a été retiré, et la disposition des onglets est correctement repeinte après un changement.
- **Correctif** : glisser un onglet ne peut plus déplacer l'onglet permanent **+** hors de la dernière position.

### Thème sombre — boutons et barres

- **Correctif** : les boutons (`Clear`, `Suivant`, `Précédent`...) de la barre de filtre et de la boîte Rechercher avaient une bordure quasi blanche en thème sombre ; ils sont maintenant entièrement dessinés (fond, bordure, texte, focus clavier).
- Les barres (barre d'outils, ReBar, barre d'état) ont une teinte « surélevée » distincte du fond du contenu.

### Thème clair

- **Correctif** : en thème clair, le fond du ReBar et des boîtes Rechercher/Filtre restait gris ou lavande natif Windows ; il est maintenant blanc. La poignée de redimensionnement inutile de ces boîtes a été retirée.

### Rechercher et filtres

- **Correctif** : les boutons `Suivant` et `Précédent` de la boîte Rechercher affichent désormais leur état désactivé (texte atténué), et la touche Entrée ne contourne plus cet état — une course avec la temporisation de 150 ms pouvait la faire agir sur un résultat périmé.
- **Correctif** : le texte du filtre rapide n'est plus converti en caractères étroits avec perte (les caractères non ASCII sont conservés, y compris pour la validation de l'expression régulière) ; le texte des cases à cocher désactivées est atténué.

### Robustesse

- **Correctif** : la boîte **What's New** ne plante plus si sa ressource est introuvable ; deux titres consécutifs et le retrait d'un tableau ne contaminent plus les paragraphes suivants.
- **Correctif** : la file des messages entrants est bornée (200 groupes) quand l'affichage est en pause, pour limiter la mémoire sous un fort volume de logs.
- **Correctif** : en thème **Contraste élevé** personnalisé, la couleur du texte remplace celle de l'ombre des boutons quand celle-ci n'atteint pas un contraste de 3:1 avec le fond.
- Corrections internes sans effet visible : destructeurs des clients d'exécuteur, macro d'assertion, spécificateurs de format `%lu`, comparaisons signées/non signées, initialisations de structures Win32, chargement de `uxtheme.dll`.

### Changelog en anglais

- Le changelog est désormais disponible en anglais ; la boîte **What's New** affiche automatiquement la version française ou anglaise selon la langue d'affichage Windows de l'utilisateur.

## v1.31.6.0 — 2026-09-11

### Thème sombre — Phase 2 (ReBar et boutons)

- **Boutons et cases à cocher** de la barre de filtre et de la boîte Rechercher désormais thémés en sombre : `Clear`, `Suivant`, `Précédent`, ainsi que les cases à cocher Quick Filter (Exclude, Highlight, Token, Track, Stop), avec états survolé, pressé et focus clavier cohérents.
- **Fond du bandeau ReBar** (conteneur de la barre de filtre et de la boîte Rechercher) désormais sombre, ainsi que les légendes **"Find: "/"Filter: "**.
- **Fond propre** de la barre de filtre et de la boîte Rechercher (zone entre les contrôles) également thémé, sans zone claire résiduelle.
- **Barre d'état** (status bar) désormais sombre : texte et fond de chaque panneau rendus en owner-draw (`SBT_OWNERDRAW`/`WM_DRAWITEM`), y compris le fond entre les panneaux et la zone de redimensionnement, sans flash clair lors des rafraîchissements.
- **Fond du chrome ReBar** (marges entre bandes, gouttière des légendes "Filter: "/"Find: ") désormais sombre — n'était plus couvert par le fond de bandeau seul, corrigé via une interception dédiée du fond du contrôle.
- **Correctif** : la vue de logs n'affichait plus aucune ligne (régression introduite par le rendu owner-draw de la barre d'état) — le gestionnaire de dessin de la barre d'état interceptait par erreur tous les messages de dessin des lignes, y compris ceux de la vue de logs.
- **Barre de menu** (`File`, `Log`, `View`, `Options`, `Help`) désormais lisible en thème sombre — le texte restait noir car le contrôle de barre de menu dessine lui-même ses items et ne fixait jamais explicitement sa couleur de texte pour l'état normal.
- **Bande d'onglets de vues** désormais sombre : fond et texte des onglets inactifs thémés.
- **En-tête de colonnes** de la vue de logs (`Line`, `Time`, `PID`, `Process`, `Message`) désormais sombre : fond et texte des libellés, jusque-là insensibles au thème car ce contrôle ignore les couleurs posées sur son contexte de dessin — corrigé par un rendu manuel complet lors du repaint.
- **Menu Thème regroupé** : les entrées Auto/Dark/Light, auparavant mélangées au menu **Options**, sont désormais dans un sous-menu dédié **View > Themes**, avec le reste des réglages d'affichage.
- **Onglet actif** de la bande d'onglets restylé en thème sombre, dans un esprit proche de l'Explorateur de fichiers Windows 11 : fond gris moyen distinct du fond général, sans biseau 3D clair, texte bien contrasté.
- **Correctif** : le texte de la barre d'état clignotait fortement (dans les deux thèmes) — le rafraîchissement périodique renvoyait la même valeur en continu, forçant un repaint inutile à chaque cycle d'inactivité de la boucle de messages.
- **Correctif** : le texte des lignes à fond de couleur généré dynamiquement (couleurs par processus, correspondance automatique de filtre) restait dans la couleur de texte fixe du thème — illisible quand ce fond était clair en thème sombre. La couleur du texte (noir ou blanc) est désormais calculée selon le contraste réel avec son propre fond.
- **Correctif** : les menus déroulants (`File`, `Log`, `View`, `Options`, `Help`) restaient figés au thème actif au démarrage de l'application, quel que soit le sens du changement effectué ensuite.
- **Correctif** : après un changement de thème à chaud, certains panneaux de la barre d'état restaient bloqués sur l'ancien rendu (fond et texte).
- **Correctif** : en thème forcé **Light** sur un OS en Dark, les menus déroulants (`File`, `Log`, `View`, `Options`, `Help`) restaient rendus en sombre — l'API privée utilisée ne suffisait pas à empêcher un popup de suivre le thème de l'OS, corrigé en utilisant le mode dédié `PreferredAppMode::ForceLight`.
- **Correctif** : les légendes **"Find: "/"Filter: "** du bandeau ReBar gardaient un fond blanc résiduel en thème sombre — leur fond de légende était figé au moment de leur création (avant le premier rafraîchissement de thème) et n'était pas mis à jour rétroactivement par le changement de couleur global du contrôle.
- Respecte toujours le mode **Contraste élevé** de Windows, y compris lors d'une bascule à chaud pendant l'exécution.

## v1.31.5.0 — 2026-09-10

### Thème sombre

- **Nouveau thème sombre** disponible via **Options > Theme**, avec 3 modes : **Auto** (suit le thème Windows), **Always Dark**, **Always Light**.
- Bascule **à chaud** sans redémarrage, y compris lors d'un changement de thème Windows en cours de session.
- Choix mémorisé et restauré au prochain démarrage.
- Couleurs adaptées dans les vues de logs, la barre de filtre et la boîte Rechercher, y compris pour le surlignage des filtres rapides (Quick Filter Highlight), sans jamais relancer le filtrage en cours.
- Barre de titre sombre sur Windows 11 (thème natif appliqué en best-effort selon la version de Windows).
- Respecte le mode **Contraste élevé** de Windows : celui-ci prend toujours le pas sur le thème choisi.
- Les couleurs personnalisées par processus (Process Colors) ne sont pas affectées par le changement de thème.

## v1.31.4.0 — 2026-09-09

### Boîte "What's New" — Corrections d'affichage et d'ergonomie

- **Caractères accentués** : correction de l'échappement Unicode RTF, les lettres accentuées (é, è, à...) s'affichent correctement au lieu d'un `?`.
- **Performance du défilement** : le défilement vertical est nettement plus fluide (formatage RTF optimisé, ligne par ligne).
- **Taille de police** : réduite pour rester cohérente avec le reste de l'interface.
- **Alignement du texte** : le contenu s'affiche désormais aligné en haut à l'ouverture, sans texte présélectionné.
- **Taille de la boîte mémorisée** : la fenêtre retrouve sa dernière taille à chaque ouverture.
- **Bouton "Fermer" centré** : reste centré horizontalement lors du redimensionnement de la boîte.

---

## v1.31.3.0 — 2026-09-08

### Boîte "What's New" — Notes de version intégrées

- Le **CHANGELOG** est maintenant embarqué dans l'exécutable comme ressource.
- Une boîte de dialogue **What's New** affiche le contenu du changelog, avec formatage : titres, texte gras, listes et code.
- Au démarrage, si la version installée est supérieure à la version précédemment enregistrée (sur les 3 premiers chiffres), la boîte s'ouvre automatiquement.
- Accessible à tout moment via le menu **Aide > What's New...**.
- La version vue est enregistrée dans le registre ; la boîte ne réapparaît pas jusqu'à la prochaine mise à jour.

---

## v1.31.2.0 — 2026-09-08

### Barre d'outils : contrôle de la capture

Deux nouveaux boutons ajoutés avant le bouton AutoScroll :

**Stop Capture** ⏹
- Arrête toutes les sources actives (Win32, Global Win32, Kernel) d'un seul clic. Un second clic relance la capture.
- Inscrit `<stopped>` / `<started>` dans le log à chaque changement d'état.

**Pause Display** ⏸
- Gèle l'affichage sans interrompre la capture. Les messages continuent d'arriver en arrière-plan.
- À la reprise, les lignes accumulées s'affichent instantanément, et une info-bulle indique le nombre de messages chargés.
- Inscrit `<display paused>` / `<display resumed>` dans le log.

---

## v1.31.1.0 — 2026-09-07

### Barre de filtrage rapide (FilterBar)

Nouvelle barre permanente « Filter: » dans la barre d'outils, à côté de la barre de recherche.

- **Champ texte** : expression régulière ECMAScript, insensible à la casse. Syntaxe `mot1 AND mot2` pour filtrer sur plusieurs termes simultanément.
- **Application différée** : 150 ms après la dernière frappe pour ne pas bloquer l'interface. Les cases à cocher s'appliquent immédiatement.
- **Cases à cocher** : Excl (exclusion), Highlight (surlignage), Token (coloration des mots), Track (suivi), Stop (arrêt au motif).
- **Track et Stop sont mutuellement exclusifs** : cocher l'un décoche automatiquement l'autre.
- **Par onglet** : chaque vue conserve son propre état, changé automatiquement lors du changement d'onglet.
- **Indicateur d'erreur** : fond rouge si la regex est invalide ; le dernier filtre valide reste actif.
- **Surlignage vert** pour le mode Highlight, distinct du jaune de la barre Find.
- **Persistance** : l'état complet (texte + cases) est sauvegardé par onglet entre les sessions.

### Barre de recherche (Find bar)

- **Recherche en temps réel** : se déclenche automatiquement pendant la saisie (150 ms de debounce).
- **Focus préservé** : le champ de saisie ne perd plus le focus lors de chaque occurrence trouvée.
- **Bouton X** : efface le texte et supprime immédiatement les surlignages.
- **Champ vide** : effacer le contenu supprime les surlignages sans bip.

### Gestion des onglets

- La barre d'onglets est **toujours visible**, même avec une seule vue ouverte.
- Onglet permanent **+** en fin de barre pour créer une nouvelle vue d'un seul clic.

### Raccourcis clavier

| Raccourci | Action |
|---|---|
| `Ctrl+A` | Sélectionner toutes les lignes filtrées |
| `Ctrl+C` | Copier la sélection (texte complet) |
| `Ctrl+Shift+C` | Copier uniquement les messages |
| `Ctrl+W` | Fermer l'onglet actif |
| `Ctrl+L` | Vider la vue |
| `Ctrl+P` / `Pause` | Pause / reprise de la capture |

### Numéro de version dans la barre de titre

Le numéro de version s'affiche dans le titre de la fenêtre (ex. `DebugView++ v1.31.2.0`) pour confirmer qu'un build est à jour.

---

## v1.31.0.0 — non publiée

### Nouveautés

- **Filtres PCRE2** : les expressions régulières des filtres utilisent PCRE2 au lieu de `std::regex`. Le lookbehind fonctionne : `(?<=id=)\d+` ne surligne que le nombre après `id=` (corrige #411), de même que le lookahead, les groupes nommés et les quantificateurs possessifs.
- Le filtrage est environ 3 fois plus rapide (150000 lignes en 60 ms au lieu de 200 ms).
- Un motif qui fait du backtracking sans fin ne fige plus la fenêtre : il compte comme « pas de correspondance ».
- Les motifs s'écrivent comme avant, sauf les rares différences entre les deux syntaxes. Un motif invalide est signalé à l'appui sur OK dans la boîte de filtre, avec la position du problème ; syntaxe PCRE2 : https://www.pcre.org/current/doc/html/pcre2syntax.html
- Le surlignage des filtres Token est insensible à la casse, comme le filtre lui-même.
- Le Quick Filter de cette branche utilise le même moteur PCRE2 que les filtres.

### Correctifs

- **Correctif** : après « Reset View to this line », l'horodatage relatif (colonne Time quand elle n'affiche pas l'heure) est relatif à cette ligne et repart à 0.000000 (corrige #282).

## v1.30.0.0 — 2026-10-18

### Nouveautés

- La configuration (`.dbconf`) et les fichiers de filtres sont enregistrés en JSON. Les fichiers des anciennes versions (XML) sont toujours lus : ils sont convertis au chargement et l'ancien fichier est conservé en `.archived`.

### Correctifs

- **Correctif** : la fenêtre se figeait à la réception d'un gros volume de messages de debug (2 millions de lignes prenaient 30 secondes) ; elle répond maintenant immédiatement.
- **Correctif** : `DebugViewConsole -u` plantait ; il envoie maintenant un message de test par défaut.

### Compilation

- boost n'est plus utilisé : la compilation ne le télécharge plus et les tests unitaires utilisent GoogleTest (récupéré par CMake à la configuration).
- Les releases se font avec `utils/release.py` (build propre, tag git, zip et release GitHub) ; voir le début du script.

## v1.22.0.0 — 2026-10-18

### Nouveautés

- Le message complet s'affiche dans une info-bulle au survol de la colonne Message (corrige #372).
- Les changements de filtres d'une vue s'annulent avec Ctrl+Z et se rétablissent avec Ctrl+Y (ou Ctrl+Shift+Z) quand le log a le focus, aussi dans le menu View : ajout d'un filtre avec Ctrl+E, Ctrl+I, Ctrl+H, Ctrl+K, exclusion de lignes, ajout de filtres de processus et boîte de filtre (corrige #278).
- **Thème sombre** (entrée simple **Options > Dark Theme**) pour le log : fond, texte, sélection et couleurs de correspondance sombres, en-tête et barres de défilement sombres, barre de titre sombre ; mémorisé entre les sessions. Le menu, la barre d'outils et la barre d'état restaient dessinés par Windows (corrige #368).
- **Note** : cette entrée simple est remplacée dans cette branche par le thème complet Auto/Dark/Light des versions 1.31.1.0 à 1.31.8.0 (menus, barre d'outils, barre d'état, onglets...) ; l'ancienne valeur de registre `DarkTheme` est migrée vers le nouveau réglage de thème.
- DebugView++ est sensible au DPI par moniteur (per-monitor DPI aware) : sur un moniteur avec mise à l'échelle (125 %, 150 %...), la fenêtre n'est plus étirée (floue) par Windows ; la police et les colonnes sont mises à l'échelle, et de nouveau quand la fenêtre change de moniteur (corrige #321). Les icônes de la barre d'outils ne sont pas encore mises à l'échelle.
- Appuyer sur Entrée dans la vue de logs envoie un Entrée au stdin des processus lancés par DebugView++ (fichiers batch avec `pause`, programmes qui attendent Entrée) (corrige #293).
- La ligne de commande d'un processus est écrite dans le log avec son message « has terminated » (corrige #401) ; nécessite Windows 8.1 ou plus récent.
- Documentation : `doc/views.md` (Views, filters and the log buffer) explique ce qu'est une vue, comment les filtres s'appliquent aux vues (et non au buffer en mémoire), et comment fonctionnent reset view, reset to line et clear view (corrige #316).

### Correctifs

- **Correctif** : déposer un fichier vide sur la fenêtre n'échoue plus ; il est suivi (tail) jusqu'à ce que du contenu apparaisse.
- **Correctif** : Copy View est plus rapide pour un gros log : quand les filtres ne sont pas modifiés dans la boîte, les lignes de la vue sont copiées au lieu de refiltrer tout le buffer (corrige #284).
- **Correctif** : la taille de l'historique (Log, History...) fonctionne : les plus anciens messages sont supprimés par blocs de 400 au-delà, et le réglage est mémorisé entre les sessions (corrige #409).
- **Correctif** : la largeur et l'ordre des colonnes modifiés par l'utilisateur sont enregistrés dans le dbconf (et dans les réglages) et conservés quand des colonnes sont affichées ou masquées (corrige #346).
- **Correctif** : DebugViewConsole (et DebugView++) peut s'exécuter comme service Windows : en session 0 le `DBWIN_BUFFER` global est identique au local, donc aucun second lecteur n'est créé (corrige #349).
- **Correctif** : la barre d'état affiche « Searching », « Found » ou « Not found » pour le texte recherché, dès le début et la fin de la recherche (corrige #366).

## v1.21.0.0 — 2026-10-18

### Nouveautés

- Nouvel argument de ligne de commande `/delay:<millisecondes>` pour ralentir volontairement chaque processus qui appelle `OutputDebugString` (corrige #400).
- Les messages UTF-8 sont décodés correctement (repli sur la page de code ANSI si l'UTF-8 est invalide) et un BOM UTF-8 initial est retiré, contribution de Shan Zhou (#425).
- Messages kernel : le pilote est maintenant chargé avec `NtLoadDriver` et placé dans `System32\drivers` (c'était `System32\driver`), un fichier pilote différent est remplacé, et les échecs donnent un message d'erreur clair, merci à x64bugreport (#413).
- Messages kernel : correction de messages perdus dus à la fréquence d'interrogation de 1 Hz et à un état de capture périmé au démarrage/arrêt, contribution de Jiahe Wang.

### Correctifs

- **Correctif** (#415) : les lignes de plus d'environ 2340 caractères étaient invisibles (GDI ne dessine pas de texte plus large que 32767 pixels) ; la sélection de texte dans ces lignes fonctionne aussi.
- **Correctif** (#301) : charger un fichier log DebugView++ ne remplace plus les noms de processus par le nom du fichier.
- **Correctif** : filtres wildcard : `?` correspond à exactement un caractère au lieu de pouvoir aussi ne correspondre à rien.
- **Correctif** : plantage quand un fichier suivi (tail) disparaît ou est tourné (rotation).
- **Correctif** : des lignes de fichiers Sysinternals et DebugView++ suivis étaient parfois analysées comme du texte brut (course au démarrage du lecteur de fichier).
- **Correctif** : lecture hors limites à la réception d'un message court d'un agent Dbgview.
- **Correctif** : course de données entre l'ajout/retrait de sources de log et le traitement des messages, et fuite de handle de processus pour les messages de sources retirées.
- **Correctif** : horodatages qui reculaient d'un jour après minuit dans les fichiers Sysinternals enregistrés avec un format régional US, ce qui échouait aussi pour les logs de plus d'un mois.

### Tests et compilation

- Tests plus fiables (les tests de tail ne dépendent plus de pauses fixes), contribution de Shan Zhou ; conversions `Str()`/`WStr()` plus strictes, qui n'impriment plus un pointeur au lieu du texte.
- Compilation : tous les avertissements du compilateur et de l'éditeur de liens sont des erreurs, les en-têtes tiers sont inclus en SYSTEM, des réglages vscode et des extensions recommandées ont été ajoutés, et la CI a été mise à jour.

---

## v1.20.0.0 — 2026-04-23

Nouvelles fonctionnalités :
- Support initial des messages provenant des applications **UWP**.
- Capture des messages **kernel** (mode verbose et pass-through).
- Nouvel argument ligne de commande `/tab:` pour sélectionner un onglet au démarrage.

Corrections :
- Les messages Unicode (UTF-16) étaient parfois corrompus selon la configuration Windows.
- La 5000e ligne n'était pas affichée dans la vue (régression depuis v1.9.0.28).

---

## v1.9.0.x — 2024 à 2026 (non publié sur GitHub)

Le développement a continué activement entre v1.9.0.28 et v1.20, mais sans release GitHub officielle. Les changements suivants ont été intégrés dans v1.20 :

- Capture des messages **kernel** : timestamps précis, mode verbose (désactivé par défaut), mode pass-through.
- Support du pilote `Dbgv.sys` embarqué directement dans l'exécutable.
- Correction : la **5000e ligne** n'était pas affichée dans la vue.
- Migration vers le **runtime statiquement lié** (corrige une régression depuis le passage à CMake).
- Nouvel argument **`/tab:<nom>`** pour sélectionner un onglet au démarrage.
- Permissions correctes pour les applications packagées (UWP).
- Amélioration de la précision des horodatages relatifs.
- Nombreuses corrections de warnings de compilation et refactoring CMake.

---

## v1.9.0.28 — 2024-02-24

Mise à jour de maintenance. Chaque archive ZIP contient désormais l'exécutable standard et la version compressée UPX.

---

## v1.9.0.24 — 2024-02-22

- Correction de la restauration de la géométrie de fenêtre.
- Configuration du chemin NuGet personnalisable en ligne de commande.

---

## v1.8.0.103 — 2020-11-19

- Mise à jour vers WTL 10.0.320.
- Corrections mineures d'avertissements de compilation.

---

## v1.8.0.95 — 2020-05-24

- Ajout du support **SendMessage**.
- Mise à jour vers WTL 10.0.10077.

---

## v1.8.0.86 — 2019-09-08

- Nettoyage du code avec clang-tidy.
- Correction d'un bug UDP : les chaînes contenant des caractères `\0` corrompaient les messages.

---

## v1.8.0.46 — 2019-05-14

- Correction d'un crash lors du rendu de surlignages hors écran.

---

## v1.8.0.34 — 2018-08-30

- Ajout des filtres regex **sensibles à la casse**.

---

## v1.8.0.33 — 2018-08-26

- Correction des conversions Unicode lors de la copie dans le presse-papiers.
- Correction d'un crash rare dans la barre de statut.
- Ajout de l'entrée de menu **Copy Messages** (colonne Message uniquement).
- Correction du comportement de `Ctrl+C` / `Ctrl+X`.
- Correction d'un bug de corruption mémoire.
- Lecture de très grands fichiers log sans blocage de l'interface.
- Correction de la détection des fichiers dont la taille diminue.
