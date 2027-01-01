# Utiliser MDHarbor

[Présentation](../../README.md) · [Formats Markdown](Markdown.md) · [Compétences du projet](Skills.md) · [Unreal MCP](UnrealMcp.md) · [Gestion des versions](SourceControl.md)

Dans Unreal Editor 5.9, ouvrez **Fenêtre → MDHarbor** ou exécutez `MDHarbor.Open` dans la console de l’éditeur. Pour ouvrir un document précis, ajoutez une espace et son identifiant à la commande.

Sur la page d’accueil vide, choisissez **Créer un document** ou **Importer du Markdown**. Appuyez sur `F1` pour rechercher une commande dans le **Guide rapide**. La recherche de feuilles apparaît après l’ajout du premier document.

MDHarbor crée les nouvelles bibliothèques dans `MDHarborDocs/`, à la racine du projet. Si seul l’ancien dossier existe, il reste utilisé. Si les deux existent, `MDHarborDocs/` est prioritaire.

## Trouver ou créer une feuille

1. Cliquez sur **+** au-dessus de l’arborescence de gauche pour créer un dossier ou un document. Survolez une ligne pour voir le responsable et l’état. Cliquez sur le titre du document ou utilisez `Ctrl+P` pour chercher un document ou une feuille. Séparez les mots par des espaces, choisissez avec les flèches et validez avec `Enter`.
2. Utilisez les onglets du bas pour changer de feuille. Un trait indique la feuille active et un point signale un brouillon. Faites défiler les onglets avec la molette ou les flèches. Le menu des feuilles affiche les noms complets. Le chargement en arrière-plan privilégie la dernière sélection. `Esc` ou une saisie dans la feuille précédente annule le changement.
3. En cours de modification, cliquez sur **+** à côté des onglets et saisissez un nom. Pour le changer, double-cliquez sur l’onglet, choisissez **Renommer** dans le menu contextuel ou appuyez sur `F2`. `Enter` valide et `Esc` annule. Un avertissement signale les doublons. Annuler la saisie conserve la nouvelle feuille. Le renommage préserve l’identifiant, le chemin Markdown, le brouillon et l’historique de modification.

**Plan** permet de rejoindre un titre. **Liens** regroupe liens, pièces jointes et historique. Sur un écran étroit, ouvrez **…** pour retrouver certaines commandes. Fermez un panneau flottant avec `Esc` ou en cliquant à l’extérieur. Le mode concentration masque les panneaux latéraux, les onglets et le pied de page. En bas à droite, réglez le zoom de 80 à 150 % et cliquez sur le nombre pour revenir à 100 %. Le zoom et la largeur de page concernent cette fenêtre. **Pleine largeur** enregistre la largeur du tableau dans la feuille.

### Modifier les feuilles en japonais et en anglais

1. En mode modification, ouvrez **▼** à côté du **+** dans la barre d’onglets du bas. Choisissez **Créer des feuilles en japonais et en anglais** et saisissez un nom commun, par exemple `Signal`. MDHarbor ajoute `Sheets/Signal.ja.md` et `Sheets/Signal.en.md`. Si l’un des fichiers ou des brouillons existe déjà, choisissez un autre nom.
2. Utilisez **JA** et **EN** en dehors de la zone de texte pour rédiger et enregistrer vous-même chaque traduction dans UE. Chaque feuille conserve son brouillon et son historique d’annulation. Vous pouvez renommer les onglets séparément.
3. Vous pouvez également passer d’une feuille existante à l’autre si le même document répertorie `Name.ja.md` et `Name.en.md` dans un même dossier. À l’ouverture du document, si la première feuille existe dans la langue de l’éditeur UE, MDHarbor privilégie cette version. Les liens et l’historique ouvrent toujours la feuille indiquée.

### Aperçu rapide

Appuyez sur `Ctrl+Shift+P` pour afficher la feuille active dans une fenêtre en lecture seule. Vous pouvez aussi faire un clic droit sur un onglet ou un document et choisir **Aperçu rapide**. Répétez l’opération pour comparer plusieurs feuilles côte à côte.

L’aperçu conserve une copie de la feuille à l’ouverture. Pour la feuille active, cette copie inclut les modifications non enregistrées. Les autres feuilles sont lues sur le disque. Si vous modifiez la même feuille dans la fenêtre principale, cliquez sur **Afficher le texte principal** pour reprendre une seule fois le texte validé, sans enregistrer. **Version enregistrée** ou `F5` recharge la copie sur disque. Seul cet aperçu change. Chaque fenêtre a sa propre recherche, son sélecteur de feuille et sa largeur de page. Fermer MDHarbor ferme tous les aperçus.

Utilisez **JA** ou **EN** en haut de l’aperçu pour lire la traduction enregistrée. Cliquez sur une référence de membre pour afficher ses détails dans ce même aperçu. **Rechercher les références** permet d’accéder aux occurrences publiées. La loupe sélectionne la ressource dans le navigateur de contenu. La fenêtre principale reste sur la feuille en cours de modification.

