# Markdown authoring and display reference

[MDHarbor](../../README.md) · [Editor guide](Guide.md) · [Import via Unreal MCP](UnrealMcp.md) · [Project skills](Skills.md)

Use this guide when writing an external specification or prompting an assistant. The visual editor recognizes the following forms. Other viewers can display the source of custom blocks or omit HTML.

You can still open, edit and save older document links, cards, paragraph and table settings, image sizes and merged cells. Use the forms below for new content. Leave examples in code and ordinary text as written.

## Files and attachments

- **Editor** — Open one local `.md` or `.markdown` file. UTF-8 works with or without a BOM. UTF-16 needs a BOM. Remove embedded nulls. Files over 8 MiB prompt for confirmation.
- **Windows PowerShell 5.1 or PowerShell 7 and MCP** — Use UTF-8. One import accepts up to 1,048,576 UTF-16 code units and 32 images totaling 4 MiB. Use PNG, JPG, JPEG or WebP. Review the attachment list and pass `-IncludeAttachments` when applying an import with images.
- Place the actual files directly in `Attachments/` beside the incoming file. Use forward slashes and encode spaces as `%20` and literal `#` as `%23` in links. A saved sheet under `Sheets/` uses `../Attachments/`. Export rebases links to `Attachments/`. Keep filenames unchanged on disk. Avoid absolute paths, network shares, symlinks and arbitrary parent paths.

## Text and lists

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

- Use one to six `#` characters followed by a space for headings. Separate paragraphs with blank lines. Start quote lines with `>`. For a rule, use three or more matching `-`, `*` or `_` characters.
- Bold also accepts `__text__` and italics `_text_`. Pair the delimiters without inner padding. Use a backslash to escape punctuation. Inline code uses single backticks. Footnote references and definitions share the same ID.
- Start list items with `-`, `+`, `*` or up to nine digits and a period, then whitespace. Use `[ ]`, `[x]` or `[X]` after a bullet. Indent consecutive items with two or four spaces or a tab. `Tab` nests and `Shift+Tab` lifts items in the editor. Edited lists may be renumbered and reindented.
- Use decimal markers at every depth. The three steps under `Transfer` display as A., B. and C. in the visual editor. Deeper levels alternate between numbers and letters. After Z comes AA.

## Alignment and inline HTML

```html
<p align="left">A</p>
<h2 style="text-align:center">A + B</h2>
<p align="right"><strong>20</strong><br>kg</p>
<ol style="text-align:center" start="3"><li>A</li><li>B</li></ol>
```

Plain text defaults to left alignment. Use `left`, `center` or `right` in `align` or CSS `text-align`. Keep each complete `p`, `h1`–`h6`, `ul` or `ol` wrapper on one physical line. The editor can save left-aligned text as ordinary Markdown.

Aligned blocks and HTML table cells support `br`, `strong`/`b`, `em`/`i`, `del`/`s`/`strike`, `code`, `u`, `mark`, color and size spans, `a href` and `img src`. Unsupported attributes and nested markup may change when edited. The editor displays raw HTML, scripts and iframes as source without executing them.

### Inline styles and paragraph spacing

```markdown
<!-- mdharbor-text:line=150;after=8 -->
Feed <u>Line A</u> at <mark>20/min</mark> with <span style="color:#2277CC;font-size:130%">2 belts</span>.

<!-- mdharbor-text:line=0;after=0;align=right -->
> 20 / min
```

- Pair `<u>` with `</u>` for an underline and `<mark>` with `</mark>` for a highlight. A `span` can set `color` to `#RRGGBB`, `font-size` to an integer from `70%` to `250%`, or both. The size is relative to the local paragraph or heading. Other readers may omit these styles.
- Put the optional `mdharbor-text` comment on the line immediately above a paragraph, heading, list, quote, note or collapsible section. Keep the spelling, spaces and field order shown. `line` is a whole percentage from 100 to 240. Use 150 for 1.5 line spacing and 0 for the default. `after` adds 0–48 px below the block. A list takes one comment before its first item.
- Only quotes, notes and collapsible sections accept `;align=center` or `;align=right` at the end. Omit this field for left alignment. Use the HTML wrappers above for the other block types. When both numbers are 0 and no alignment is set, omit the entire comment.

## Images and video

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

Place a media block alone on its line. The first form is the most portable. In prose an inline Markdown image shows an image label. A cell can contain an image. Use `alt` for a description and `title` for an optional title.

Keep `src` on one line. In `alt` and `title`, use `&#10;` for a line break and `&amp;#10;` for the literal text `&#10;`. When you edit an image description, the editor normalizes line breaks to LF and writes one HTML tag on a single line, including in table cells.

For images, `width=fill` follows the available page or cell width. `width=auto` starts at the original size. `width=420px` fixes the width at 420 pixels. In HTML, a number such as `width="420"` means pixels (1–16384). Keep `data-mdharbor-size="fill"` with `width="100%"` so other readers can use the full width.

Use the HTML form for sized images inside table cells. For a standalone Markdown image, include the `px` suffix to distinguish pixels from a percentage.

Write `%` explicitly (10–300%, default 100%). For a standalone image, 100% starts with the original dimensions fitted within 420 × 260 px. A preview 420 px wide becomes 252 px at 60%. A small or tall image may start narrower. Percentage mode has a 24 px minimum before the result is fitted to the available space. Narrow views keep the aspect ratio. Use percentages for video.

