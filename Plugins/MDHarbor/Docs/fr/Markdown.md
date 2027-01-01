# Rédaction et affichage du Markdown

[MDHarbor](../../README.md) · [Guide d’utilisation](Guide.md) · [Import avec Unreal MCP](UnrealMcp.md) · [Compétences du projet](Skills.md)

Ce guide décrit les formats reconnus par l’éditeur visuel. Utilisez-le pour rédiger une spécification dans un autre éditeur ou pour guider un assistant. Certaines visionneuses affichent la source des blocs personnalisés ou masquent le HTML.

Vous pouvez toujours lire, modifier et enregistrer les anciens liens vers des documents, les cartes, les réglages de paragraphes et de tableaux, les dimensions d’images et les cellules fusionnées. Pour tout nouveau contenu, suivez les exemples ci-dessous. Laissez les exemples de code et le texte courant tels quels.

## Fichiers et pièces jointes

- **Éditeur** — Ouvrez un fichier local `.md` ou `.markdown` à la fois. UTF-8 fonctionne avec ou sans indicateur d’ordre des octets (BOM). UTF-16 exige un BOM. Supprimez les caractères nuls. L’éditeur demande confirmation au-delà de 8 Mio.
- **Windows PowerShell 5.1 ou PowerShell 7 et MCP** — Utilisez UTF-8. Chaque import accepte jusqu’à 1 048 576 unités de code UTF-16 et 32 images, pour un total de 4 Mio d’images. Les formats acceptés sont PNG, JPG, JPEG et WebP. Vérifiez les pièces jointes et ajoutez `-IncludeAttachments` lors de l’application du plan avec images.
- Placez les fichiers directement dans `Attachments/` à côté du fichier source. Dans les liens, utilisez des barres obliques, `%20` pour les espaces et `%23` pour un `#` littéral. Conservez le nom réel sur le disque. Une feuille dans `Sheets/` utilise `../Attachments/`. L’export rétablit `Attachments/`. Évitez les chemins absolus, les partages réseau, les liens symboliques et les remontées arbitraires dans l’arborescence.

## Texte et listes

```markdown
# Conveyor
**Input** · *Output* · ~~Legacy~~ · `Rate` · <span style="color:#2277CC">A</span>

1. Feed
    - [x] A
    - [ ] B
2. Transfer[^rate]
    1. Inspect
    2. Move
    3. Verify

> 20 / min

---

[^rate]: 1 × 20
```

- Commencez les titres par un à six `#` suivis d’une espace. Séparez les paragraphes par des lignes vides. Préfixez chaque ligne de citation par `>`. Pour un séparateur, répétez au moins trois fois le même caractère parmi `-`, `*` et `_`.
- Vous pouvez aussi écrire `__texte__` en gras et `_texte_` en italique. Placez les marqueurs contre le texte. Une barre oblique inversée neutralise un signe de ponctuation. Entourez le code en ligne d’accents graves simples. La référence et la définition d’une note de bas de page partagent le même identifiant.
- Utilisez `-`, `+`, `*` ou un nombre de neuf chiffres au plus suivi d’un point, puis un espace. Après une puce, ajoutez éventuellement `[ ]`, `[x]` ou `[X]`. Décalez les éléments consécutifs de deux ou quatre espaces ou d’une tabulation. Dans l’éditeur, `Tab` augmente le retrait et `Shift+Tab` le réduit. La numérotation et le retrait peuvent être recalculés après modification.
- Utilisez des chiffres à chaque niveau. Dans l’éditeur visuel, les trois étapes sous `Transfer` s’affichent sous la forme A., B. et C. Les niveaux suivants alternent chiffres et lettres. Après Z vient AA.

## Alignement et HTML en ligne

```html
<p align="left">A</p>
<h2 style="text-align:center">A + B</h2>
<p align="right"><strong>20</strong><br>kg</p>
<ol style="text-align:center" start="3"><li>A</li><li>B</li></ol>
```

