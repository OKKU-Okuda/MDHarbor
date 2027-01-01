# Gestion des versions et modifications externes

[MDHarbor](../../README.md) · [Guide de l’éditeur](Guide.md) · [Formats Markdown](Markdown.md) · [Tests](Testing.md)

## Fichiers à partager

MDHarbor crée les nouvelles bibliothèques dans `MDHarborDocs/`, à la racine du projet. Si seul l’ancien dossier existe, il reste utilisé. Si les deux existent, `MDHarborDocs/` est prioritaire. Exécutez les commandes ci-dessous depuis la racine du projet en adaptant le chemin au dossier utilisé.

Versionnez ensemble `spec.json`, `Sheets/*.md` et les fichiers référencés dans `Attachments/`. Ajoutez `.mdharbor_folder.json` pour partager l’ordre des dossiers et `.mdharbor_templates/` pour les modèles communs. Vérifiez les règles d’exclusion avec votre équipe.

Gardez en local `.mdharbor_drafts/`, `.mdharbor_cache/`, `.tmp/`, les fichiers `*.lock` à la racine de la bibliothèque et les fichiers temporaires `.mdharbor-*.writing` et `.mdharbor-*.backup`. Les règles d’exclusion n’ont aucun effet sur les fichiers déjà suivis.

## Examiner les modifications JSON

L’éditeur enregistre en UTF-8 avec des fins de ligne LF et deux espaces par niveau. Chaque champ et chaque élément de tableau occupe sa propre ligne. Les objets et tableaux vides restent compacts. Ouvrir un ancien manifeste sur une seule ligne conserve son format.

Pour reformater les fichiers existants, terminez vos modifications et extrayez les fichiers en lecture seule si nécessaire. Lancez [le script de formatage](../../.agents/skills/mdharbor-references/scripts/Format-MDHarborJson.ps1) avec Windows PowerShell 5.1 ou PowerShell 7, à la racine du projet. Vérifiez les chemins au premier passage. Ajoutez `-Apply` pour appliquer les modifications. Examinez les différences de format séparément des modifications de contenu.

```powershell
$format = './Plugins/MDHarbor/.agents/skills/mdharbor-references/scripts/Format-MDHarborJson.ps1'
& $format -Root ./MDHarborDocs
& $format -Root ./MDHarborDocs -Apply
```

Le script vérifie d’abord les métadonnées des documents publiés, celles des dossiers et les modèles. Il vérifie à nouveau chaque fichier juste avant de le remplacer. L’ordre des clés, les séquences d’échappement, la notation des nombres, les champs personnalisés et la présence éventuelle du BOM UTF-8 sont préservés. En cas d’interruption, inspectez les changements déjà effectués avant de réessayer. Les fichiers Markdown, pièces jointes, brouillons et caches restent intacts.

## Git et Perforce

À l’initialisation de la bibliothèque, l’éditeur complète `MDHarborDocs/.gitignore` et le fichier d’exclusion Perforce local. Il conserve les commentaires, les lignes existantes et les fichiers portant un ancien nom. Rouvrez le projet après avoir modifié les paramètres du client.

- La recherche commence dans `MDHarborDocs/` et remonte vers les dossiers parents. Le fichier nommé par `P4CONFIG` le plus proche qui définit `P4IGNORE` a priorité. L’éditeur consulte également l’environnement du processus, les paramètres Perforce de Windows et `P4ENVIRO`.
- Si plusieurs noms sont séparés par des points-virgules, un nom local sûr déjà utilisé à proximité est privilégié. Sans réglage, l’éditeur reprend la convention du parent le plus proche, `.p4ignore` ou `p4ignore.txt`. Dans un nouvel espace de travail, il utilise `.p4ignore`. Les noms locaux tels que `.p4ignore.local` ou `team.ignore` sont acceptés.
- Les chemins absolus, les références aux parents, les sous-dossiers et les types de fichiers à risque sont exclus de l’écriture automatique. Pour une liste uniquement externe ou en lecture seule, ajoutez les exclusions dans votre configuration. Le plugin ne touche pas aux fichiers des parents.

Exécutez la commande correspondant à votre client pour vérifier la règle retenue. Dans le fichier Perforce, utilisez des motifs de dossier comme `/.mdharbor_drafts/`.

```powershell
git check-ignore -v -- MDHarborDocs/.mdharbor_drafts/Sample/Sheet.json
p4 -d (Resolve-Path -LiteralPath ./MDHarborDocs).Path ignores -i -v .mdharbor_drafts/Sample/Sheet.json
```

## Subversion et Mercurial

