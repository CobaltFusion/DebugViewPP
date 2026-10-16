# DebugView++ — Notes de version

## v1.24.0.0 — 2026-10-15

### Jeux d'icônes de la barre d'outils

- Le menu **View > Themes > Icon Set** permet de choisir le jeu d'icônes de la barre d'outils principale. Un jeu est un dossier contenant des fichiers `ID_*.ico` (par exemple `ID_FILE_OPEN.ico`), posé soit dans `res\` à côté de `Debugviewpp.exe`, soit dans `%LOCALAPPDATA%\DebugView++\res\`. Les icônes avec transparence (alpha 32 bits) sont prises en charge, ce qui convient au thème sombre.
- Le choix s'applique immédiatement, sans redémarrage, et est mémorisé. Une icône absente d'un jeu est remplacée par l'icône d'origine du même bouton ; **Default (built-in)** restaure les icônes d'origine.
- Si un même nom de jeu existe dans les deux emplacements, celui qui se trouve à côté de l'exécutable est utilisé.
- Les trois choix de thème de couleurs (**Auto**, **Always Dark**, **Always Light**) sont regroupés dans le sous-menu **View > Themes > Color Theme**.
- L'item **View > Themes > Icon Set > Add from archive...** importe un jeu d'icônes depuis une archive ZIP ou 7z : seuls les fichiers ID_*.ico reconnus sont extraits (chemins internes ignorés), sous un nom de jeu que vous pouvez choisir. Le jeu est installé à côté de l'exécutable si le dossier est inscriptible, sinon dans %LOCALAPPDATA%\DebugView++\res\, puis appliqué immédiatement. L'import s'exécute en arrière-plan et ne bloque ni l'interface ni la fermeture de la fenêtre.
- **Correctif** : la liste d'images de la barre d'outils n'était jamais libérée à la fermeture.
## v1.23.1.0 — 2026-10-09

### Instance unique

- Lancer DebugView++ alors qu'une instance est déjà ouverte ne crée plus une seconde fenêtre : l'instance existante est restaurée (si minimisée) et ramenée au premier plan.

### Thème sombre — correctifs complémentaires

- **Correctif** : le thème sombre pouvait rester figé en clair après un rechargement natif du moteur de styles visuels Windows (`WM_THEMECHANGED` — reprise de veille, reconnexion RDP, fin d'initialisation au logon) sans que la couleur système n'ait réellement changé ; le ré-appliquage complet aux vues et contrôles était sauté à tort dans ce cas.
- **Correctif** : la boîte **What's New** (notes de version) ne suivait pas du tout le thème sombre — RichEdit, barre de titre, scrollbar et bouton **Fermer** restaient en clair quel que soit le thème actif.

### Changelog en anglais

- Le changelog est désormais disponible en anglais ; la boîte **What's New** affiche automatiquement la version française ou anglaise selon la langue d'affichage Windows de l'utilisateur.

## v1.23.0.0 — 2026-09-11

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

## v1.22.0.0 — 2026-09-10

### Thème sombre

- **Nouveau thème sombre** disponible via **Options > Theme**, avec 3 modes : **Auto** (suit le thème Windows), **Always Dark**, **Always Light**.
- Bascule **à chaud** sans redémarrage, y compris lors d'un changement de thème Windows en cours de session.
- Choix mémorisé et restauré au prochain démarrage.
- Couleurs adaptées dans les vues de logs, la barre de filtre et la boîte Rechercher, y compris pour le surlignage des filtres rapides (Quick Filter Highlight), sans jamais relancer le filtrage en cours.
- Barre de titre sombre sur Windows 11 (thème natif appliqué en best-effort selon la version de Windows).
- Respecte le mode **Contraste élevé** de Windows : celui-ci prend toujours le pas sur le thème choisi.
- Les couleurs personnalisées par processus (Process Colors) ne sont pas affectées par le changement de thème.

## v1.21.3.0 — 2026-09-09

### Boîte "What's New" — Corrections d'affichage et d'ergonomie

- **Caractères accentués** : correction de l'échappement Unicode RTF, les lettres accentuées (é, è, à...) s'affichent correctement au lieu d'un `?`.
- **Performance du défilement** : le défilement vertical est nettement plus fluide (formatage RTF optimisé, ligne par ligne).
- **Taille de police** : réduite pour rester cohérente avec le reste de l'interface.
- **Alignement du texte** : le contenu s'affiche désormais aligné en haut à l'ouverture, sans texte présélectionné.
- **Taille de la boîte mémorisée** : la fenêtre retrouve sa dernière taille à chaque ouverture.
- **Bouton "Fermer" centré** : reste centré horizontalement lors du redimensionnement de la boîte.

---

## v1.21.2.0 — 2026-09-08

### Boîte "What's New" — Notes de version intégrées

- Le **CHANGELOG** est maintenant embarqué dans l'exécutable comme ressource.
- Une boîte de dialogue **What's New** affiche le contenu du changelog, avec formatage : titres, texte gras, listes et code.
- Au démarrage, si la version installée est supérieure à la version précédemment enregistrée (sur les 3 premiers chiffres), la boîte s'ouvre automatiquement.
- Accessible à tout moment via le menu **Aide > What's New...**.
- La version vue est enregistrée dans le registre ; la boîte ne réapparaît pas jusqu'à la prochaine mise à jour.

---

## v1.21.1.0 — 2026-09-08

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

## v1.21.0.0 — 2026-09-07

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

Le numéro de version s'affiche dans le titre de la fenêtre (ex. `DebugView++ v1.21.1.0`) pour confirmer qu'un build est à jour.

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