Le texte est aligné à gauche par défaut. Donnez à `align` ou à la propriété CSS `text-align` la valeur `left`, `center` ou `right`. Écrivez chaque élément `p`, `h1` à `h6`, `ul` ou `ol` sur une seule ligne, balises comprises. Le texte aligné à gauche peut être enregistré en Markdown ordinaire.

Les blocs alignés et les cellules HTML reconnaissent `br`, `strong`/`b`, `em`/`i`, `del`/`s`/`strike`, `code`, `u`, `mark`, les éléments `span` de couleur et de taille, `a href` et `img src`. Les attributs et imbrications non pris en charge peuvent changer à l’édition. Le HTML brut, les scripts et les iframes s’affichent en code source sans exécution.

### Styles de caractères et espacement des paragraphes

```markdown
<!-- mdharbor-text:line=150;after=8 -->
Feed <u>Line A</u> at <mark>20/min</mark> with <span style="color:#2277CC;font-size:130%">2 belts</span>.

<!-- mdharbor-text:line=0;after=0;align=right -->
> 20 / min
```

- Encadrez le texte avec `<u>` et `</u>` pour le souligner ou `<mark>` et `</mark>` pour le surligner. Dans un `span`, indiquez `color` au format `#RRGGBB`, `font-size` avec un pourcentage entier de `70%` à `250%`, ou les deux. La taille dépend de celle du paragraphe ou du titre. Certains lecteurs ignorent ces styles.
- Placez le commentaire facultatif `mdharbor-text` sur la ligne qui précède immédiatement un paragraphe, un titre, une liste, une citation, une note ou une section repliable. Respectez les espaces et l’ordre des champs. `line` accepte un entier de 100 à 240. Utilisez 150 pour un interligne de 1,5 et 0 pour la valeur par défaut. `after` ajoute de 0 à 48 px sous le bloc. Pour une liste, écrivez le commentaire une seule fois avant le premier élément.
- Seules les citations, notes et sections repliables acceptent `;align=center` ou `;align=right` à la fin. Omettez ce champ pour aligner à gauche. Pour les autres blocs de texte, utilisez les balises HTML ci-dessus. Si les deux nombres valent 0 et que le champ d’alignement est absent, omettez le commentaire entier.

## Images et vidéos

```markdown
![A](Attachments/Line%20A.png "Layout")

![B](Attachments/B.jpg){width=60% align=right}

![A](Attachments/Line%20A.png){width=fill}

![A](Attachments/Line%20A.png){width=auto}

![A](Attachments/Line%20A.png){width=420px align=center}

<img src="Attachments/Line%20A.png" alt="A" width="50%" align="center" />

<img src="Attachments/Line%20A.png" alt="A" width="100%" data-mdharbor-size="fill" />

<img src="Attachments/Line%20A.png" alt="A" data-mdharbor-size="original" />

<img src="Attachments/Line%20A.png" alt="A" width="420" align="center" />

<img src="Attachments/Line%20A.png" alt="Line A&#10;20/min" />
```

Placez un bloc multimédia seul sur sa ligne. La première forme est la plus portable. Une image Markdown dans un paragraphe affiche un libellé. Une cellule de tableau peut aussi contenir une image. Utilisez `alt` pour la description et `title` pour un titre facultatif.

Gardez `src` sur une seule ligne. Dans `alt` et `title`, utilisez `&#10;` pour un saut de ligne et `&amp;#10;` pour afficher littéralement `&#10;`. L’éditeur normalise les sauts de ligne de la description en LF et enregistre la balise sur une ligne, y compris dans les cellules.

Pour les images, `width=fill` suit la largeur disponible sur la page ou dans la cellule. `width=auto` utilise les dimensions d’origine et `width=420px` fixe la largeur à 420 pixels. En HTML, un nombre sans unité comme `width="420"` indique des pixels (1 à 16384). Conservez `width="100%"` avec `data-mdharbor-size="fill"` pour que les autres lecteurs utilisent aussi toute la largeur.