Utilisez **Retour** (`Alt+←`) et **Suivant** (`Alt+→`) pour parcourir les feuilles, les traductions et les références consultées. Chaque fenêtre conserve jusqu’à 20 entrées, y compris le brouillon tel qu’il était au moment de quitter la feuille. Si un lien échoue, l’affichage et l’historique restent intacts. `F5` charge la dernière version enregistrée. `Ctrl+F` lance une recherche dans l’aperçu actif. Appuyez sur `Esc` pour fermer la recherche, puis à nouveau pour fermer la fenêtre.

## Préférences

Cliquez sur la roue dentée ou appuyez sur `Ctrl+,` pour ouvrir les cinq onglets. `Esc` ramène au document.

- **Général et extensions** permet de régler le rechargement automatique et les extensions comme Mermaid pour votre compte dans ce projet. Vous pouvez régler séparément **Rechercher les mises à jour à l’ouverture d’une feuille** et le rechargement automatique depuis le disque.
- Dans **Apparence**, choisissez l’une des quatre palettes. Cliquez sur une couleur, saisissez une valeur comme `#126B86` et vérifiez l’exemple et les alertes de contraste. Cliquez sur **Appliquer le thème** pour enregistrer vos couleurs dans ce projet.
- Dans **Compétences IA**, cliquez sur **Vérifier l’état**. Consultez les **Fichiers** de chaque [compétence](Skills.md) pour l’import, l’export, Unreal MCP ou les références. Appliquez celle de votre choix à Codex, à Claude Code ou aux deux, puis ouvrez une nouvelle session. Vous pouvez aussi y activer ou désactiver les notifications de mise à jour au démarrage de l’éditeur.
- **Raccourcis** regroupe les commandes intégrées et celles des extensions. Appuyez sur `F1` pour rechercher une action par son nom ou une combinaison comme `Ctrl+Shift+7`.
- **Paramètres du projet** ouvre les pages du plugin consacrées aux blocs de code et aux aides à la saisie dans les paramètres du projet Unreal. Les modifications peuvent toucher toute l’équipe.

## Écrire dans la vue visuelle

Choisissez **Modifier** ou **Modifier le brouillon**, double-cliquez dans le texte ou utilisez le crayon en marge. Le sélecteur près des onglets donne accès à l’édition visuelle et aux modes **Source**, **Diviser** et **Aperçu**. En vue partagée étroite, la source peut apparaître au-dessus de l’aperçu. Il s’actualise après une pause de saisie. Les blocs intacts conservent leur Markdown d’origine. Utilisez la source pour contrôler le HTML personnalisé et les espaces.

- Tapez `/` dans un paragraphe vide. Filtrez, choisissez avec les flèches et validez par `Enter`. `Esc` ferme le menu. La requête disparaît après validation. En début de ligne, vous pouvez aussi taper `#`, `##`, `###`, `-`, `1.`, `[]`, `- [ ]`, `- [x]` ou `>` suivi d’une espace. Le texte composé avec un IME rejoint le brouillon après validation.
- `/details` insère une section repliable. Du titre, passez au corps avec `Enter` ou `Tab`. Revenez avec `Shift+Tab`. Dans le corps, `Enter` insère une ligne et `Ctrl+Enter` passe au paragraphe suivant. Le triangle change la vue actuelle. **Ouvrir par défaut** fixe l’état enregistré.

### Régler le texte et les espacements

- Sélectionnez plusieurs paragraphes ou éléments de liste à la souris ou avec `Shift` et les flèches. La barre de mise en forme apparaît à côté de la sélection ou en haut si la place manque. Sans sélection, `Ctrl+B` et `Ctrl+I` agissent sur le texte à venir. Fermer `**gras**`, `*italique*` ou `~~barré~~` applique le style.
- Faites un clic droit sur le texte ou appuyez sur `Shift+F10`, puis ouvrez **Mise en forme du texte**. Choisissez une commande avec `↑` et `↓`. Ouvrez un sous-menu avec `→`, revenez avec `←`, validez avec `Enter` ou quittez avec `Esc`.
- Sélectionnez quelques mots et réglez **Taille du texte** sur 130 %. La valeur 100 % rétablit la taille du paragraphe ou du titre. **Effacer la mise en forme** retire les styles de la sélection et conserve les liens et les titres.
- Dans **Interligne et espacement des paragraphes**, essayez un interligne de 1,5 et un espace de 8 px après le bloc. Le réglage s’applique au bloc entier, donc à tous les éléments d’une liste. Vous pouvez aussi sélectionner plusieurs blocs pour modifier leur alignement ou choisir **Réinitialiser l’espacement**.

### Déplacer un élément avec ses sous-éléments

- Cliquez sur **…** à côté de l’élément ou faites un clic droit sur sa puce ou son numéro. Un clic sur la case change l’état de la tâche. Changer les puces ou terminer des tâches dans le menu agit uniquement sur les lignes sélectionnées.
- Dans une liste à puces ou numérotée, `Tab` imbrique l’élément sous le précédent. `Shift+Tab` le remonte. Le premier élément ne peut être décalé sans parent. Le deuxième niveau s’affiche sous la forme A., B., C. Le Markdown conserve les marqueurs numériques.
- Placez le curseur sur l’élément parent. `Alt+↑` et `Alt+↓` le déplacent parmi les éléments du même niveau. `Ctrl+D` le duplique. Déplacement, duplication et retrait incluent les sous-éléments. **Ajouter un élément en dessous** crée un élément du même niveau que le parent après le dernier sous-élément.
- Dans un tableau, `Tab` change de cellule. Utilisez **Augmenter le retrait** et **Réduire le retrait** dans le menu de l’élément pour changer son niveau.

