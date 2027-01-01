# Compétences de projet pour Codex et Claude Code

[MDHarbor](../../README.md) · [Formats Markdown](Markdown.md) · [Unreal MCP](UnrealMcp.md)

## Choisir une compétence

| Compétence | Utilisation |
| --- | --- |
| [`mdharbor-import`](../../.agents/skills/mdharbor-import/SKILL.md) | Préparez le Markdown et prévisualisez les nouveaux documents ou feuilles avant l’importation. |
| [`mdharbor-export`](../../.agents/skills/mdharbor-export/SKILL.md) | Exportez le Markdown publié et vérifiez les pièces jointes à inclure. |
| [`mdharbor-mcp`](../../.agents/skills/mdharbor-mcp/SKILL.md) | Connectez-vous à Unreal MCP et testez vos modifications dans une session isolée. |
| [`mdharbor-references`](../../.agents/skills/mdharbor-references/SKILL.md) | Recherchez des ressources, membres C++ et broches Blueprint. Vérifiez les liens dans les deux sens. |

## Installer dans le projet

1. Placez le plugin dans `Plugins/MDHarbor/` avec les dossiers cachés `.agents` et `.claude`. Le dossier racine du projet doit contenir un seul fichier `.uproject`.
2. Dans MDHarbor, ouvrez le menu de la roue dentée et choisissez **Préférences → Compétences IA → Vérifier l’état**. Ce contrôle affiche chaque fichier du projet et les changements prévus sans écrire sur le disque.
3. Chaque carte correspond à une compétence. Dépliez **Fichiers** pour examiner les chemins, puis choisissez Codex, Claude Code ou les deux. Si des modifications locales bloquent un assistant, vous pouvez toujours mettre l’autre à jour. Ouvrez ensuite une nouvelle session à la racine du projet.

L’installation copie uniquement des fichiers dans le projet. Pour modifier les documents, ouvrez le projet dans UE 5.9 avec MDHarbor et Unreal MCP, puis vérifiez son identité avant d’envoyer du texte. L’export MCP renvoie le Markdown et les noms des pièces jointes. Pour un dossier contenant les médias, exportez la version enregistrée depuis l’éditeur.

## Vérification au démarrage de l’éditeur

La vérification est activée par défaut. Pour vérifier manuellement, désactivez-la sur la page des compétences IA. Ce choix concerne uniquement votre compte dans ce projet. La comparaison reste locale, sans téléchargement ni installation automatiques.

Une notification apparaît en bas à droite si une compétence installée correspond à une ancienne version prise en charge. Choisissez **Vérifier les compétences IA** pour actualiser son état. Les compétences absentes ne déclenchent aucune alerte. La vérification SHA-256 porte sur le texte UTF-8 après conversion CRLF en LF. Un fichier personnalisé, un paquet modifié, un chemin bloqué ou un aperçu périmé bloque la sélection. Comparez les fichiers avant toute fusion manuelle.

## Installation manuelle et comparaison

Copiez le dossier de chaque compétence choisie du plugin vers le même chemin relatif à la racine du projet. Conservez les sous-dossiers, les métadonnées Codex et les scripts fournis. Aucun dossier personnel n’est modifié. Les exemples utilisent les scripts PowerShell du plugin, conservez ses dossiers cachés.

- [Codex](../../.agents/skills/mdharbor-import/agents/openai.yaml) · `.agents/skills/<skill>/`
- [Claude Code](../../.claude/skills/mdharbor-import/SKILL.md) · `.claude/skills/<skill>/`

Depuis la racine du projet, remplacez le chemin suivant par celui de la carte. Le code de sortie Git 1 indique une différence.

```powershell
$file = '.agents/skills/mdharbor-import/SKILL.md'
git diff --no-index -- $file "./Plugins/MDHarbor/$file"
```

## Essayer dans une nouvelle session

> `$mdharbor-import` Prévisualise l’import de `Incoming/Building.md`. Indique l’identifiant et les pièces jointes. Arrête-toi avant l’application.

> `/mdharbor-export` Vérifie les images à joindre à l’export de la version publiée. Conserve les brouillons.