Pour dimensionner une image dans une cellule, utilisez la forme HTML. Pour une image Markdown sur sa propre ligne, ajoutez `px` aux valeurs en pixels pour les distinguer des pourcentages.

Écrivez le signe `%` (10 à 300 %, valeur par défaut de 100 %). Pour une image isolée, l’aperçu standard tient dans 420 × 260 px sans agrandir l’original. Si cet aperçu fait 420 px de large, 60 % donne 252 px. La référence peut être plus étroite pour une petite image ou un portrait. En mode pourcentage, la largeur minimale est de 24 px avant adaptation à la place disponible. Les proportions restent intactes. Pour une vidéo, utilisez un pourcentage.

Les images PNG et JPEG disposent d’un aperçu. Les images WebP et GIF conservent leur lien de pièce jointe et s’affichent sous leur nom de fichier. Pour l’aperçu, chaque côté de l’image est limité à 16384 px. Le fichier et les pixels décodés sont limités à 256 MiB chacun. Les limites d’importation MCP indiquées plus haut s’appliquent également.

Utilisez `align` pour la position. Dans `style`, `margin-left:auto` aligne à droite et l’ajout de `margin-right:auto` centre l’image. Le suffixe `{width=60% align=right}` est prioritaire sur les attributs de la balise. Redimensionner ou aligner une image Markdown peut la convertir en HTML.

```html
<video controls src="Attachments/Demo.mp4" title="Demo" width="75%" align="left"></video>
```

L’éditeur accepte également les images GIF et les vidéos MP4, WebM, MOV et M4V. La lecture dépend des codecs disponibles. Importez ces fichiers dans l’éditeur. Une URL distante ne crée pas de pièce jointe locale.

## Tableaux

```markdown
<!-- mdharbor-table: width=100 fill=2 columns=120,240,90 heights=32,48 cell-align=A2:center -->
| ID | Route | Qty |
| :--- | :---: | ---: |
| A | IN \| OUT<br>OK | 20 |
```

L’en-tête et la ligne de séparation doivent compter autant de colonnes. `:---` aligne à gauche, `:---:` centre et `---:` aligne à droite. Dans une cellule, écrivez `\|` pour une barre verticale et `<br>` pour un saut de ligne. Laissez une ligne vide après le tableau.

Le commentaire facultatif `mdharbor-table` se place juste au-dessus du tableau. `width` va de 20 à 100 %. `fill=2` attribue la largeur restante à la deuxième colonne. En unités de l’éditeur, `columns` va de 56 à 1 200 et `heights` de 20 à 800. Zéro active la taille automatique. `cell-align` accepte des adresses séparées par des virgules, comme `A2:center,B3:right`. `first-row-header` et `first-column-header` acceptent `true` ou `false`.

```html
<table>
<tr><th rowspan="2">ID</th><th colspan="2">Qty</th></tr>
<tr><th>IN</th><th>OUT</th></tr>
<tr><td>A</td><td align="right">20</td><td bgcolor="#336699">18</td></tr>
</table>
```

Les fusions utilisent les attributs HTML `rowspan` et `colspan`. Évitez les chevauchements et omettez les cellules recouvertes. Lorsque la dernière fusion est annulée, l’éditeur peut rétablir le format Markdown d’origine. Les grilles incorrectes, superposées ou très peu remplies peuvent rester en code source. Conservez les commentaires de mise en page générés lorsque vous modifiez les fichiers ailleurs.

## Liens et références Unreal

```markdown
[Guide](https://example.org/guide "Guide")
[Factory](mdharbor-spec:Systems/Factory)
[Rates](mdharbor-sheet:Systems/Factory/Rates)
[Valve](ueasset:/Game/Factory/BP_Valve.BP_Valve)
[Tags](ueasset:/Script/Engine.Actor#property/Tags)
[Scale](ueasset:/Script/Engine.Actor#function/GetActorScale3D)
[Location result](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation/parameter/ReturnValue)
```