### Déplacer ou permuter des blocs entiers

- Survolez la marge gauche. **+** insère un bloc en dessous. Cliquez sur la poignée à points pour sélectionner le bloc entier ou faites-la glisser jusqu’au trait d’insertion. Un `Shift+clic` sur une seconde poignée étend la sélection jusque-là. Deux pressions sur `Ctrl+A` sélectionnent tous les blocs de la feuille.
- Pour un déplacement lointain, faites un clic droit sur la poignée et ouvrez **Déplacer ou permuter**. Allez au début ou à la fin de la feuille ou choisissez **Déplacer avant…** ou **Déplacer après…**. Recherchez le bloc par numéro, type ou mot dans l’aperçu. Sélectionnez le résultat pour effectuer le déplacement.
- Essayez de sélectionner deux blocs consécutifs, puis choisissez **Permuter avec 2 autres blocs…** dans ce menu. Repérez l’autre paire par ses numéros. Les deux plages doivent être de même longueur et ne pas se chevaucher. Les blocs intermédiaires restent en place. `Ctrl+Z` annule la permutation.

### Créer et modifier des liens avec Ctrl+K

- Collez une URL HTTP ou HTTPS pour insérer un lien dans le texte, même sur une ligne vide ou dans une cellule. Sélectionnez d’abord le texte à utiliser comme libellé. Le titre est proposé à partir de l’URL sans contacter le site.
- Sélectionnez du texte ou placez le curseur dans un lien, puis appuyez sur `Ctrl+K`. Choisissez **Dans le texte** ou, si l’option est disponible, **Carte** pour créer un bloc séparé. La commande `/linkcard` crée également une carte. Le crayon permet de modifier le titre et la description.
- `Ctrl+Shift+K` retire le lien en conservant le libellé. `Ctrl+Z` annule la modification.

### Importer du Markdown et des médias

Importez un fichier `.md` ou `.markdown` en UTF-8 ou en UTF-16 avec BOM. L’éditeur demande confirmation au-delà de 8 Mio. Vous pouvez annuler pendant la lecture. Placez les images dans `Attachments/` à côté du fichier, par exemple `![Flux](Attachments/flow.png)`. Consultez les [syntaxes et exemples](Markdown.md) pour l’alignement, les images HTML et les tableaux.

Dans Codex ou Claude Code, utilisez [`mdharbor-import`](Skills.md). Avec [Unreal MCP](UnrealMcp.md), vérifiez d’abord la destination et les pièces jointes. Indiquez l’identifiant du document avec `-AppendTo` pour ajouter une feuille, puis appliquez le plan vérifié avec `-Plan $plan -Apply`. Ajoutez `-IncludeAttachments` pour les images. Pour une correction ciblée, transmettez à `PatchSheet` la révision de `ReadSheet` et assez de contexte pour ne trouver qu’une occurrence.

- Déposez des images ou vidéos sur la ligne entre deux paragraphes. `Ctrl+Z` annule tout le dépôt. Dans la source, les fichiers s’insèrent au curseur ou après la sélection. Ils restent dans le brouillon jusqu’à l’enregistrement.
- Collez une image copiée dans l’Explorateur avec `Ctrl+V` ou utilisez `/image`. Elle remplace un paragraphe vide ou s’insère sous le paragraphe actuel. Les cellules acceptent aussi les images.

### Régler la taille et la position d’une image

- Sélectionnez une seule image. Les boutons d’alignement et **Ajuster à la largeur** de la barre d’outils agissent immédiatement lorsqu’ils sont visibles. Tirez une poignée latérale ou un coin inférieur, puis relâchez pour valider la taille. Ce geste remplace **Ajuster à la largeur** ou **Taille d’origine** par une largeur fixe en pixels. `Esc` annule le geste.
- Faites un clic droit sur l’image ou ouvrez **Image** pour modifier le chemin, la description, la largeur et l’alignement ensemble. `Tab` passe d’un champ à l’autre. **Appliquer** ou `Enter` valide le tout et charge la nouvelle image. Une pression sur `Ctrl+Z` annule l’ensemble. Avant validation, **Annuler**, `Esc` ou un clic à l’extérieur abandonne les changements.
- Gardez le chemin de l’image sur une seule ligne. Dans **Description**, utilisez `Shift+Enter` pour aller à la ligne ou collez plusieurs lignes. Pour un aperçu, utilisez une image PNG ou JPEG. Pour les images WebP et GIF, l’éditeur conserve le lien et affiche le nom du fichier.
- **Ajuster à la largeur** suit la largeur de la page ou de la cellule. **Taille d’origine** utilise les dimensions du fichier. Saisissez `320px` pour une largeur fixe (1 à 16384 px) ou `60%` pour une échelle relative à l’aperçu standard (10 à 300 %). Si l’aperçu fait 420 px de large, 60 % donne 252 px. Dans une vue étroite, l’image garde ses proportions et le réglage reste enregistré.
- Les images insérées, même dans un tableau, restent dans le brouillon jusqu’à l’enregistrement. Ouvrez **Images du brouillon** et cliquez sur **Enregistrer la feuille et les images**. Conservez la position relative du fichier Markdown et du dossier `Attachments/` au moment du partage, ou transmettez tout le dossier exporté. **Exporter la version enregistrée** exclut les brouillons. Si une image temporaire a été remplacée hors de l’éditeur, l’enregistrement s’arrête et le brouillon est conservé. Insérez à nouveau cette image.

