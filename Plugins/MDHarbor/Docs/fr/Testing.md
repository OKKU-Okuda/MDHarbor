# Vérifier MDHarbor

[Guide d’utilisation](Guide.md) · [Unreal MCP](UnrealMcp.md) · [Gestion des versions](SourceControl.md) · [Toutes les langues](../../README.md)

> Les scripts de développement se trouvent à la racine du dépôt MDHarbor. Exécutez les exemples depuis `Plugins/MDHarbor` dans un clone complet. [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

## Exécuter les tests automatisés de l’éditeur

Compilez la cible **Development Editor** du projet UE 5.9. [MDHarborTests](../../Source/MDHarborTests/Private) s’inscrit pendant `PostEngineInit`. Utilisez Session Frontend ou saisissez la commande suivante dans la console de l’éditeur.

```text
Automation RunTests MDHarbor.
```

Pour une exécution autonome sans intervention, installez le plugin dans `Plugins/MDHarbor/`. Faites pointer `UE_ROOT` vers le dossier d’installation d’Unreal contenant `Engine`. Enregistrez votre travail et fermez l’éditeur interactif du projet. Exécutez les commandes dans la même session PowerShell.

```powershell
$projects = @(Get-ChildItem -LiteralPath '../..' -Filter '*.uproject' -File)
if ($projects.Count -ne 1) { throw 'Expected one Unreal project in the project root.' }
$editor = Join-Path $env:UE_ROOT 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$common = @($projects[0].FullName, '-NoSplash', '-Unattended', '-NoSound', '-NoP4',
    '-NoLiveCoding', '-stdout', '-FullStdOutLogOutput', '-TestExit=Automation Test Queue Empty',
    '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False')
& $editor @common -NullRHI -culture=en '-ExecCmds=Automation RunTests MDHarbor.'
```

Vérifiez que le filtre trouve des tests et que tous réussissent. Répétez avec `-culture=ja`. Les contrôles de démarrage d’UE s’affichent séparément. Si certains échouent en japonais, comparez avec le plugin désactivé dans un projet temporaire avant d’en établir la cause.

| Filtre | Couverture |
| --- | --- |
| `MDHarbor.Storage.Loading.` | Remplacement atomique, annulation, révisions des brouillons, lectures cohérentes et positions normalisées |
| `MDHarbor.Storage.SourceControl.` | Tests C++ du format JSON, du cache des révisions, des noms des fichiers d’exclusion et des règles pour Subversion (SVN) et Mercurial (Hg) |
| `MDHarbor.Workspace.Loading.` | Navigation clavier, dernière sélection, restauration, comparaison du brouillon et fermeture |
| `MDHarbor.Workspace.Updates.` | Notifications de fichiers, rechargement, conflits et synchronisation d’un fichier |
| `MDHarbor.Workspace.Inspector.` | Rapports coûteux déclenchés seulement à l’ouverture de la section |
| `MDHarbor.Markdown.WebLinks` / `MDHarbor.Slate.WebCards` | Valider les URL et passer d’une carte à un lien en ligne en conservant un Markdown lisible |
| `MDHarbor.Slate.IndependentPreviews` | Naviguer dans deux aperçus rapides indépendants et recharger une feuille publiée sans modifier le brouillon |
| `MDHarbor.Workspace.Preferences.Appearance` | Vérifier le contraste de la palette, la saisie des couleurs et l’application du thème |
| `MDHarbor.Slate.Shortcuts.` | Détecter les conflits de raccourcis, respecter la composition IME et actualiser l’aide quand les extensions changent |
| `MDHarbor.Document.StyledTyping` / `MDHarbor.Document.TypingBoundaries` | Annuler la saisie de texte mis en forme séparément d’un changement de style ou de taille d’image |
| `MDHarbor.Slate.TextLayout` | Rouvrir le texte mis en forme, les liens et les titres, vérifier l’interligne et l’espacement et effacer les styles sans perdre de contenu |
| `MDHarbor.Markdown.ListBranchMoves` / `MDHarbor.Slate.ListItem` | Vérifier les boutons des éléments de liste et déplacer ou dupliquer un parent avec ses sous-éléments |
| `MDHarbor.Slate.BlockMove` | Déposer les blocs uniquement au trait indiqué et permuter deux plages distinctes de même longueur |
| `MDHarbor.Slate.ImagePlacement` / `MDHarbor.Slate.ImageSettings` | Prévisualiser et annuler un redimensionnement, puis appliquer ensemble chemin, description, largeur et alignement et tout annuler en une fois |
| `MDHarbor.Slate.ImageCache` / `MDHarbor.Slate.ImageLimits` | Vérifier les limites des images, le chargement asynchrone et le cache après un changement de fichier |
| `MDHarbor.Assets.ContentBrowserPanels` / `MDHarbor.Assets.CurrentSheetGuard` / `MDHarbor.Assets.ReferenceLabel` | Vérifier le menu des ressources, la protection après un changement de feuille et la modification des libellés des liens |
| `MDHarbor.Tables.` | Vérifier sans ouvrir de fenêtre les opérations sur les lignes et colonnes, les échanges réversibles entre plages qui se chevauchent et les données TSV avec cellules vides et sauts de ligne entre guillemets |
| `MDHarbor.Slate.Table` | Échanger des plages de cellules, insérer du contenu, redimensionner lignes et colonnes, fusionner et remplir |
| `MDHarbor.Slate.TableSortHistory` | Modifier une clé de tri, copier les lignes dans l’ordre affiché et vérifier l’ordre et la sélection après annulation et rétablissement |
| `MDHarbor.Slate.ShellDrop` | Sous Windows, obtenir un PNG de test via un objet de données du Shell (`CF_HDROP`) et l’insérer dans une cellule. Le test se limite à un document temporaire et laisse la souris, le presse-papiers et les fenêtres de l’Explorateur intacts. |
| `MDHarbor.Extensions.` | Enregistrer et retirer des fonctions individuellement, détecter les conflits et annuler les transferts échoués |
| `MDHarbor.References.Parameter` | Retrouver les entrées, sorties et valeurs de retour exposées par Blueprint et C++ et conserver leurs liens |
| `MDHarbor.Workspace.Skills.` | Examiner les fichiers du projet et empêcher toute écriture avant le choix du client |
| `MDHarbor.Markdown.Mermaid` / `MDHarbor.Slate.Mermaid` | Installations incorrectes, source modifiable et lecture sans navigateur |
| `MDHarbor.Renderer.Mermaid.` | Protocole de rendu, état de l’aperçu et libération des navigateurs hors écran |

## Exécuter les vérifications facultatives de l’éditeur

Réutilisez `$editor` et `$common` ci-dessus. Exécutez les commandes séparément. Vérifiez que chaque test demandé a bien été exécuté et a réussi. Si un message demande d’ajouter un argument de démarrage, le contrôle a été ignoré.


```powershell
& $editor @common -NullRHI -NoCEF -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Workspace.Skills.'
```

**Le test de saisie en japonais sous Windows** convertit quelques expressions fixes avec Microsoft IME. Il envoie les résultats attendus au contexte de saisie des cellules du tableau. Le test échoue si l’IME japonais est indisponible ou si aucune première proposition ne correspond. Il ne manipule ni le clavier ni la fenêtre des propositions.

```powershell
& $editor @common -NullRHI -NoCEF -MDHarborTestJapaneseIme -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Slate.TextComposition'
```

**Rendu hors écran.** Utilisez un moteur de rendu disponible et omettez `-NullRHI`. Le [test des fenêtres](../../Source/MDHarborTests/Private/Workspace/MDHarborRenderTests.cpp) exige à la fois `-RenderOffscreen` et `-MDHarborTestRendering`. Il affiche une feuille d’exemple et les préférences, ouvre deux aperçus rapides et vérifie que le brouillon est conservé après un changement de thème.

Le [test des icônes](../../Source/MDHarborTests/Private/Workspace/MDHarborGlyphRenderTests.cpp) examine les pixels de chaque icône. Il vérifie les deux traits du signe plus et la séparation des points des menus et des poignées de déplacement.

La [galerie d’icônes](../../Source/MDHarborTests/Private/Workspace/MDHarborIconGalleryTests.cpp) contrôle les détails du gras, du livre et de la barre latérale sur fonds clair et sombre à 75 %, 100 %, 125 %, 150 % et 200 %. La [galerie d’édition](../../Source/MDHarborTests/Private/Workspace/MDHarborEditingGalleryTests.cpp) ouvre les menus de mise en forme, de liste, d’image et de déplacement et vérifie aussi les fenêtres étroites. Le [test des menus du document](../../Source/MDHarborTests/Private/Editing/MDHarborMenuTests.cpp) utilise `Shift+F10` pour vérifier la protection après un changement de sélection, le collage de liens, l’annulation et le rétablissement entre mode visuel et mode source. Le [test des menus contextuels](../../Source/MDHarborTests/Private/Editing/MDHarborMenuSurfaceTests.cpp) compare les quatre coins avec l’arrière-plan et vérifie la position après un clic droit ou un appui sur `Shift+F10`. Il vérifie également que le champ conserve le focus. Utilisez les trois filtres.

```powershell
& $editor @common -RenderOffscreen -AllowCommandletRendering -MDHarborTestRendering -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Slate.Offscreen+MDHarbor.Slate.DocumentMenus+MDHarbor.Slate.PopupSurfaces'
```

Aucune image n’est enregistrée par défaut. Pour inspecter la mise en page, ajoutez `-MDHarborCaptureFixtures` avant `-culture=en` dans la commande de rendu. Repérez `MDH fixture set <id>`, `MDH edit gallery <id>`, `MDH icon gallery <id>`, `MDH menu gallery <id>`, `MDH popup gallery <id>` dans la sortie et ouvrez `MDHarborFixtures/<id>/` dans le dossier temporaire de l’utilisateur. Les PNG ne montrent que les fenêtres du test. Vérifiez-les localement, puis supprimez le dossier de cette exécution.

## Vérifier le module Mermaid facultatif

[Activez et installez Mermaid](Guide.md) dans les préférences. Ouvrez un bloc `mermaid` et attendez l’aperçu. Le [module MDHarborMermaidTests](../../Source/Mermaid/MDHarborMermaidTests) s’inscrit après l’activation. Pour une exécution autonome, réutilisez les variables ci-dessus avec un moteur de rendu actif. L’option de test demande seulement la vérification et l’activation.

```powershell
./Install-Mermaid.bat -Check -NoPause
if ($LASTEXITCODE -ne 0) { throw 'Verify Mermaid before running the renderer tests.' }
& $editor @common -RenderOffscreen -AllowCommandletRendering -MDHarborTestMermaid -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Renderer.Mermaid.'
```

Si aucun test de rendu ne correspond, vérifiez l’activation du module. `-NullRHI`, `-NoCEF` et `-NoMDHarborMermaid` l’empêchent. Essayez ces cas dans une copie temporaire.

| État initial | Action | Résultat attendu |
| --- | --- | --- |
| Aucune installation | Ouvrir les blocs `mermaid` et `mmd` | Source lisible et lien vers les préférences. Aucune installation automatique |
| Cache local disponible | Installer depuis le cache et rouvrir la feuille pendant le contrôle | Une installation sert aux deux aperçus. Le texte et l’historique sont préservés |
| Archive d’origine disponible | Annuler le sélecteur puis ouvrir le bon fichier `.tgz` | Annuler ne change rien. La vérification autorise le rendu |
| Cache vide | Refuser le téléchargement | Aucun téléchargement. La source reste modifiable |
| Installation par batch | Relancer la vérification dans les préférences | L’aperçu démarre sans relancer UE |
| Un fichier manque | Relancer l’installation | Seul le fichier manquant est restauré |
| Un fichier diffère ou son chemin est bloqué | Consulter les préférences | L’élément en conflit est indiqué et conservé |
| Extension désactivée | Modifier, enregistrer et exporter | Les deux identifiants restent dans des blocs de code Markdown |

## Rejouer des actions dans l’éditeur avec Unreal MCP

Ouvrez l’éditeur interactif voulu et suivez le [guide de connexion locale](UnrealMcp.md). Saisissez le numéro du processus de l’éditeur à l’invite. Dans le dépôt complet, revenez dans `Plugins/MDHarbor`. Le script teste successivement l’édition en japonais et en anglais, puis vérifie une fois la bibliothèque, la structure et le flux de révision. Ajoutez `-StandardPacing` pour conserver les limites habituelles en arrière-plan entre les sessions.

```powershell
$editorId = [int](Read-Host 'Unreal Editor PID')
if ($editorId -le 0) { throw 'A positive PID is required.' }
$live = '../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLiveChecks.ps1'
$run = & $live -ExpectedProcessId $editorId -Suite Full -Language Both
$run | Select-Object passed, connectMs, totalMs
$run.stages | Select-Object name, elapsedMs
($run.stages | Where-Object name -eq 'Workflow').result | Select-Object passed, released
```

Le [scénario de revue](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Workflows/Invoke-MDHarborReviewWorkflow.ps1) importe une [spécification en japonais](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Fixtures/受け渡し台.md) et une [fiche de revue](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Fixtures/確認記録.md) dans une bibliothèque temporaire. Il teste les modifications approuvées, le refus des validations périmées, les références, les tâches et les diagrammes. Les deux versions vérifient la syntaxe des liens, les libellés et la structure des tableaux du Markdown exporté. Sous PowerShell 7, le script vérifie aussi le rendu si `ConvertFrom-Markdown` est disponible. Vérifiez que `passed` et `released` valent true. Les documents du projet restent intacts.

Le pilote appelle les gestionnaires de l’éditeur et simule la composition et le dépôt de fichiers sans injecter d’événements clavier, souris ou presse-papiers. Pour tester le rendu CEF réel, autorisez une fenêtre sans prise de focus sur l’écran principal.

```powershell
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1 -ExpectedProcessId $editorId -Language en -Visible -RequireMermaid
```

Vérifiez que `mermaid.rendering` vaut `passed`. Sans `-RequireMermaid`, le pilote accepte aussi la source vérifiée si le rendu est indisponible.
