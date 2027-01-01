# Traduire MDHarbor

[MDHarbor](../../README.md) · [Guide de l’éditeur](Guide.md) · [Extensions](Extending.md) · [Tests](Testing.md)

> Les scripts de développement se trouvent à la racine du dépôt MDHarbor. Exécutez les exemples depuis `Plugins/MDHarbor` dans un clone complet. [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

L’éditeur charge la cible de localisation `MDHarbor` du plugin. L’anglais sert de langue source et de langue de secours. Les codes de langue fournis sont les suivants.

`en` · `ja` · `zh-Hans` · `ko` · `fr` · `de` · `es` · `pt-BR`

## Modifier une traduction

1. Retrouvez la ligne par son **espace de noms et sa clé** dans [MDHarbor.tsv](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Localization/MDHarbor.tsv). Vérifiez son emplacement dans l’interface. Par exemple, `MDHarborReferences/Owner` identifie le type ou l’asset « Propriétaire » d’un membre. `SMDHarborWindow/OwnerHint` désigne la personne « Responsable » du document.
2. Modifiez la colonne de la langue cible en UTF-8. Conservez une ligne par entrée, les tabulations de séparation et l’ordre des colonnes. Renseignez toutes les langues.
3. Depuis le dossier du plugin, lancez [le compilateur hors ligne](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1) avec Windows PowerShell 5.1 ou PowerShell 7. Unreal Editor peut rester fermé.

Avant d’exécuter un script téléchargé, vérifiez sa provenance, sa signature éventuelle et son état de blocage dans les propriétés du fichier. `RemoteSigned` s’applique uniquement au processus enfant. Conservez la stratégie d’exécution du système.

```powershell
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1 -Check
```

La première commande régénère les fichiers modifiés dans `Content/Localization/MDHarbor/`. La seconde vérifie les clés C++, le texte anglais, les traductions, les paramètres et le contenu exact des ressources sans écrire de fichiers. On peut exécuter `-Check` seul sur une copie propre. Versionnez ensemble le TSV, les sources C++ modifiées et les fichiers actualisés `MDHarbor.locmeta` et `<culture>/MDHarbor.locres`.

## Ajouter un message anglais

Utilisez une clé stable par sens et conservez le type `FText` jusqu’à l’affichage. Passez les noms de fichiers, les quantités et les saisies comme arguments pour permettre à chaque traduction de les réordonner.

```cpp
#define LOCTEXT_NAMESPACE "MDHarborReferences"

const FText Hint = FText::Format(
    LOCTEXT("ResultLimit", "First {0} results. Refine your search."),
    FText::AsNumber(Limit));

#undef LOCTEXT_NAMESPACE
```

Le compilateur analyse les fichiers `.cpp`, `.h` et `.inl` des dossiers `Source/MDHarbor/`, `Source/Mermaid/MDHarborMermaid/`, `Source/MDHarborMcp/`. Définissez `LOCTEXT_NAMESPACE` pour `LOCTEXT` ou précisez l’espace de noms avec `NSLOCTEXT`. Utilisez une seule chaîne littérale entre guillemets doubles par argument. L’analyse se fait directement sur le texte source. Évitez les macros intermédiaires et les exemples d’appels dans les commentaires C++.

Copiez exactement le contenu du littéral anglais dans `en`. Unreal vérifie le hachage de la source anglaise au chargement. Pour une reformulation, conservez la clé et relisez chaque traduction. Les appels qui partagent une clé dans le même espace de noms doivent avoir le même texte source et une seule entrée dans le catalogue. Supprimez la ligne après le dernier appel.

## Préserver la mise en forme

| Écriture dans le catalogue | Règle |
| --- | --- |
| `{0}`, `{Name}` | Conservez la casse, l’orthographe et le nombre d’occurrences. L’ordre peut changer. |
| `\n` / `\r` / `\t` | Insérez un saut de ligne, un retour chariot ou une tabulation dans un champ. |
| `\"` / `\\` | Encodez un guillemet double ou une barre oblique inverse. |
| `\x20` | Conservez une espace finale intentionnelle dans une traduction. |

Préservez les identifiants, la syntaxe Markdown, les destinations des liens, les commandes avec barre oblique, les champs MCP et le contenu rédigé par l’auteur. Traduisez l’interface qui les entoure. Pour ajouter une langue, insérez un code unique dans l’en-tête, traduisez chaque ligne et régénérez les ressources. Mettez aussi à jour les guides et les vérifications de distribution.

## Vérifier dans l’éditeur

Recompilez le code C++ modifié et lancez l’éditeur dans la langue cible. Vérifiez les préférences, les outils de tableau, la recherche de références, les avertissements de conflit et les messages intégrant des valeurs réelles. Réduisez la largeur des panneaux pour repérer les libellés tronqués, les glyphes absents et les raccourcis illisibles.

Avec Unreal MCP en cours d’exécution, [les tests d’interaction](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1) acceptent `-Language en` ou `-Language ja`. Ce paramètre sélectionne les textes de test uniquement. Réglez séparément la langue de l’éditeur.