À l’initialisation de `MDHarborDocs/`, l’éditeur cherche la copie de travail la plus proche en arrière-plan. Aucun script de configuration n’est nécessaire. Si plusieurs systèmes partagent la même racine, vérifiez les règles manuellement. Cette opération ne contacte aucun serveur et ne crée aucun commit.

- Pour Mercurial, l’éditeur ajoute dans le fichier `.hgignore` à la racine du dépôt des règles limitées à cette bibliothèque. Les règles et les directives de syntaxe existantes sont conservées.
- Dans un répertoire sous Subversion, l’éditeur utilise un client `svn` local reconnu pour compléter la propriété `svn:ignore`. Elle couvre uniquement les enfants directs. Vérifiez séparément les fichiers temporaires des sous-dossiers. Sous Windows, les installations standard dans Program Files sont prises en charge, notamment TortoiseSVN avec ses outils en ligne de commande. Sous Linux, le chemin est `/usr/bin/svn`. Si le client est introuvable, définissez la propriété dans votre client SVN. Après avoir corrigé les droits, utilisez **Actualiser la liste** pour réessayer.

## Recharger une feuille en toute sécurité

- Ouvrez les **Préférences** avec l’engrenage, puis activez ou désactivez **Recharger automatiquement les modifications externes**. En lecture, une feuille sans modification locale se rafraîchit après une courte pause dans les écritures sur disque. Les brouillons et les modifications en cours sont protégés.
- Ouvrez **… → Mise à jour des fichiers** dans la fenêtre principale. En lecture, **Recharger depuis le disque** ou `F5` relit le fichier local. En mode édition, **Comparer au fichier local** ou `F5` ouvre une comparaison si le fichier a changé. Sinon, un message confirme la vérification. Votre saisie reste intacte.
- Dans un [aperçu rapide](Guide.md), `F5` affiche la version enregistrée dans cette seule fenêtre. Pour voir les modifications non enregistrées de la même feuille, choisissez **Afficher le texte principal**.
- L’actualisation automatique ne concerne que les documents répertoriés. Pour intégrer des fichiers Markdown non répertoriés, utilisez le bouton d’actualisation sous l’arborescence. Si la liste est vide, il indique **Actualiser la liste**.

## Vérifier les mises à jour d’une feuille

Lorsque la gestion des versions est connectée, MDHarbor vérifie les mises à jour à l’ouverture d’une feuille. Si vous changez rapidement d’onglet, la vérification porte sur la dernière feuille sélectionnée. L’option **Préférences → Général et extensions → Rechercher les mises à jour à l’ouverture d’une feuille** est activée par défaut. Cette vérification ne synchronise aucun fichier.

Une flèche vers le bas sur l’onglet signale une mise à jour et un avertissement indique un conflit. Ouvrez **Liens → Gestion des versions** pour consulter l’état ou choisissez **Rechercher des mises à jour** pour relancer la vérification.

- Avec Perforce, le fichier doit figurer dans la `View` du client et avoir déjà été synchronisé dans l’espace de travail. Si le chemin contient `*`, `#`, `@`, `%` ou `...`, utilisez votre client Perforce pour vérifier et synchroniser le fichier.
- Avec Perforce ou Subversion, la commande **Obtenir la dernière version** récupère uniquement sur demande le fichier Markdown actif, s’il est suivi et qu’une version plus récente existe. Toute modification en cours ou locale, tout brouillon et tout conflit bloquent la mise à jour. **Quitter l’édition** conserve le brouillon. Enregistrez le travail à conserver et réglez les modifications locales avant de continuer.
- Lorsque Git est connecté, **Rechercher des mises à jour** compare le fichier Markdown du dernier commit de la branche active avec celui de la branche amont lors du dernier fetch. S’ils diffèrent, MDHarbor vérifie si le fichier a changé en amont depuis l’ancêtre commun. Les commits uniquement locaux ne déclenchent aucun indicateur de mise à jour. La comparaison est locale. Effectuez d’abord un fetch dans votre client Git pour inclure les derniers changements distants.
- MDHarbor utilise Git installé à l’emplacement standard sous Windows ou `/usr/bin/git` sous Linux. L’état reste indéterminé si le fichier n’est pas suivi, si la branche n’a pas de branche amont, si le clone est partiel ou si le client est introuvable. L’onglet affiche la dernière vérification. Relancez-la après un fetch ou un changement de branche.
- Avec Git ou si plusieurs feuilles, des manifestes ou des images ont changé, mettez à jour l’ensemble dans votre client. Attendez le rechargement automatique ou appuyez sur `F5`.

[Les tests hors ligne](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/SourceControl/Test-SourceControl.ps1) vérifient le formatage JSON. [Les tests de l’éditeur](Testing.md) vérifient les exclusions.
