# Utiliser MDHarbor avec Unreal MCP

Ouvrez le projet voulu dans Unreal Editor 5.9. Activez MDHarbor, le serveur Unreal MCP intégré et son registre de jeux d’outils. Utilisez une compilation Development Editor. Limitez l’écoute du serveur à l’adresse de bouclage. Ces exemples s’exécutent à la racine du projet avec Windows PowerShell 5.1 ou PowerShell 7. Consultez la [référence Markdown](Markdown.md) avant de créer du contenu.

> Les scripts de développement se trouvent à la racine du dépôt MDHarbor. Exécutez les exemples depuis `MDHarborSample.uproject` (./) dans un clone complet. [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

## Prévisualiser et importer un fichier Markdown externe

Commencez par un fichier `.md` ou `.markdown` en UTF-8. La marque d’ordre des octets UTF-8 est acceptée. Placez les images PNG, JPEG ou WebP locales dans un répertoire `Attachments` à côté du fichier. Pour `Factory floor.png`, utilisez `![Factory floor](Attachments/Factory%20floor.png)`. Pour `Café #1.png`, utilisez `![Map](Attachments/Caf%C3%A9%20%231.png)`. Conservez le vrai nom du fichier sur le disque. L’export conserve la graphie du lien. Les fichiers du répertoire sans lien dans le document restent intacts.

```powershell
$plugin = (Resolve-Path -LiteralPath './Plugins/MDHarbor').Path
$import = Join-Path $plugin '.agents/skills/mdharbor-mcp/scripts/Import-MDHarborMarkdown.ps1'
$projects = @(Get-ChildItem -LiteralPath . -File -Filter '*.uproject')
if ($projects.Count -ne 1) { throw 'Choose the intended Unreal project first.' }
$options = @{
    Path = './Incoming/Building.md'
    Folder = 'Systems'
    ExpectedProject = $projects[0].BaseName
    ExpectedProcessId = 0
}
$plan = & $import @options
$plan | Select-Object project, scope, operation, documentId, sheetId, ownerCount
$plan.attachments | ForEach-Object { Write-Output $_ }
```

Remplacez le fichier et le dossier par les vôtres. Omettez `Folder` pour cibler la racine de la bibliothèque. Utilisez `Title` pour remplacer le titre déduit du nom de fichier sans extension. Si plusieurs éditeurs sont en cours d’exécution, passez le PID voulu dans `ExpectedProcessId`. L’aperçu ne crée aucun document et ne copie aucun média en attente. En cas de conflit de noms, un nouvel identifiant est calculé en tenant compte du dossier.

Vérifiez la destination et chaque nom d’image. Exécutez la commande suivante **une seule fois** pour l’import vérifié. Omettez `-IncludeAttachments` pour une source uniquement textuelle. Ajoutez `-Open` pour accéder au document dès sa publication dans la session du projet.

```powershell
$result = & $import @options -Plan $plan -IncludeAttachments -Apply
$result | Select-Object applied, opened, documentId, sheets, attachments
```

Le client envoie du texte JSON et les seuls octets d’image explicitement approuvés. Le serveur n’accepte aucun chemin système arbitraire pour cette opération. La source reste en place. En cas d’expiration du délai, vérifiez d’abord l’identifiant approuvé avec `GetDocument`. Même si l’import réussit, le résultat peut indiquer `opened = false` si l’éditeur ne peut pas changer de document.

### Ajouter une feuille à un document existant

Sélectionnez avec `ListDocuments` l’identifiant d’un document publié. Utilisez `AppendTo` à la place de `Folder`. Cet exemple ajoute une feuille de texte seul au document que vous venez de créer.

```powershell
$more = @{
    Path = './Incoming/Notes.md'
    AppendTo = $result.documentId
    Title = 'Implementation notes'
    ExpectedProject = $options.ExpectedProject
    ExpectedProcessId = $options.ExpectedProcessId
}
$proposal = & $import @more
$proposal | Select-Object project, scope, documentId, sheetId
$proposal.attachments | ForEach-Object { Write-Output $_ }
```

Vérifiez le nom proposé pour la feuille et la liste des pièces jointes. Appliquez le même plan une seule fois. Si la nouvelle feuille contient des liens vers des images, ajoutez `-IncludeAttachments` à la commande suivante.

```powershell
$added = & $import @more -Plan $proposal -Apply
$added | Select-Object applied, documentId, sheetId
```

Les feuilles d’origine conservent leurs identifiants, leur ordre et leur contenu. Une modification en cours, un brouillon, une pièce jointe homonyme ou un manifeste modifié à l’extérieur empêchent l’ajout. Renommez les nouveaux médias en conflit et actualisez leurs liens dans la source. Toute modification du Markdown vérifié ou de la liste des noms d’images exige un nouvel aperçu. L’aperçu ne vérifie que les noms des images liées. Les octets des images sont lus au moment de l’application.

### Limites

- La taille maximale du texte est de 1 048 576 unités de code UTF-16. Les images sont limitées à 32 fichiers et à 4 Mio au total avant l’encodage Base64. Utilisez le sélecteur de fichiers de l’éditeur pour les médias plus volumineux et les vidéos.
- Utilisez les noms littéraux des fichiers locaux sous `Attachments/`. Le client accepte un seul niveau d’encodage en pourcentage UTF-8 dans le Markdown. Conservez le caractère `+` tel quel et évitez les signes de pourcentage encodés, les séparateurs de chemin et les caractères de contrôle. Ne suivez pas de liens symboliques et évitez les chemins de lecteur, les remontées vers les dossiers parents et les partages réseau. Les liens Markdown HTTP et HTTPS restent des liens.
- Les exemples de liens dans les blocs de code, le code en ligne et les commentaires ne créent aucune dépendance. L’import adapte les chemins des médias actifs à l’emplacement de la feuille. L’export les recalcule pour un fichier Markdown placé à côté de son répertoire de pièces jointes.

## Se connecter et vérifier le résultat

```powershell
Import-Module (Join-Path $plugin '.agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1')
$client = Connect-MDHarbor -ExpectedProcessId $options.ExpectedProcessId
$library = @{ Client = $client; Toolset = 'Library' }
$references = @{ Client = $client; Toolset = 'References' }
$document = @{ session = 'project'; documentId = $result.documentId }
$page = $document + @{ sheetId = $result.sheetId; offset = 0 }
$body = [Text.StringBuilder]::new()
do {
    $read = Invoke-MDHarborTool @library -Name ReadSheet -Arguments $page
    if (-not $read.ok) { throw $read.error }
    $null = $body.Append($read.markdown)
    $page.offset = $read.nextOffset
} while ($page.offset -ge 0)
$check = $document + @{ offset = 0 }
do {
    $issues = Invoke-MDHarborTool @library -Name ValidateLinks -Arguments $check
    if (-not $issues.ok) { throw $issues.error }
    $issues.items | Select-Object sheetId, line, label, reason
    $check.offset = $issues.nextOffset
} while ($check.offset -ge 0)
```

Pour les listes paginées, `offset` indique l’indice du résultat à partir de zéro et `limit` vaut de 1 à 100. Pour le texte, les positions et les limites se mesurent en unités de code UTF-16. Reprenez exactement `nextOffset` jusqu’à obtenir `-1`. Une page peut se terminer plus tôt pour préserver une paire de substituts. La numérotation des lignes commence à un.

### Trouver les commandes disponibles commençant par une barre oblique

Utilisez `Library.ListEditorCommands` pour lister les commandes actives dans la zone d’édition choisie. Chaque entrée de `items[]` fournit `command`, `aliases`, `label`, `description` et `owner`. Le propriétaire est `MDHarbor` ou l’identifiant d’une extension. Le simple inventaire des commandes n’appelle aucune fabrique de blocs.

```powershell
$catalog = @{ session = 'project'; surface = 'cell'; query = ''; offset = 0; limit = 50 }
do {
    $commands = Invoke-MDHarborTool @library -Name ListEditorCommands -Arguments $catalog
    if (-not $commands.ok) { throw $commands.error }
    $commands.items | Select-Object command, aliases, label, description, owner
    $catalog.offset = $commands.nextOffset
} while ($catalog.offset -ge 0)
```

## Créer des liens vers des types natifs, des membres Blueprint et des Data Assets

```powershell
$selection = @{ query = '/Script/Engine.Actor'; bNative = $true; bAssets = $false; limit = 1 }
$owners = Invoke-MDHarborTool @references -Name FindOwners -Arguments $selection
if (-not $owners.ok -or -not $owners.items.Count) { throw 'No matching owner.' }
$filter = @{ owner = $owners.items[0].owner; kind = 'property'; query = ''; limit = 10 }
$fields = Invoke-MDHarborTool @references -Name ListMembers -Arguments $filter
if (-not $fields.ok -or -not $fields.items.Count) { throw 'No exposed property.' }
$target = @{ target = $fields.items[0].target }
$link = Invoke-MDHarborTool @references -Name ResolveReference -Arguments $target
if (-not $link.ok) { throw $link.error }
$link | Select-Object markdown, target, kind, declaredBy, signature
$hits = Invoke-MDHarborTool @references -Name FindBacklinks -Arguments ($document + $target)
if (-not $hits.ok) { throw $hits.error }
$hits | Select-Object total, items

$pinFilter = @{ owner = 'ueasset:/Script/Engine.Actor#function/K2_GetActorLocation'; kind = 'parameter'; query = '' }
$pins = Invoke-MDHarborTool @references -Name ListMembers -Arguments $pinFilter
if (-not $pins.ok) { throw $pins.error }
$pins.items | Select-Object parameter, direction, functionTarget, markdown
```

Insérez le champ `markdown` renvoyé dans un paragraphe ou une cellule de tableau. Les propriétaires natifs utilisent `/Script/Module.Class`. Les Blueprints et les Data Assets utilisent des chemins d’objet comme `/Game/Example/BP_Bench.BP_Bench`. Le fragment identifie `#property/Name` ou `#function/Name`. Les caractères réservés des noms sont encodés en pourcentage. Le texte visible peut être traduit ou modifié séparément.

```markdown
[Actor](ueasset:/Script/Engine.Actor)
[Location getter](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation)
[Location result](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation/parameter/ReturnValue)
[Overlap event](ueasset:/Script/Engine.Actor#property/OnActorBeginOverlap)
[Bench cost](ueasset:/Game/Example/BP_Bench.BP_Bench#property/Build%20Cost)
```

Un répartiteur d’événements exposé est une propriété dont le champ `event` est activé. Les fonctions d’une interface native sont accessibles via la classe qui l’implémente. Le lien conserve la classe choisie dans `owner` et indique l’interface dans `declaredBy`, sauf si une classe déclare déjà la fonction. `editable` tient compte de la classe ou de l’instance choisie. Utilisez le nom public, ponctuation comprise, comme libellé. Une fonction Blueprint nommée `Is Ready?` a pour fragment `#function/Is%20Ready%3F`. Évitez de saisir les fragments à la main.

Le chemin de l’établi sert d’exemple. Reprenez les noms de réflexion fournis par l’éditeur. Un lecteur Markdown peut afficher le libellé même s’il ne sait pas ouvrir une destination `ueasset:`. Les outils consultent uniquement les métadonnées. Ils n’exécutent aucune logique Blueprint, n’appellent aucune fonction et ne révèlent aucune valeur d’instance.

## Jeux d’outils

Quand l’éditeur est occupé, UE 5.9 peut refuser explicitement une requête **avant** de l’exécuter. Le client attend jusqu’à 45 secondes par opération et ne réessaie `list_toolsets` et `call_tool` que s’il reçoit précisément cette réponse. Passez `-SlowTaskTimeoutSeconds 0` à `Connect-MDHarborProject` ou `Connect-MDHarbor` pour échouer immédiatement. Consultez `$client.SlowTaskWaits` pour connaître le nombre d’attentes. L’expiration d’un délai, une réponse perdue et un échec d’outil n’entraînent aucune répétition automatique. Vérifiez le document ciblé et sa révision actuelle avant de répéter une écriture.

Le [client PowerShell local](../../.agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1) initialise une session sur `http://127.0.0.1:18590/mcp`, vérifie l’identité du serveur, appelle `tools/list` et `list_toolsets`, puis passe par `call_tool` pour exécuter les commandes. Respectez les paramètres d’accès MCP de l’éditeur. Les noms courts du client correspondent aux jeux d’outils enregistrés ci-dessous.

| Nom court | Nom enregistré | Usage |
| --- | --- | --- |
| Library | `MDHarborMcp.MDHarborLibraryToolset` | Lire, valider, exporter et publier du Markdown |
| References | `MDHarborMcp.MDHarborReferenceToolset` | Examiner les métadonnées et suivre les liens dans les deux sens |
| Structure | `MDHarborMcp.MDHarborStructureToolset` | Parcourir les titres, tâches, tableaux, diagrammes et liens Unreal d’une même source |
| Verification | `MDHarborMcp.MDHarborToolset` | Tester l’éditeur réel dans un espace de travail temporaire |

Un client MCP direct peut envoyer ces paramètres à `tools/call` après l’initialisation.

```json
{
  "name": "call_tool",
  "arguments": {
    "toolset_name": "MDHarborMcp.MDHarborLibraryToolset",
    "tool_name": "DescribeLibrary",
    "arguments": { "session": "project" }
  }
}
```

Recherchez les erreurs de protocole et vérifiez `isError`. Analysez le texte de la réponse, puis décodez la chaîne JSON de `returnValue`. Le client PowerShell traite les deux niveaux. Vérifiez les champs `ok` et `error` avant d’utiliser les données renvoyées.

### Library

Tous les appels à la bibliothèque nécessitent une `session` explicite. Utilisez la valeur littérale `project` pour la bibliothèque de l’éditeur ou le jeton de la session de vérification en cours pour les documents temporaires. Les jetons inconnus ou expirés sont rejetés.

| Outil | Principaux arguments et comportement |
| --- | --- |
| `DescribeLibrary` | Confirmez le projet, le périmètre et les limites du texte et des médias avant l’envoi. Chaque entrée de `extensions[]` indique `id`, `enabled`, `registered` et `languages`. La disponibilité du navigateur se vérifie séparément. |
| `ListEditorCommands` | Réglez `surface` sur `document`, `inline` ou `cell`. Laissez `query` vide ou recherchez un nom, un `/alias`, un libellé traduit ou un mot-clé. Utilisez `offset` et `limit` comme pour `ListDocuments`. |
| `ListDocuments` | Envoyez `query` ou une chaîne vide. Renvoie les métadonnées et identifiants publiés. |
| `GetDocument` | Envoyez `documentId` pour obtenir les identifiants des feuilles dans l’ordre, les pièces jointes et les indicateurs de brouillon. |
| `ReadSheet` | Envoyez `documentId`, `sheetId` et, si nécessaire, les paramètres de pagination du texte. Une lecture complète inclut la révision. |
| `SearchText` | Envoyez `query` et `documentId`. Un identifiant vide cible toutes les feuilles publiées. La recherche dans la source inclut les exemples de code. |
| `ValidateLinks` | Envoyez `documentId`. Examinez les destinations non valides par feuille, libellé, ligne et motif. |
| `ExportMarkdown` | Envoyez `documentId`. Renvoie le Markdown combiné et les noms des pièces jointes après les traitements d’export, sans écrire de fichier. |
| `ImportMarkdown` | Envoyez `submission` avec `title`, `folder` et `markdown`. Demandez d’abord un aperçu. Pour l’appliquer, utilisez le `documentId` renvoyé comme `expectedId`, la `revision` reçue, `bApply: true` et les éventuelles entrées `media` avec le nom littéral `name` et les données Base64 dans `data`. |
| `ImportSheet` | Envoyez `documentId` avec la même structure `submission` sans `folder`. Appliquez le plan en utilisant le `sheetId` renvoyé comme `expectedId` et la `revision` vérifiée. |
| `PatchSheet` | Envoyez `documentId`, `sheetId`, `revision`, un texte littéral non vide `before` et son remplacement `after`. Vérifiez `line`, `offset`, `changed` et les longueurs. Répétez avec `bApply: true` pour enregistrer. |
| `PatchRanges` | Envoyez `documentId`, `sheetId` et un `patch` avec `revision` et 1 à 32 modifications par position croissante dans la source. Vérifiez l’aperçu, puis ajoutez `previewId` et `bApply: true` à ce même correctif pour le publier une seule fois. |
| `UpdateSheet` | Envoyez `documentId`, `sheetId`, le `markdown` de remplacement complet et `revision`. Demandez l’aperçu puis renvoyez avec `bApply: true`. |
| `OpenDocument`, `OpenSheet` | Naviguez dans l’interface du projet avec l’identifiant du document et, si besoin, la feuille choisie. Une modification en cours peut bloquer la navigation. |

Utilisez `PatchSheet` pour une petite correction ou pour remplacer une expression unique par `ResolveReference.markdown`. La casse, les espaces et les fins de ligne doivent correspondre exactement. Incluez assez de contexte pour repérer une seule occurrence, y compris lorsque le texte apparaît aussi dans un bloc de code. L’absence de résultat, les doublons ou les chevauchements provoquent un échec. Un `after` vide supprime seulement le texte trouvé.

Pour chaque modification, lisez toute la feuille en **un seul** appel. La limite par défaut est de 65 536. Relevez-la si nécessaire jusqu’au maximum indiqué. Préservez les passages inchangés, les fins de ligne et les libellés de liens. Une révision périmée, une modification en cours, un brouillon local ou un nouveau lien rompu empêchent la publication. Relisez et comparez tout document modifié avant de continuer. N’appliquez jamais un remplacement obsolète par-dessus le travail d’une autre personne.

### References

| Outil | Principaux arguments et comportement |
| --- | --- |
| `FindOwners` | Envoyez `query` avec éventuellement `bNative` et `bAssets`. Affinez la recherche si les résultats sont tronqués. |
| `ListMembers` | Envoyez `owner`, `query` et `kind` avec `all`, `property` ou `function`. Mettez `bIncludeInherited` à false pour obtenir uniquement les membres déclarés directement. Pour `kind = 'parameter'`, indiquez la cible complète du lien de fonction dans `owner`. Les résultats incluent `parameter`, `functionTarget` et `direction` (`input`, `output` ou `return`). |
| `ResolveReference` | Envoyez `target` sous forme de chemin d’objet ou de destination `ueasset:`. Renvoie un lien canonique et les métadonnées exposées. |
| `InspectMarkdown` | Envoyez `markdown` pour examiner les positions dans la source sans publier. Ajoutez `bResolve` pour les métadonnées. |
| `ListReferences` | Envoyez `session` et `documentId` pour les liens sortants. Ajoutez `bResolve` pour les détails de la page courante. |
| `FindBacklinks` | Envoyez `session`, `target` et `documentId`. Un identifiant vide étend la recherche à la bibliothèque. Un propriétaire inclut ses membres. Un membre limite la recherche à cette cible précise. |

Utilisez `InspectMarkdown` sur la chaîne source intacte avant toute modification. Chaque ligne fournit `syntax`, `owner`, `kind`, éventuellement `member` et un libellé lisible `caption`, même si `bResolve` vaut false. Les intervalles sont exprimés en UTF-16 à partir de zéro, borne de fin exclue. Extrayez `start…end` pour le lien entier, `labelStart…labelEnd` pour le libellé d’origine et `targetStart…targetEnd` pour la destination avec `ueasset:`. Ce dernier intervalle exclut les chevrons, les guillemets et les titres qui l’entourent. Lisez la sous-chaîne brute avant de la remplacer. Une cible normalisée peut différer de sa graphie initiale. Utilisez uniquement les positions d’une même révision de la source.

`ListReferences` et `FindBacklinks` regroupent les occurrences d’une même cible sur une même ligne. La ligne zéro représente une association manuelle au document. Les brouillons privés sont exclus sauf activation explicite de `bIncludeDrafts`.

### Structure

Utilisez `source = @{ session = 'text'; markdown = $body }` pour examiner une chaîne fournie sans lire les fichiers de la bibliothèque. Pour une feuille publiée, utilisez `source = @{ session = 'project'; documentId = $id; sheetId = $sheetId }` ou remplacez la session par un jeton de vérification actif. Fournir à la fois du texte en ligne et des identifiants de feuille provoque un échec. Ces outils laissent le document ouvert, les brouillons privés et le registre des assets inchangés.

Chaque résultat inclut l’empreinte `sourceId` du texte. Ajoutez-la à la prochaine `source` pour rejeter les identifiants de bloc et les positions obsolètes. Un nouvel aperçu de la structure sans empreinte lance une nouvelle vérification. Seule une lecture complète avec `Library.ReadSheet` fournit une révision utilisable pour modifier le texte.

| Outil | Principaux arguments et comportement |
| --- | --- |
| `Outline` | Envoyez `source` et `filter` avec `all`, `headings`, `lists`, `tables` ou `diagrams`. Chaque ligne conserve le `block` d’origine, la `line` numérotée à partir de un, le début absolu `start` et la fin exclusive `end`. `parentHeading` indique le titre parent le plus proche ou `-1`. |
| `ReadSection` | Envoyez `source` et `block`. Un titre inclut les sous-sections et les espaces avant le prochain titre de niveau égal ou supérieur. Avec `bBlockOnly`, lisez seulement la marque et le titre. Les autres blocs renvoient leur Markdown exact. `offset` et `nextOffset` sont relatifs au `start` renvoyé. |
| `ReadTableRange` | Envoyez `source`, le `block` du tableau et une `address` comme `B3`, `A1:C4` ou `A:B`. Examinez jusqu’à 100 coordonnées dans l’ordre de la source. Le tableau `cells` contient une seule fois l’origine de chaque fusion, même si la requête vise une cellule recouverte. |
| `ListTasks` | Envoyez `source` et éventuellement `bOpenOnly`. Les résultats comprennent l’indice de l’élément, la profondeur d’imbrication, l’état de la case et le texte. Les marqueurs Markdown littéraux fournissent aussi `checkOffset` et le caractère exact `checkText` entre crochets. |
| `ListSectionReferences` | Envoyez `source` et éventuellement un `block`. La valeur par défaut `-1` parcourt toute la feuille. Le résultat identifie le propriétaire et le membre, les intervalles de source, le bloc, le titre parent et l’`address` de la cellule pour les liens de tableau. Chaque occurrence est distincte. Transmettez une cible renvoyée à `References.ResolveReference` pour consulter les métadonnées de l’éditeur. |

Le filtre `diagrams` détecte les blocs délimités `mermaid` et `mmd` avec l’analyseur de langage de l’éditeur. `previewAllowed` vérifie la longueur de la source et les règles de configuration. Un résultat positif ne valide pas la syntaxe du diagramme et ne nécessite pas l’installation du moteur de rendu.

`ReadTableRange` renvoie le champ `text` décodé. Les séquences d’échappement et le HTML peuvent différer de la chaîne brute entre `start` et `end`. Lisez cette sous-chaîne d’origine avant toute modification. Un intervalle absent signifie que l’éditeur n’a pas pu repérer une cellule physique dans la source, par exemple dans une ligne Markdown incomplète.

Chaque appel traite au maximum 65 536 unités UTF-16 et 4 096 lignes physiques. Pour une suite de lignes contenant des barres verticales, le produit du nombre de lignes par le nombre maximal de barres par ligne augmenté de un ne doit pas dépasser 32 768 cellules. Les requêtes de structure sur les documents publiés et `PatchRanges` acceptent jusqu’à 128 feuilles et un manifeste de 512 Kio au maximum. Seul le corps Markdown choisi est demandé pour examen. Pour une source plus grande, utilisez `Library.ReadSheet` et examinez un extrait complet et autonome en mode `text`. Les positions sont relatives à cet extrait.

#### Repérer dans un tableau une propriété accessible par réflexion

Cet exemple commence par un document fourni en ligne. Il n’ouvre aucune fenêtre de l’éditeur et ne charge aucun type par réflexion.

```powershell
$structure = @{ Client = $client; Toolset = 'Structure' }
$example = @(
    '# Assembly', '', '- [ ] Confirm the overlap event', '',
    '| Step | Event |', '| --- | --- |',
    '| Enter | [Overlap](ueasset:/Script/Engine.Actor#property/OnActorBeginOverlap) |'
) -join [Environment]::NewLine
$source = @{ session = 'text'; markdown = $example }
$outline = Invoke-MDHarborTool @structure -Name Outline -Arguments @{ source = $source; filter = 'headings' }
if (-not $outline.ok -or -not $outline.items.Count) { throw 'The example needs a heading.' }
$source.sourceId = $outline.sourceId
$query = @{ source = $source; block = $outline.items[0].block }
$links = Invoke-MDHarborTool @structure -Name ListSectionReferences -Arguments $query
if (-not $links.ok -or -not $links.items.Count) { throw 'No Unreal link in the selected section.' }
$hit = $links.items[0]
$hit | Select-Object line, block, address, owner, kind, member
$cell = @{ source = $source; block = $hit.block; address = $hit.address }
$grid = Invoke-MDHarborTool @structure -Name ReadTableRange -Arguments $cell
if (-not $grid.ok) { throw $grid.error }
$grid.cells | Select-Object address, range, text, start, end
```

#### Examiner des modifications à plusieurs positions de la source

Utilisez `PatchRanges` lorsque deux tâches ou libellés contiennent les mêmes mots. Chaque `offset` se rapporte à la source initiale. Indiquez un `before` non vide respectant la casse, puis un `after` non vide ou explicitement `bDelete: true`. Les intervalles peuvent se toucher, mais ne peuvent ni se chevaucher ni scinder une séquence CRLF ou un caractère Unicode. L’exemple prévisualise les deux premières cases Markdown non cochées d’une feuille choisie avec les appels de bibliothèque ci-dessus.

```powershell
$sheet = $document + @{ sheetId = $result.sheetId }
$read = Invoke-MDHarborTool @library -Name ReadSheet -Arguments $sheet
if (-not $read.ok -or -not $read.complete) { throw 'Review a complete sheet first.' }
$tasks = Invoke-MDHarborTool @structure -Name ListTasks -Arguments @{
    source = @{ session = 'text'; markdown = $read.markdown }
    bOpenOnly = $true
    limit = 2
}
if (-not $tasks.ok -or $tasks.items.Count -ne 2) { throw 'Choose a sheet with two open tasks.' }
$edits = @(foreach ($task in $tasks.items) {
    if (-not $task.PSObject.Properties['checkOffset']) { throw 'No literal checkbox marker.' }
    @{ offset = $task.checkOffset; before = $task.checkText; after = 'x' }
})
$patch = @{ revision = $read.revision; edits = $edits }
$plan = Invoke-MDHarborTool @library -Name PatchRanges -Arguments ($sheet + @{ patch = $patch })
if (-not $plan.ok) { throw $plan.error }
$tasks.items | Select-Object line, text
$plan.edits | Select-Object line, offset, afterOffset, changed
```

Vérifiez les tâches choisies et les positions proposées. Pour appliquer les modifications, ajoutez `$patch.previewId = $plan.previewId` et `$patch.bApply = $true` puis appelez `PatchRanges` une fois avec les mêmes arguments. Toute modification de la liste ordonnée, du processus de l’éditeur, du périmètre ou de la révision invalide le plan. Une seule ancre incorrecte fait rejeter la requête entière. Relisez la feuille publiée avant toute nouvelle modification.

## Vérification sans interaction avec le bureau

Le [scénario de révision](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Workflows/Invoke-MDHarborReviewWorkflow.ps1) importe deux feuilles en japonais, modifie des passages choisis avec des jetons de révision et vérifie le Markdown exporté dans une bibliothèque temporaire. Suivez le [guide de vérification](Testing.md) pour exécuter ce scénario et les contrôles hors ligne de répartition des commandes.

Utilisez `RunScenario` pour un lot autonome. Il crée un environnement de test masqué, exécute 1 à 64 actions et libère l’espace de travail en cas de réussite ou d’échec. Une assertion en échec renvoie `failedAt` et interrompt le lot. L’appel refuse de reprendre une session existante.

```powershell
$fixture = @{ Client = $client; Toolset = 'Verification' }
$scenario = @{ fixture = 'blank'; actions = @(
    @{ op = 'type'; text = 'Ready to review' },
    @{ op = 'save' },
    @{ op = 'expect'; target = 'editing'; text = 'false' }
) }
$check = Invoke-MDHarborTool @fixture -Name RunScenario -Arguments $scenario
if (-not $check.ok) { throw $check.error }
$check | Select-Object closed, performed, actionsMs, peakMs
```

Les [contrôles de structure](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborStructureChecks.ps1) testent ces exemples avec des documents fournis en ligne et une bibliothèque temporaire. Exécutez-les séparément des contrôles basés sur une session.

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborStructureChecks.ps1"
```

`Describe` énumère les environnements de test, les noms d’action et les paramètres disponibles. `BeginSession` lance un éditeur isolé. `Perform` exécute 1 à 64 actions dans l’ordre et s’arrête au premier échec. `Inspect` renvoie l’état actuel et `EndSession` libère l’espace de travail. Une seule session peut être active à la fois. Utilisez le jeton renvoyé à chaque opération de bibliothèque pendant l’essai.

```powershell
$fixture = @{ Client = $client; Toolset = 'Verification' }
$start = Invoke-MDHarborTool @fixture -Name BeginSession -Arguments @{ fixture = 'blank'; bShowWindow = $false }
if (-not $start.ok) { throw $start.error }
$scope = @{ session = $start.session }
try {
    $preview = & $import @options -Session $start.session
    $trial = & $import @options -Session $start.session -Apply -IncludeAttachments -Plan $preview
    $trialDoc = $scope + @{ documentId = $trial.documentId }
    $trialPage = $trialDoc + @{ sheetId = $trial.sheetId }
    $trialRead = Invoke-MDHarborTool @library -Name ReadSheet -Arguments $trialPage
    if (-not $trialRead.ok) { throw $trialRead.error }
    $trialIssues = Invoke-MDHarborTool @library -Name ValidateLinks -Arguments $trialDoc
    if (-not $trialIssues.ok) { throw $trialIssues.error }
    $trialRead | Select-Object documentId, sheetId, length
    $trialIssues | Select-Object total, items
}
finally {
    Invoke-MDHarborTool @fixture -Name EndSession -Arguments $scope
}
```

### Tester l’éditeur visuel

Le jeu d’outils de vérification peut examiner une feuille importée dans la même bibliothèque temporaire. Terminez d’abord la modification initiale avec `preview`. `openSheet` accepte uniquement les identifiants de document et de feuille de cette session. Les documents de test sont limités à 12 feuilles de 65 536 unités UTF-16 chacune.

L’action `reference` exige dans `text` un propriétaire identifiable ou un membre exposé. Elle transmet le résultat d’une sélection unique au véritable rappel de modification. Utilisez `target = 'card'` sur un paragraphe vide pour tester la commande commençant par une barre oblique, ou `target = 'inline'` avec une position et une longueur pour conserver le texte sélectionné comme libellé. Pour les tableaux, sélectionnez une seule cellule avec `range` et utilisez `target = 'cell'`. Le texte existant devient le libellé. Une cellule vide reçoit le libellé standard. Les sélections multiples et les cellules contenant une image ou plusieurs lignes sont refusées.

L’essai autonome suivant utilise les paramètres de connexion et de jeux d’outils ci-dessus. Il crée un document temporaire, l’ouvre dans l’éditeur de vérification, crée un lien sur ses cinq premières lettres et vérifie que l’enregistrement rétablit le mode lecture. Une seconde étape change une expression dans la même feuille temporaire.

```powershell
$start = Invoke-MDHarborTool @fixture -Name BeginSession -Arguments @{ fixture = 'blank' }
if (-not $start.ok) { throw $start.error }
$scope = @{ session = $start.session }
try {
    $submission = @{ title = 'Navigation'; markdown = 'Actor location in world space.' }
    $request = $scope + @{ submission = $submission }
    $preview = Invoke-MDHarborTool @library -Name ImportMarkdown -Arguments $request
    if (-not $preview.ok) { throw $preview.error }
    $submission.expectedId = $preview.documentId
    $submission.revision = $preview.revision
    $submission.bApply = $true
    $demo = Invoke-MDHarborTool @library -Name ImportMarkdown -Arguments $request
    if (-not $demo.ok) { throw $demo.error }
    $steps = @(
        @{ op = 'preview' },
        @{ op = 'openSheet'; target = $demo.documentId; text = $demo.sheets[0].sheetId },
        @{ op = 'edit' },
        @{ op = 'reference'; target = 'inline'; text = 'ueasset:/Script/Engine.Actor'; index = 0; offset = 0; length = 5 },
        @{ op = 'expect'; target = 'contains'; text = '[Actor](ueasset:/Script/Engine.Actor)' },
        @{ op = 'save' },
        @{ op = 'expect'; target = 'editing'; text = 'false' }
    )
    $verified = Invoke-MDHarborTool @fixture -Name Perform -Arguments ($scope + @{ actions = $steps })
    if (-not $verified.ok) { throw $verified.error }
    $verified | Select-Object performed, actionsMs, peakMs, inspectMs, documentId, sheetId

    # A new read after saving supplies the current published revision.
    $sheet = $scope + @{ documentId = $verified.documentId; sheetId = $verified.sheetId }
    $old = Invoke-MDHarborTool @library -Name ReadSheet -Arguments $sheet
    if (-not $old.ok -or -not $old.complete) { throw 'Expected one complete sheet.' }
    $edit = $sheet + @{ revision = $old.revision; before = 'world space'; after = 'world coordinates' }
    $plan = Invoke-MDHarborTool @library -Name PatchSheet -Arguments $edit
    if (-not $plan.ok -or $plan.line -ne 1 -or $plan.applied) { throw 'Unexpected preview.' }
    $published = Invoke-MDHarborTool @library -Name PatchSheet -Arguments ($edit + @{ bApply = $true })
    if (-not $published.ok -or -not $published.applied) { throw 'The edit failed.' }
    $new = Invoke-MDHarborTool @library -Name ReadSheet -Arguments $sheet
    if (-not $new.ok -or $new.markdown -cne $old.markdown.Replace($edit.before, $edit.after)) { throw 'Unexpected content.' }
    $new | Select-Object sheetId, markdown
}
finally {
    Invoke-MDHarborTool @fixture -Name EndSession -Arguments $scope
}
```

Un lot réussi indique le temps de travail synchrone de l’éditeur dans `actionsMs`, l’action la plus lente dans `peakMs` et `peakIndex` et le temps de capture de l’état dans `inspectMs`. Ces mesures excluent la planification HTTP, la sérialisation et le rendu du navigateur en attente. Un lot en échec s’arrête immédiatement. Les actions précédentes restent disponibles pour examen.

Exécutez les [contrôles d’interaction](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1) puis les [contrôles de bibliothèque](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLibraryChecks.ps1). Choisissez `-Language ja` pour un texte de test japonais ou `en` pour l’anglais. Les tests vérifient les libellés et tableaux du Markdown exporté. PowerShell 7 vérifie aussi leur rendu avec `ConvertFrom-Markdown` sans ouvrir d’URL. Le pilote d’interaction teste les gestionnaires Slate de saisie, de composition et de dépôt de fichiers. Il n’automatise ni la méthode de saisie du système ni l’Explorateur de fichiers.

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1" -Language en
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLibraryChecks.ps1"
```

### Vérifier les modifications d’un tableau sans ouvrir de fenêtre

Utilisez les données de test `table` avec `RunScenario`. Sélectionnez la source avec `range` et indiquez à `exchange` la cellule supérieure gauche de la destination. En déplaçant `A2:B2` vers `B2`, vous obtenez `Board` en `A2`, puis `Box` et `Cut` en `B2:C2`.

```powershell
$fixture = @{ Client = $client; Toolset = 'Verification' }
$scenario = @{ fixture = 'table'; actions = @(
    @{ op = 'range'; target = 'A2:B2' },
    @{ op = 'exchange'; target = 'B2' },
    @{ op = 'expect'; target = 'range'; text = 'B2:C2' },
    @{ op = 'range'; target = 'A2' },
    @{ op = 'expect'; target = 'selection'; text = 'Board' },
    @{ op = 'size'; target = 'column'; text = '176' }
) }
$check = Invoke-MDHarborTool @fixture -Name RunScenario -Arguments $scenario
if (-not $check.ok) { throw $check.error }
$check | Select-Object closed, performed, actionsMs
```

- Pour `row` ou `column`, réglez `target` sur `beforegroup` ou `aftergroup` pour insérer, avant ou après la sélection, autant de lignes ou de colonnes vides que vous en avez sélectionnées.
- Délimitez une plage avec `range`. Pour sélectionner les lignes ou colonnes qui la traversent, utilisez `row` ou `column` avec `target = 'select'`. Sur une cellule simple ou fusionnée, `cellMode` accepte `edit` et `select`. Vérifiez `cellEditing` avant la saisie.
- `sort` trie sur la colonne où se termine la sélection. Pour `target`, choisissez `ascending`, `descending`, `clear` (ordre initial) ou `apply` (inscrire l’ordre affiché en une seule modification annulable). Contrôlez `sortColumn` et `sortDirection` avec `Inspect` ou `expect`. Ces deux champs sont vides en l’absence de tri temporaire.
- Avec `fill` ou `repeat`, indiquez la cellule finale dans `target`. Ajoutez `text = 'blanks'` pour remplir uniquement les cellules vides du tableau existant.
- Pour `size`, choisissez dans `target` la dimension à régler. `row` définit la hauteur minimale de 32 à 812 px, `column` la largeur de 72 à 1216 px, marges intérieures comprises, et `percent` la largeur du tableau de 20 à 100 %. Dans `text`, indiquez un entier sous forme de chaîne ou `auto`. Avec `fit`, `column` occupe l’espace restant et `fixed` conserve les largeurs en pixels.
- Sélectionnez une cellule puis utilisez `cellBlock` avec `target = '/h2'` pour ajouter un titre à la fin. Seules les commandes intégrées locales compatibles avec les cellules sont acceptées. Les sélecteurs, les appels aux extensions et les tableaux imbriqués sont exclus.
- Avec `web`, indiquez un `index` de bloc et `target = 'card'` ou `'inline'`. Passez l’adresse HTTP(S) dans `text` et éventuellement `offset` et `length` pour le texte sélectionné. Omettez `text` pour convertir un lien entier. Sur une carte, attribuez à `target` la valeur `title`, `description` ou `address` pour modifier le champ. Cette action n’utilise ni le réseau ni le presse-papiers.
- Pendant une session, `Inspect` renvoie `fillColumn` (vide si non défini), `widthPercent`, `columnPixels` et `rowPixels`. Une valeur de zéro pixel indique qu’aucune dimension commune n’est disponible.

### Vérifier séparément la source et le rendu Mermaid

Les contrôles d’interaction insèrent `/mermaid`, modifient la source, l’enregistrent et la rouvrent. Le résultat indique séparément `mermaid.source` et `mermaid.rendering`. Dans l’espace masqué par défaut, le rendu est marqué `skipped` avec le motif `hidden`.

Ajoutez `-Visible` pour autoriser une fenêtre de vérification qui ne prend pas le focus sur l’écran principal. Le script attend la fin du chargement de l’aperçu facultatif. S’il reçoit `unavailable` ou `installing`, il vérifie que l’éditeur de secours peut toujours enregistrer le code et consigne le motif de l’omission du rendu. Une erreur inattendue, un dépassement de délai ou la perte du moteur pendant le test de rendu font échouer le contrôle. Utilisez `-Visible -RequireMermaid` pour exiger la reprise après une erreur de syntaxe, le changement de thème, le suivi des révisions et le rafraîchissement dans les modes édition et lecture.

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1" -Visible -RequireMermaid
```

Suivez le [guide de l’éditeur](Guide.md) pour installer et activer l’extension Mermaid avant d’exiger le rendu. `Install-Mermaid.bat -Check -NoPause` vérifie l’environnement d’exécution local. Avec un moteur actif, `theme` et `refresh` fonctionnent en lecture et en édition. L’action `code` nécessite le mode édition. Le jeu d’outils de vérification ne peut pas installer de logiciel.

[AI skills](Skills.md)
