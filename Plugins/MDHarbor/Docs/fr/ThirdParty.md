# Composants tiers

[Notice anglaise de référence](../../THIRD_PARTY_NOTICES.md) · [Installation et utilisation](Guide.md)

La licence [MIT](../../LICENSE) couvre le code source, la documentation, les traductions, les définitions de compétences et les outils originaux de MDHarbor créés par OKKU-Okuda. Les composants externes conservent leurs propres licences.

## Unreal Editor et outils

Ce paquet de sources cible Unreal Editor 5.9. Il contient les sources du plugin et ses traductions compilées. Unreal Engine, ses SDK et les composants de l’éditeur sont disponibles séparément. Le paquet ne contient aucune installation du moteur, aucun code généré par le moteur, aucun binaire de l’éditeur et aucun SDK. [MDHarbor.uplugin](../../MDHarbor.uplugin) déclare cinq modules de l’éditeur. Les règles de compilation de chacun précisent ses dépendances.

[MDHarbor](../../Source/MDHarbor/MDHarbor.Build.cs) · [MDHarborMcp](../../Source/MDHarborMcp/MDHarborMcp.Build.cs) · [MDHarborTests](../../Source/MDHarborTests/MDHarborTests.Build.cs) · [MDHarborMermaid](../../Source/Mermaid/MDHarborMermaid/MDHarborMermaid.Build.cs) · [MDHarborMermaidTests](../../Source/Mermaid/MDHarborMermaidTests/MDHarborMermaidTests.Build.cs)

L’éditeur utilise Slate, SourceControl et d’autres modules Unreal. L’intégration MCP utilise ToolsetRegistry. Sur ordinateur, seul le moteur de rendu Mermaid dépend de WebBrowser lorsque CEF est activé à la compilation. Ses tests constituent un module distinct. Ces deux modules se trouvent dans `Source/Mermaid/`. PowerShell, Git, les clients de gestion de versions et les clients d’IA sont fournis séparément.

## Bibliothèque Mermaid facultative

Le fichier [MDHarborMermaidPage.cpp](../../Source/Mermaid/MDHarborMermaid/Private/Preview/MDHarborMermaidPage.cpp) du plugin contient du JavaScript qui transmet le texte du diagramme à une vue web locale et affiche le SVG. **La bibliothèque Mermaid et ses dépendances intégrées sont exclues de cette distribution des sources.** Le paquet npm vérifié indique que Mermaid 11.14.0 est sous licence MIT et que son projet d’origine est `github.com/mermaid-js/mermaid`.

[Install-Mermaid.bat](../../Install-Mermaid.bat) utilise [Install-Mermaid.ps1](../../Tools/Mermaid/Install-Mermaid.ps1) pour vérifier les fichiers installés puis, si nécessaire, le cache npm local. Vous pouvez aussi fournir l’archive originale `mermaid-11.14.0.tgz`. Si le cache est vide, seul un accord à l’invite ou l’option explicite `-AllowDownload` autorise la récupération depuis `https://registry.npmjs.org/mermaid/-/mermaid-11.14.0.tgz`. Les redirections sont refusées. Un paquet local non conforme arrête l’installation. Aucun texte du document n’est envoyé. L’installateur ne lance ni npm ni scripts du paquet. Les modes `-Check`, `-FromCache`, une archive locale et l’option `-NoPause` seule du fichier batch restent hors ligne.

## Contenu vérifié du paquet

Avant décompression, l’installateur contrôle la taille de 15 866 602 octets et la valeur d’intégrité npm ci-dessous. Seuls les deux fichiers du tableau sont installés sous `Resources/ThirdParty/mermaid/`. Leur taille et leur SHA-256 sont vérifiés. Avant activation, [MDHarborMermaidRuntime.cpp](../../Source/MDHarbor/Private/Extensions/Optional/MDHarborMermaidRuntime.cpp) vérifie indépendamment les deux tailles et les empreintes BLAKE3.

```text
sha512-GSGloRsBs+JINmmhl0JDwjpuezCsHB4WGI4NASHxL3fHo3o/BRXTxhDLKnln8/Q0lRFRyDdEjmk1/d5Sn1Xz8g==
```

| Entrée d’archive | Nom installé | Octets | SHA-256 |
| --- | --- | ---: | --- |
| `package/LICENSE` | `LICENSE` | 1089 | `ec9fb67dcb25eccc416ed56e1aab819222c805a2a4bfe4cb19e7556bf2ffde80` |
| `package/dist/mermaid.min.js` | `mermaid.min.js` | 3164970 | `217b66ef4279c33c141b4afe22effad10a91c02558dc70917be2c0981e78ed87` |

La licence d’origine et les mentions intégrées sont préservées, dont le commentaire `Bundled license information`. La carte des sources du paquet référence 69 couples distincts de nom et version sous `.pnpm` ainsi qu’un chemin `path-browserify`. Le fichier regroupe notamment du code de DOMPurify, js-yaml, Lodash et Cytoscape. Cette liste partielle ne recense pas toutes les conditions de licence. Une empreinte identique confirme les octets contrôlés sans garantir l’état de sécurité actuel.

Les deux fichiers installés localement sont exclus du suivi Git, des archives Git et du paquet du plugin. Gardez-les hors des distributions de sources. [Test-SourceArchive.ps1](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Distribution/Test-SourceArchive.ps1) vérifie le ZIP des sources. Les conditions des dépendances, les attributions, les textes des licences et les éventuelles sources à fournir pour redistribuer le fichier JavaScript n’ont pas été examinés intégralement.