### Activer les aperçus Mermaid

Cliquez sur la roue dentée et ouvrez **Préférences** → **Général et extensions**. Activez ou désactivez Mermaid pour votre profil. Le lien de configuration du diagramme ouvre les mêmes préférences. `/mermaid` insère un bloc de code. Les blocs `mermaid` et `mmd` restent lisibles et modifiables lorsque le rendu est désactivé.

1. Utilisez **Installer depuis le cache**, sélectionnez l’archive d’origine `mermaid-11.14.0.tgz` via **Choisir un fichier .tgz…** ou cliquez sur **Installer Mermaid…** pour autoriser le téléchargement depuis `registry.npmjs.org` si le cache est vide. Ouvrir une page ne lance aucun téléchargement.
2. Sous Windows, vous pouvez aussi double-cliquer sur [Install-Mermaid.bat](../../Install-Mermaid.bat). Il contrôle les fichiers installés et le cache npm local avant de proposer le téléchargement. Pour une installation hors ligne, déposez l’archive sur le fichier batch. Le fichier batch privilégie PowerShell 5.1, inclus dans Windows. En son absence, il utilise PowerShell 7 installé pour tous les utilisateurs. Node.js n’est pas nécessaire.
3. Vérifiez sans écrire avec `.\Install-Mermaid.bat -Check -NoPause`. Après une installation externe, choisissez **Revérifier** dans les préférences. En cas d’échec, sauvegardez hors du plugin le fichier différent, `LICENSE` ou `mermaid.min.js`, situé dans `Resources/ThirdParty/mermaid/`, puis réessayez. Consultez les [mentions tierces](ThirdParty.md).

Avant d’exécuter un script téléchargé, vérifiez sa provenance, sa signature éventuelle et son état de blocage dans les propriétés du fichier. `RemoteSigned` s’applique uniquement au processus enfant. Conservez la stratégie d’exécution du système.

Si le diagramme manque, consultez le message près du code. **Ouvrir les réglages des extensions** permet d’activer Mermaid ou d’installer le moteur de rendu. En mode édition, cliquez sur le numéro de ligne d’une erreur de syntaxe pour y accéder. Si l’aperçu ne démarre pas, choisissez **Réessayer**.

Le dernier diagramme valide reste visible en cas d’erreur de syntaxe. Corriger la source relance le rendu. Les navigateurs hors écran sont libérés après un délai. Lancez UE avec `-NoMDHarborMermaid` pour désactiver le rendu durant cette session.

## Modifier les tableaux

Dans **Tableau**, choisissez le nombre de lignes et de colonnes, en-tête compris. Ajustez la grille avec les flèches, basculez la pleine largeur avec `Space` et insérez avec `Enter`. Utilisez `/table` pour un petit tableau.

### Sélectionner quatre cellules

1. Dans un tableau d’au moins trois lignes et trois colonnes, cliquez sur `B2` et saisissez du texte. Cliquez sur **Sélectionner** ou appuyez sur `Esc` pour quitter la saisie. **Modifier** permet de la reprendre.
2. Faites glisser le pointeur de `B2` à `C3`. L’adresse `B2:C3` couvre quatre cellules. Un trait au bord des en-têtes signale leur position. Un fond coloré indique que toute la ligne ou colonne est sélectionnée.
3. Choisissez **Ligne** pour les lignes 2 et 3, **Colonne** pour les colonnes B et C ou **Cellule** pour les quatre cellules. Dans une fenêtre étroite, ouvrez **Cellule** pour accéder aux autres commandes.

Pour garder la grille, choisissez **Cellule** → **Effacer uniquement le contenu** ou appuyez sur `Delete`. Si vous supprimez des lignes ou colonnes à partir d’une sélection partielle, le rouge indique la zone entière et un compteur précise combien de cellules disparaîtront hors de la sélection. Revenez en arrière, vérifiez la zone avec **Sélectionner les lignes d’abord** ou confirmez avec **Supprimer les lignes entières**. Le principe est le même pour les colonnes.

Même si vous sélectionnez des lignes ou des colonnes entières, la touche `Delete` efface uniquement leur contenu. La commande de suppression du menu de ligne ou de colonne supprime ces lignes ou colonnes sans confirmation. Si une cellule fusionnée élargit la sélection à d’autres lignes ou colonnes, vous devez confirmer la suppression. `Ctrl+Z` annule l’action.

### Parcourir, trier et saisir