Une broche utilise `#function/Nom/parameter/Broche`. Encodez séparément les deux noms de réflexion avec la notation en pourcentage. Le libellé reste lisible en Markdown. Le lien contient uniquement des métadonnées et exclut les broches masquées ou internes.

Écrivez chaque lien sur une ligne. Entourez de chevrons les destinations contenant des espaces ou des parenthèses, comme dans `[Aperçu](<mdharbor-spec:Design (v2)>)`. Une URL HTTP ou HTTPS seule sur une ligne s’affiche comme un lien dans le texte, sans modification de la source. Remplacez les chemins d’exemple par les identifiants réels des documents, feuilles et ressources. Pour les propriétés exposées et les fonctions appelables, utilisez le sélecteur ou `ResolveReference` via MCP. Gardez la cible et le codage en pourcentage tels quels. Les autres visionneuses affichent les libellés même si elles ne peuvent pas ouvrir les liens Unreal.

Pour afficher un lien web, un document, une feuille ou une référence Unreal sous forme de carte, placez le lien seul sur une ligne et ajoutez `<!-- mdharbor:card -->` à la fin. Sans ce marqueur, le lien garde son icône de chaîne et son libellé, comme dans une phrase. Le texte entre crochets est le libellé et le titre Markdown facultatif sert de description. Omettez le marqueur dans les phrases et les cellules. La carte s’affiche sans contacter le site.

```markdown
[Label](<https://example.org/a> "Description")

[Label](<https://example.org/a> "Description") <!-- mdharbor:card -->
[Factory](mdharbor-spec:Systems/Factory) <!-- mdharbor:card -->
[Rates](mdharbor-sheet:Systems/Factory/Rates) <!-- mdharbor:card -->
[Tags](ueasset:/Script/Engine.Actor#property/Tags) <!-- mdharbor:card -->
```

## Notes et sections repliables

```markdown
:::note warn
A > B
:::

<details open>
<summary>A + B</summary>

A → B
</details>
```

Faites suivre `:::note` de `info`, `warn` ou `alert`. Fermez avec `:::` seul sur sa ligne. Omettez `open` pour replier la section par défaut. Placez le résumé avant le corps du texte.

## Code et diagrammes

```markdown
~~~cpp:Rates.cpp
int32 Rate = 20;
~~~

~~~mermaid
flowchart LR
    A --> B
~~~
```

Ouvrez le bloc avec au moins trois accents graves ou trois tildes, précédés de trois espaces au maximum. Fermez sur une ligne distincte avec au moins autant de caractères identiques. Le nom de fichier facultatif suit la langue et un deux-points. La coloration syntaxique intégrée reconnaît les identifiants suivants.

`cpp` · `csharp` · `java` · `javascript` · `typescript` · `python` · `json` · `yaml` · `toml` · `ini` · `html` · `css` · `sql` · `shell` · `powershell` · `ruby` · `php` · `lua` · `rust` · `go` · `kotlin` · `swift` · `shader` · `markdown`

Une fois l’aperçu facultatif installé et activé, `mermaid` et `mmd` affichent des diagrammes. Le code reste modifiable sans aperçu. Les [extensions](Extending.md) peuvent ajouter des modes de rendu et adapter les imports et exports.

## Enregistrement et réimportation

L’éditeur visuel conserve autant que possible la source intacte. Les délimiteurs, les espaces et le HTML des blocs modifiés peuvent changer. Consultez la vue source si la syntaxe exacte compte. L’export regroupe les feuilles publiées dans un fichier avec un en-tête de document et les titres des feuilles. Il copie les pièces jointes référencées et exclut les brouillons privés. Réimporter ce fichier crée une feuille unique sans rétablir le découpage initial.