PNG and JPEG produce image previews. WebP and GIF keep their attachment links and appear by filename. For a raster preview, keep each side within 16384 px. The file and its decoded pixels must each fit within 256 MiB. The lower MCP import limits above still apply.

Use `align` for placement. In a `style` attribute, `margin-left:auto` aligns right and adding `margin-right:auto` centers the image. A trailing `{width=60% align=right}` overrides tag settings. Resizing or aligning an image can convert its Markdown to HTML.

```html
<video controls src="Attachments/Demo.mp4" title="Demo" width="75%" align="left"></video>
```

The editor also accepts GIF images and MP4, WebM, MOV or M4V video. Playback depends on installed codecs. Use the editor for those files. A remote URL does not supply a local attachment.

## Tables

```markdown
<!-- mdharbor-table: width=100 fill=2 columns=120,240,90 heights=32,48 cell-align=A2:center -->
| ID | Route | Qty |
| :--- | :---: | ---: |
| A | IN \| OUT<br>OK | 20 |
```

Match the number of columns in the heading and separator. `:---` aligns left, `:---:` centers and `---:` aligns right. Escape a literal pipe as `\|`. Use `<br>` within a cell and end the table with a blank line.

The `mdharbor-table` comment is optional. Put it immediately above the table. `width` uses 20–100 percent. `fill=2` assigns spare width to the second column. `columns` uses 56–1200 and `heights` uses 20–800 in editor units. Zero selects automatic sizing. `cell-align` accepts comma-separated addresses such as `A2:center,B3:right`. `first-row-header` and `first-column-header` accept `true` or `false`.

```html
<table>
<tr><th rowspan="2">ID</th><th colspan="2">Qty</th></tr>
<tr><th>IN</th><th>OUT</th></tr>
<tr><td>A</td><td align="right">20</td><td bgcolor="#336699">18</td></tr>
</table>
```

Visual merges use HTML `rowspan` and `colspan`. Use non-overlapping spans and omit covered cells. The editor can preserve a pipe table's original format when splitting the last merge. Malformed, overlapping or excessively sparse grids may stay as source. Keep generated layout comments when editing externally.

## Links and Unreal references

```markdown
[Guide](https://example.org/guide "Guide")
[Factory](mdharbor-spec:Systems/Factory)
[Rates](mdharbor-sheet:Systems/Factory/Rates)
[Valve](ueasset:/Game/Factory/BP_Valve.BP_Valve)
[Tags](ueasset:/Script/Engine.Actor#property/Tags)
[Scale](ueasset:/Script/Engine.Actor#function/GetActorScale3D)
[Location result](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation/parameter/ReturnValue)
```

A pin uses `#function/Name/parameter/Pin`. Keep the two reflected names separately percent-encoded. The caption remains ordinary Markdown. The link contains metadata only. Hidden and internal pins are excluded.

Write each link on one line. Enclose destinations with spaces or parentheses in angle brackets, as in `[Overview](<mdharbor-spec:Design (v2)>)`. A bare HTTP or HTTPS URL appears inline and keeps its original source. Replace the sample document, sheet and asset paths with real IDs. Use the picker or MCP `ResolveReference` for exposed properties and callable functions. Keep the returned target and percent escapes intact. Other viewers can read the labels even when they cannot open Unreal links.

To display a web, document, sheet or Unreal link as a card, put it on a line by itself and append `<!-- mdharbor:card -->`. Without the marker, a standalone link shows the same chain icon and label as a link in a sentence. Brackets contain the caption and the optional Markdown title supplies a description. Omit the marker in sentences and cells. MDHarbor never contacts an external site to show the card.

```markdown
[Label](<https://example.org/a> "Description")

[Label](<https://example.org/a> "Description") <!-- mdharbor:card -->
[Factory](mdharbor-spec:Systems/Factory) <!-- mdharbor:card -->
[Rates](mdharbor-sheet:Systems/Factory/Rates) <!-- mdharbor:card -->
[Tags](ueasset:/Script/Engine.Actor#property/Tags) <!-- mdharbor:card -->
```

## Notes and collapsible sections

```markdown
:::note warn
A > B
:::

<details open>
<summary>A + B</summary>

A → B
</details>
```

Use `info`, `warn` or `alert` with `:::note`. Close it with `:::` on its own line. Omit `open` to collapse a section by default. Keep the summary before the body.

## Code and diagrams

```markdown
~~~cpp:Rates.cpp
int32 Rate = 20;
~~~

~~~mermaid
flowchart LR
    A --> B
~~~
```

Open with at least three backticks or tildes, indented at most three spaces. Close on a separate line with the same character and at least the opening length. The optional filename follows the language and a colon. Built-in syntax highlighting includes these language IDs.

`cpp` · `csharp` · `java` · `javascript` · `typescript` · `python` · `json` · `yaml` · `toml` · `ini` · `html` · `css` · `sql` · `shell` · `powershell` · `ruby` · `php` · `lua` · `rust` · `go` · `kotlin` · `swift` · `shader` · `markdown`

`mermaid` and `mmd` use the optional preview when enabled and installed. Otherwise the diagram remains editable code. [Extensions](Extending.md) can add renderers and adjust imports and exports.

## Round trips

Visual editing preserves untouched source where possible. Edited blocks can change delimiters, whitespace or HTML. Check the source view when exact syntax matters. A bundled export combines published sheets with a document header, sheet headings and referenced attachments. Private drafts are excluded. Importing that combined file creates one sheet and does not reconstruct the original sheet boundaries.