- Cliquez pour saisir. `Tab` et `Shift+Tab` passent d’une cellule à l’autre. À la fin d’un tableau sans tri, `Tab` ajoute une ligne. Sous la grille, utilisez **Ajouter une ligne** ou **Ajouter une colonne**. `Enter` valide et descend en sautant les fusions verticales, jusqu’à la dernière ligne. Dans une liste ou du code, la touche insère une ligne. `Shift+Enter` revient à la ligne et `Ctrl+Enter` en cours de saisie ajoute une rangée.
- `Esc` sélectionne la cellule. Déplacez-vous avec les flèches et étendez avec `Shift+flèches`, par glissement ou par `Shift+clic`. `Enter` ou `F2` reprend la saisie. Annuler et rétablir ramènent à la cellule concernée. `Delete` efface les valeurs. `Ctrl+G` accepte `B38`, `B2:D8`, `A:C`, `2:8` et leurs variantes pleine chasse dans l’ordre affiché.
- Faites glisser le pointeur sur les numéros de ligne ou les lettres de colonne pour les sélectionner, même si la sélection existe déjà. Pour les déplacer, faites glisser la poignée à points près du numéro ou de la lettre et relâchez sur une destination visible. Un clic droit propose de dupliquer ou supprimer. Pour déplacer ou supprimer un en-tête protégé, désactivez d’abord son réglage dans **Ligne** ou **Colonne**.
- La première ligne peut rester visible. Pour un tableau large, choisissez **Première colonne en en-tête**. Les en-têtes dépassant 30 % de la zone visible ne sont pas figés. `Shift+molette` défile horizontalement. `PageUp` et `PageDown` défilent verticalement, avec `Shift` pour étendre.
- Les flèches d’en-tête alternent entre tri croissant, décroissant et ordre initial. Élément 2 précède Élément 10. Les valeurs vides viennent en dernier. Le tri ne change que l’affichage. Avant de modifier les lignes, de fusionner des cellules, d’échanger des valeurs ou d’ajouter des lignes par remplissage, choisissez **Rétablir l’ordre initial** ou **Appliquer cet ordre**. Ce dernier inscrit l’ordre visible dans la feuille. `Ctrl+Z` rétablit la vue triée.
- Sélectionnez au moins deux nombres pour afficher le nombre, la somme et la moyenne. Les en-têtes, vides et textes avec unités sont exclus.
- La recherche surligne toute la cellule fusionnée et indique la ligne trouvée. Sélectionnez le résultat ou appuyez sur `Esc` en cours de modification pour travailler dans cette cellule. Vérifiez les remplacements en masse des tableaux HTML dans la source.

### Insérer et déplacer

- Survolez **+** à côté d’un numéro de ligne ou d’une lettre de colonne pour voir le trait d’insertion. Cliquez pour insérer en dessous ou à droite. Maintenez `Shift` pour insérer au-dessus ou à gauche. Même sur plusieurs lignes, **Ligne** → **Insérer 1 ligne en dessous** en ajoute une seule. Pour en insérer autant que la sélection, choisissez la commande précisant ce nombre. **Colonne** → **Insérer 1 colonne à droite** ou `Ctrl+Shift+J` ajoute une colonne.
- Sélectionnez une cellule, même fusionnée. **Ajouter** ou `Ctrl+Shift+M` ajoute un élément, par exemple une image, à la fin sans remplacer le texte. Pendant la saisie, l’élément s’insère sous celui en cours.
- Avec une plage sélectionnée, `Shift+Space` sélectionne toutes les lignes concernées, `Ctrl+Space` toutes les colonnes concernées et `Ctrl+Shift+Space` tout le tableau. Déplacez les lignes avec `Alt+Shift+↑/↓` ou les colonnes avec `Alt+Shift+←/→`.

### Échanger deux plages par adresse

1. Dans un tableau d’au moins cinq colonnes et six lignes, sélectionnez `B2:C3`. Ouvrez **Échanger** → **Choisir la destination…**.
2. Saisissez uniquement l’adresse de la cellule en haut à gauche de la destination, `D5` ou `Ｄ５`. Dans l’aperçu, vérifiez que la source `B2:C3` et la destination `D5:E6` couvrent chacune deux lignes et deux colonnes.
3. Cliquez sur **Échanger** ou appuyez sur `Enter` pour échanger les valeurs. Chaque cellule conserve son alignement. `Esc` annule avant validation et `Ctrl+Z` annule après validation.

Pour une cellule ou une plage partielle, vous pouvez aussi faire glisser les points de la cellule en haut à gauche vers une cible visible. Pour déplacer des lignes ou colonnes entières, utilisez les points de l’en-tête. Dans les deux modes d’échange, les plages doivent tenir dans le même tableau et éviter les cellules fusionnées. Les en-têtes et les données ne peuvent pas être échangés entre eux.

### Fusionner et dissocier des cellules

1. Sélectionnez un rectangle comme `B2:C3` et cliquez sur **Fusionner**. Séparez en-têtes et corps. Les valeurs rejoignent la même cellule, ligne par ligne, de gauche à droite puis de haut en bas.
2. **Dissocier** rétablit les positions si le nombre de lignes de texte est inchangé. Sinon, le texte reste en haut à gauche. Un clic droit sur une plage permet de dissocier plusieurs fusions. Le format utilise les attributs HTML `rowspan` et `colspan`. Après la dernière séparation, un tableau compatible reprend la syntaxe à barres verticales. Les chevauchements et les tableaux exigeant plus de 2 048 cellules vides supplémentaires conservent le HTML initial.

### Redimensionner les lignes, les colonnes ou le tableau

- Faites glisser une bordure ou les traits en diagonale en bas à droite. Sélectionnez plusieurs lignes ou colonnes entières pour les redimensionner ensemble. Double-cliquez sur une bordure pour revenir au réglage automatique.
- Dans **Taille**, choisissez 25 %, 50 %, 75 % ou 100 % de la largeur, figez les largeurs actuelles en pixels ou affectez l’espace restant à une colonne. Un second clic sur le bouton de pleine largeur rétablit la largeur précédente. Vous pouvez aussi égaliser les largeurs, aligner les hauteurs sur la plus grande ligne sélectionnée ou saisir les dimensions exactes.
- La largeur du tableau se règle en pourcentage, celle des colonnes et la hauteur minimale des lignes en pixels. `Tab` change de champ sans valider. `Enter` ou **Appliquer** valide tous les champs ensemble. `Ctrl+Z` annule le tout. `Esc`, **Annuler** ou un clic en dehors du panneau abandonne les changements en attente.

### Remplir les cellules ou prolonger une série

- Le carré de remplissage disparaît pendant la saisie. Appuyez sur `Esc` pour sélectionner la cellule. Saisissez `Étape01` en B2 et `Étape02` juste en dessous en B3. Sélectionnez les deux cellules et tirez le carré en bas à droite jusqu’à la cellule vide B4 pour obtenir `Étape03`. Pour une série horizontale, placez les deux valeurs côte à côte. Une couleur d’avertissement signale les valeurs qui seront remplacées. Vérifiez la dernière valeur et les lignes ou colonnes ajoutées. Maintenez `Ctrl` au relâchement pour répéter, ou annulez avec `Esc`. Le double-clic remplit les vides selon les données voisines et s’arrête avant les valeurs existantes. Le glissement peut les remplacer.
- Dans **Remplir**, vérifiez la source, la destination et le nombre de remplacements. Sur une ligne, **Copier depuis le haut** reprend la ligne juste au-dessus. Sur plusieurs lignes, **Copier la première ligne vers le bas** reprend la première ligne de données sélectionnée. Le même principe s’applique aux colonnes de gauche à droite. Si la destination contient des valeurs et des cellules vides, ouvrez la commande de copie puis choisissez **Remplir les cellules vides uniquement** pour conserver les valeurs.
- Le remplissage vers la droite depuis une colonne entière préserve la ligne d’en-tête. Une source vide n’efface aucune valeur. Si vous sélectionnez `B2:C3`, `Ctrl+D` copie immédiatement B2:C2 vers B3:C3 et `Ctrl+R` copie B2:B3 vers C2:C3. Ouvrez **Remplir** pour vérifier les remplacements à l’avance.
- **Remplir** gère aussi les décimales et les chiffres pleine chasse. Les liens et codes mélangeant plusieurs largeurs de chiffres sont répétés tels quels. Dans une plage, `Ctrl+Enter` saisit en masse. Si des cellules sont déjà remplies, seules les vides sont visées par défaut. Vérifiez le nombre avant de valider. Les en-têtes sont conservés. Une annulation suffit.

### Échanger des données avec un tableur

Collez un rectangle d’au moins 2 × 2 valeurs séparées par des tabulations dans un paragraphe vide pour créer un tableau avec en-tête. Dans une cellule, le collage commence en haut à gauche et peut ajouter des lignes et colonnes. Une petite plage se répète si elle couvre exactement la sélection. Utilisez `Ctrl+C`, `Ctrl+X` et `Ctrl+V` pour les plages. **Cellule** → **Copier tout le tableau (tabulations)** copie le tableau dans l’ordre affiché avec le Markdown. Le menu contextuel permet de ne copier que le texte visible.

Dissociez les cellules avant de traverser une fusion par collage multiple ou remplissage. Vous pouvez coller une valeur unique dans une cellule fusionnée sélectionnée. Un tableau étendu accepte jusqu’à 2 048 cellules. La limite est de 524 288 caractères collés et de 1 048 576 caractères générés par remplissage.

## Relier les documents à Unreal

- Dans le navigateur de contenu, faites un clic droit sur des ressources. Sous **MDHarbor**, choisissez **Ouvrir un document associé** puis la feuille et la ligne pour atteindre le paragraphe ou la cellule, y compris dans les brouillons.
- Choisissez **Insérer un lien ou créer un document** pour utiliser la feuille active, en choisir une autre ou créer un document depuis la sélection. Les liens existants sont réutilisés. Pour une seule ressource compatible, **Lier une propriété ou une fonction…** permet de choisir le membre avant la destination.
- Faites glisser des ressources, collez une référence copiée ou utilisez `Ctrl+Shift+A` ou `/asset`. Utilisez `/spec` pour créer un lien vers un document ou une feuille. Sélectionnez du texte et appuyez sur `Ctrl+K` pour le garder comme libellé. Dans une cellule, sélectionnez le passage ou appuyez sur `Esc` pour lier une cellule simple. Cliquez en lecture et utilisez `Ctrl+clic` en modification. **Liens** répertorie les références et permet de localiser les ressources dans le navigateur de contenu.
- Utilisez `/reference`, `/class`, `/property` ou `/function`. Choisissez un type C++ natif, un Blueprint ou un Data Asset. Filtrez par libellé, déclaration ou catégorie les propriétés visibles ou modifiables, les répartiteurs exposés et les fonctions appelables. Ouvrir une référence affiche sa déclaration et sa signature sans l’exécuter. **Rechercher les références** retrouve les autres feuilles et lignes. Configurez l’éditeur de code pour ouvrir une définition C++.
- Saisissez `/parameter` ou `/pin`, choisissez le propriétaire, puis une fonction et une entrée, une sortie ou une valeur de retour visible. Dans la liste des membres, cliquez sur **Broches** à côté de la fonction. `Esc` rétablit la recherche. Depuis un paramètre, ouvrez sa fonction ou son propriétaire. La recherche de références cible cette broche précise.
- `[Actor.GetActorLocation()](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation)` conserve son libellé en Markdown classique. Les cellules fusionnées utilisent des liens HTML. Le renommage préserve les libellés personnalisés. Les exemples de code et commentaires sont ignorés. Une ressource supprimée laisse un lien à corriger via **Choisir la cible**. Les anciens liens cassés ne bloquent pas les autres modifications. Les nouveaux restent en brouillon jusqu’à correction.

### Afficher les références Unreal dans le texte ou sur une carte

En lecture, les liens UE dans les paragraphes et les tableaux présentent le nom d’affichage disponible pour les identifiants générés. Les libellés personnalisés restent inchangés. Les identifiants d’origine sont conservés en édition et dans le fichier Markdown. Survolez-le pour afficher, selon les données disponibles, le nom d’affichage, le type ou la signature et la cible. Sur une ligne distincte, le nom d’affichage UE précède le libellé personnalisé éventuel. MDHarbor utilise les métadonnées disponibles sans charger la ressource pour obtenir son nom.

Si la référence occupe une ligne à elle seule, choisissez **Afficher sous forme de carte** pour garder le type et le chemin visibles. En mode modification, **Convertir en lien dans le texte** retire le marqueur `<!-- mdharbor:card -->` en fin de ligne. En lecture ou dans l’aperçu rapide, le changement est temporaire. Cet exemple affiche les étiquettes de l’acteur sur une carte.

```md
[Identification tags](ueasset:/Script/Engine.Actor#property/Tags) <!-- mdharbor:card -->
```

## Enregistrer, comparer et synchroniser

Le brouillon est enregistré après environ une demi-seconde de pause, toutes les cinq secondes de saisie continue, au changement de feuille ou à la fermeture. **Quitter l’édition** repasse en lecture et conserve le brouillon. **Abandonner le brouillon…** demande confirmation avant suppression. **Enregistrer** publie uniquement la feuille active, ses pièces jointes et ses métadonnées, puis repasse en lecture. Enregistrez les changements de **Détails du document** avant de partir, car ils sont distincts du brouillon du texte.

Ouvrez **… → Mise à jour des fichiers**. En lecture, `F5` recharge le fichier local. En mode édition, cette touche vérifie le fichier et propose une comparaison en cas de changement. **Rechercher des mises à jour** ne télécharge aucun fichier. **Quitter l’édition** conserve le brouillon. Enregistrez-le ou abandonnez-le avant d’obtenir la dernière version.

Dans les préférences, activez **Recharger automatiquement les modifications externes** pour actualiser la vue de lecture lors d’une modification sur disque. Si une autre fenêtre modifie ou supprime le brouillon, l’enregistrement automatique s’arrête. Ouvrez **Comparer**. La version du disque est à gauche et votre saisie à droite. Copiez le texte nécessaire avant de choisir **Abandonner mes modifications et recharger**. Comparez à nouveau si le fichier change pendant la consultation. **Retour** conserve la saisie.

Lorsque la gestion des versions est connectée, MDHarbor vérifie les mises à jour à l’ouverture d’une feuille. Si vous changez rapidement d’onglet, seule la dernière feuille sélectionnée est vérifiée. L’option **Préférences → Général et extensions → Rechercher les mises à jour à l’ouverture d’une feuille** est activée par défaut.

Une flèche vers le bas indique une mise à jour et un avertissement signale un conflit. Consultez l’état dans **Liens → Gestion des versions** ou choisissez **Rechercher des mises à jour** pour relancer la vérification. Git utilise le dernier état récupéré de la branche amont. Pour inclure les commits plus récents, lancez d’abord un fetch dans votre client Git. La vérification automatique n’affiche pas de notification. Si l’état est inconnu, relancez la vérification manuellement pour en savoir plus.

Avec Perforce, le fichier doit figurer dans la `View` du client et avoir déjà été synchronisé dans l’espace de travail. Si le chemin contient `*`, `#`, `@`, `%` ou `...`, utilisez votre client Perforce pour vérifier et synchroniser le fichier.

Avec Perforce ou Subversion, terminez la modification et traitez le brouillon avant de cliquer sur **Obtenir la dernière version**. Seul le fichier Markdown courant est actualisé. Avec Git ou un autre fournisseur, synchronisez dans votre client puis appuyez sur `F5`. Consultez la [gestion des versions](SourceControl.md) pour synchroniser le projet. Dans `MDHarborDocs/`, partagez `spec.json`, `Sheets/*.md` et les pièces jointes validées dans `Attachments/`. Gardez `.mdharbor_drafts/` en local. Sa suppression peut entraîner la perte de brouillons et de médias temporaires.

La fenêtre peut restaurer l’historique des huit dernières feuilles si le texte correspond. Les conflits, le traitement des médias, un gros fichier ou la fermeture de la fenêtre peuvent empêcher la restauration.

## Raccourcis clavier

Les exemples utilisent les touches Windows. Sous macOS, suivez les indications `Cmd` de l’éditeur. Les menus, les info-bulles et le guide affichent les mêmes touches. Appuyez simultanément sur les touches reliées par `+`. Les barres obliques séparent les variantes ou les actions dans l’ordre indiqué. Le contrôle actif détermine l’action. Dans un tableau, sélectionner des cellules et saisir du texte sont deux modes distincts.

| Touches | Action |
| --- | --- |
| `F1` / `Ctrl+,` | Rechercher un raccourci ou ouvrir les préférences |
| `Ctrl+P` | Chercher un document ou une feuille |
| `Ctrl+Shift+P` / `Ctrl+Shift+E` | Ouvrir un aperçu indépendant ou commencer à modifier |
| `Ctrl+\` | Afficher ou masquer l’arborescence |
| `Ctrl+Shift+O` | Afficher ou masquer le plan |
| `Ctrl+Shift+L` | Activer ou quitter la concentration |
| `Ctrl+=` / `Ctrl+-` / `Ctrl+0` | Agrandir, réduire ou réinitialiser le zoom |
| `Alt+←` / `Alt+→` | Reculer ou avancer |
| `Ctrl+PageUp` / `Ctrl+PageDown` | Feuille précédente ou suivante |
| `Ctrl+E` | Basculer la source et restaurer la sélection si le texte et la position correspondent |
| `Ctrl+Shift+1` / `Ctrl+Shift+2` | Changer la largeur de page ou afficher ou masquer la vue partagée source et aperçu |
| `F5` | Recharger ou comparer |
| `Ctrl+F` / `Ctrl+H` / `Ctrl+Shift+F` | Rechercher, remplacer ou chercher dans tout le document |
| `Enter` / `Shift+Enter` / `Esc` | Dans la recherche, résultat suivant, précédent ou fermeture. `F3` et `Shift+F3` naviguent aussi |
| `Ctrl+Z` / `Ctrl+Y` / `Ctrl+Shift+Z` | Annuler, rétablir ou autre raccourci pour rétablir |
| `Ctrl+B` / `Ctrl+I` / `Ctrl+Shift+X` | Gras, italique ou barré |
| `Ctrl+Shift+B` | Activer ou désactiver le code en ligne |
| `Ctrl+U` / `Ctrl+Shift+H` | Souligner ou surligner |
| `Ctrl+Shift+\` | Effacer la mise en forme de la sélection dans l’éditeur visuel |
| `Shift+F10` | Ouvrir le menu contextuel d’un champ de texte |
| `Ctrl+K` / `Ctrl+Shift+K` | Modifier un lien ou le retirer en gardant le texte mis en forme |
| `Ctrl+Shift+C` | Copier la sélection en Markdown |
| `Ctrl+↑` / `Ctrl+↓` / `Ctrl+Home` / `Ctrl+End` | Changer de paragraphe ou aller au début ou à la fin. Maintenir `Shift` pour sélectionner |
| `Alt+↑` / `Alt+↓` / `Ctrl+D` | Monter, descendre ou dupliquer le paragraphe ou l’élément de liste |
| `Ctrl+Alt+0` / `Ctrl+Alt+1` / `Ctrl+Alt+2` / `Ctrl+Alt+3` | Corps ou titres de niveaux 1 à 3 |
| `Ctrl+Shift+7` / `Ctrl+Shift+8` / `Ctrl+Shift+9` | Liste numérotée, à puces ou de tâches |
| `Enter` / `Shift+Enter` / `Ctrl+Enter` | Scinder le paragraphe, revenir à la ligne ou ajouter un paragraphe |
| `Shift+↑` / `Shift+↓` / `Alt+↑` / `Alt+↓` | Avec une poignée, étendre ou déplacer la sélection |
| `Ctrl+C` / `Ctrl+X` / `Ctrl+D` / `Ctrl+V` | Copier, couper, dupliquer ou remplacer les blocs par du Markdown |
| `Delete` / `Esc` | Supprimer les blocs ou effacer la sélection |
| `Tab` / `Shift+Tab` / `Enter` | Dans la source, indenter, désindenter ou poursuivre une liste ou citation. `Enter` sur un élément vide termine la liste |
| `Ctrl+G` / `F2` | Atteindre une plage ou modifier la cellule. `F2` renomme l’onglet actif |
| `Ctrl+Space` / `Shift+Space` / `Ctrl+Shift+Space` | Sélectionner toutes les colonnes de la plage, toutes ses lignes ou tout le tableau |
| `Ctrl+D` / `Ctrl+R` | Copier immédiatement vers le bas ou la droite. Vérifier les remplacements dans **Remplir** avant de copier |
| `Alt+Shift+←` / `Alt+Shift+→` / `Alt+Shift+↑` / `Alt+Shift+↓` | Déplacer les colonnes ou les lignes |
| `Ctrl+Shift+J` / `Ctrl+Shift+M` | Insérer une colonne à droite ou ajouter du contenu dans une cellule |
| `Ctrl+Shift+Enter` | Insérer un paragraphe sous le tableau |
| `Ctrl+S` | Enregistrer la feuille active et revenir en lecture |

[Étendre l’éditeur](Extending.md) · [Localisation](Localization.md) · [Exécuter les tests](Testing.md)
