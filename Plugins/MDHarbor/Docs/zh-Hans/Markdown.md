# Markdown 编写与显示规范

[MDHarbor](../../README.md) · [操作指南](Guide.md) · [通过 Unreal MCP 导入](UnrealMcp.md) · [项目技能](Skills.md)

在外部编辑器中编写文档或请 AI 起草文档时，可参考以下可视化编辑器支持的格式。其他查看器可能直接显示自定义块的源码，或隐藏部分 HTML。

仍可读取、编辑和保存旧格式的文档链接、卡片、段落与表格设置、图片尺寸和合并单元格信息。新内容请使用下方的写法。代码示例和正文中的普通文字无需批量替换。

## 文件与附件

- **编辑器**　每次打开一个本地 `.md` 或 `.markdown` 文件。UTF-8 可带或不带 BOM，UTF-16 必须带 BOM。请删除嵌入的空字符。超过 8 MiB 会提示确认。
- **Windows PowerShell 5.1 或 PowerShell 7 和 MCP**　采用 UTF-8。单次导入上限为 1,048,576 个 UTF-16 代码单元和 32 张图片，图片总计不超过 4 MiB。支持 PNG、JPG、JPEG、WebP。导入图片时先核对附件列表，在应用计划时加上 `-IncludeAttachments`。
- 将文件直接放在待导入文档旁的 `Attachments/` 文件夹中。链接使用正斜杠，空格写作 `%20`，文件名中的 `#` 写作 `%23`。保留磁盘上的原文件名。保存到 `Sheets/` 后，链接使用 `../Attachments/`，导出时变为 `Attachments/`。避免使用绝对路径、网络共享、符号链接和任意上级目录。

## 文本与列表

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

- 标题以一至六个 `#` 加空格开头。段落之间留空行。引用的每行以 `>` 开头。分隔线使用至少三个相同的 `-`、`*` 或 `_`。
- 粗体也可写作 `__text__`，斜体也可写作 `_text_`。标记与文字之间不留空格。用反斜杠转义标点。行内代码两侧各用一个反引号。脚注引用与定义使用相同的 ID。
- 无序列表用 `-`、`+` 或 `*`，有序列表用最多九位数字和句点，标记后加空白。无序列表标记后可接 `[ ]`、`[x]` 或 `[X]`。连续条目可用两个或四个空格或一个制表符缩进。编辑时按 `Tab` 增加层级，按 `Shift+Tab` 减少层级。编辑器可能重新编号和调整缩进。
- 各层都使用数字标记。上例中 `Transfer` 下的三项在可视化编辑器中显示为 A.、B. 和 C.。更深层级交替使用数字和字母，Z 之后为 AA。

## 对齐与行内 HTML

```html
<p align="left">A</p>
<h2 style="text-align:center">A + B</h2>
<p align="right"><strong>20</strong><br>kg</p>
<ol style="text-align:center" start="3"><li>A</li><li>B</li></ol>
```

默认左对齐。在 `align` 或 CSS 的 `text-align` 中指定 `left`、`center` 或 `right`。每个 `p`、`h1` 至 `h6`、`ul` 或 `ol` 的起始标签、正文、结束标签都要写在同一行。左对齐的文字可能保存为普通 Markdown。

带对齐属性的块与 HTML 表格单元格支持 `br`、`strong`/`b`、`em`/`i`、`del`/`s`/`strike`、`code`、`u`、`mark`、指定颜色或字号的 `span`、`a href` 和 `img src`。不支持的属性和嵌套结构在编辑后可能发生变化。原始 HTML、脚本和 iframe 以源码显示，不执行其中的内容。

### 行内样式与段落间距

```markdown
<!-- mdharbor-text:line=150;after=8 -->
Feed <u>Line A</u> at <mark>20/min</mark> with <span style="color:#2277CC;font-size:130%">2 belts</span>.

<!-- mdharbor-text:line=0;after=0;align=right -->
> 20 / min
```

- 用 `<u>` 和 `</u>` 包住要加下划线的文字，用 `<mark>` 和 `</mark>` 标记高亮。`span` 可用 `color` 指定 `#RRGGBB` 颜色，用 `font-size` 指定 `70%` 到 `250%` 的整数百分比，也可同时设置两者。字号以当前段落或标题为基准。其他阅读器可能忽略这些样式。
- 如需指定间距，在段落、标题、列表、引用、提示块或折叠区的正上方一行写入 `mdharbor-text` 注释。保留示例中的空格和字段顺序。`line` 为 100 到 240 的整数，150 表示 1.5 倍行高，0 表示默认值。`after` 在块下方增加 0–48 px 的间距。整个列表只在第一项之前写一次。
- 仅引用、提示块和折叠区允许在末尾加 `;align=center` 或 `;align=right`。左对齐时省略该字段。其他文本块的对齐方式请使用上面的 HTML 写法。两个数值均为 0 且无对齐字段时，省略整条注释。

## 图片与视频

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

媒体独占一行时会显示为独立块。第一种写法的通用性最好。段落中的行内 Markdown 图片显示为图片标签。表格单元格也能放置图片。`alt` 用于描述，`title` 用于可选标题。

`src` 必须在一行内。`alt` 和 `title` 中用 `&#10;` 表示换行，用 `&amp;#10;` 表示字面文本 `&#10;`。编辑器会将说明中的换行统一为 LF 并把标签保存在同一行，表格单元格中也一样。

图片的 `width=fill` 跟随正文或单元格的可用宽度。`width=auto` 使用原始尺寸。`width=420px` 将宽度固定为 420 像素。在 HTML 中，`width="420"` 这样的纯数字表示像素（1–16384）。让图片占满宽度时，请同时保留 `width="100%"` 和 `data-mdharbor-size="fill"`，方便其他查看器显示。

要在表格单元格内指定图片尺寸，请使用 HTML 写法。独立的 Markdown 图片要按像素指定宽度时，需添加 `px` 后缀以区别于百分比。

缩放比例要写明 `%`（10–300%，默认 100%）。正文中的独立图片以原图等比缩小到 420 × 260 px 以内的预览为基准。基准宽度为 420 px 时，60% 即 252 px。较小或较高的图片基准宽度可能更小。百分比模式的最小宽度为 24 px，若可用空间更窄，会继续按比例缩小。视频也使用百分比。

PNG 和 JPEG 可预览图片。WebP 和 GIF 保留附件链接，显示文件名。预览图片的长和宽均不能超过 16384 px。文件和解码后的像素数据各不得超过 256 MiB。通过 MCP 导入时还需遵守上面的导入限制。

位置使用 `align`。在 `style` 中指定 `margin-left:auto` 可右对齐，再加 `margin-right:auto` 可居中。末尾的 `{width=60% align=right}` 优先于标签设置。调整尺寸或对齐方式时，Markdown 图片可能转为 HTML。

```html
<video controls src="Attachments/Demo.mp4" title="Demo" width="75%" align="left"></video>
```

编辑器还接受 GIF 图片及 MP4、WebM、MOV、M4V 视频。播放取决于系统的编解码器。请使用编辑器导入这些文件。远程 URL 不会自动变成本地附件。

## 表格

```markdown
<!-- mdharbor-table: width=100 fill=2 columns=120,240,90 heights=32,48 cell-align=A2:center -->
| ID | Route | Qty |
| :--- | :---: | ---: |
| A | IN \| OUT<br>OK | 20 |
```

表头与分隔行的列数需要一致。`:---` 左对齐，`:---:` 居中，`---:` 右对齐。单元格中的竖线写成 `\|`，换行用 `<br>`。表格后留一空行。

可选的 `mdharbor-table` 注释须紧贴表格上一行。`width` 使用 20 至 100 的百分数。`fill=2` 将剩余宽度分配给第二列。按编辑器单位，`columns` 的取值为 56 至 1200，`heights` 为 20 至 800，0 表示自动调整。`cell-align` 接受以逗号分隔的地址，如 `A2:center,B3:right`。`first-row-header` 和 `first-column-header` 接受 `true` 或 `false`。

```html
<table>
<tr><th rowspan="2">ID</th><th colspan="2">Qty</th></tr>
<tr><th>IN</th><th>OUT</th></tr>
<tr><td>A</td><td align="right">20</td><td bgcolor="#336699">18</td></tr>
</table>
```

可视化合并使用 HTML 的 `rowspan` 和 `colspan`。合并区域不得重叠，省略被覆盖的单元格。最后一次取消合并时，编辑器可在条件允许时恢复原来的竖线表格。结构错误、区域重叠或过度稀疏的表可能显示为源码。用外部编辑器修改时请保留生成的布局注释。

## 链接与 Unreal 引用

```markdown
[Guide](https://example.org/guide "Guide")
[Factory](mdharbor-spec:Systems/Factory)
[Rates](mdharbor-sheet:Systems/Factory/Rates)
[Valve](ueasset:/Game/Factory/BP_Valve.BP_Valve)
[Tags](ueasset:/Script/Engine.Actor#property/Tags)
[Scale](ueasset:/Script/Engine.Actor#function/GetActorScale3D)
[Location result](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation/parameter/ReturnValue)
```

引脚使用 `#function/函数名/parameter/引脚名`。两个反射名称需分别进行百分号编码。标题可作为普通 Markdown 阅读。链接只包含元数据，不含隐藏引脚和内部引脚。

每个链接写在一行内。目标包含空格或括号时，用尖括号包围，例如 `[概述](<mdharbor-spec:Design (v2)>)`。单独占一行的 HTTP 或 HTTPS 网址也按行内链接显示，保留原文。将示例中的文档、工作表和资产路径替换为真实 ID。对公开属性和可调用函数，请通过选择器或 MCP 的 `ResolveReference` 获取引用，并保留返回的目标及百分号编码。即使其他查看器无法打开 Unreal 链接，标签依然可读。

要以卡片显示网页、文档、工作表或虚幻引擎引用，请把链接单独写在一行，并在行末添加 `<!-- mdharbor:card -->`。不加此标记时，链接会像句中的链接一样显示链条图标和名称。方括号中的文字是显示名称，可选的 Markdown 标题用作说明。句子和单元格内的链接请省略此标记。显示卡片时不会访问外部网站。

```markdown
[Label](<https://example.org/a> "Description")

[Label](<https://example.org/a> "Description") <!-- mdharbor:card -->
[Factory](mdharbor-spec:Systems/Factory) <!-- mdharbor:card -->
[Rates](mdharbor-sheet:Systems/Factory/Rates) <!-- mdharbor:card -->
[Tags](ueasset:/Script/Engine.Actor#property/Tags) <!-- mdharbor:card -->
```

## 提示与折叠区

```markdown
:::note warn
A > B
:::

<details open>
<summary>A + B</summary>

A → B
</details>
```

`:::note` 可搭配 `info`、`warn` 或 `alert`。单独一行的 `:::` 表示结束。省略 `open` 可让区域默认折叠。摘要放在正文前。

## 代码与图表

```markdown
~~~cpp:Rates.cpp
int32 Rate = 20;
~~~

~~~mermaid
flowchart LR
    A --> B
~~~
```

用至少三个反引号或波浪号开始，前面最多留三个空格。结束符单独占一行，使用同一字符，数量不小于开始符。可在语言名后加冒号和文件名。支持内置语法高亮的语言 ID 如下。

`cpp` · `csharp` · `java` · `javascript` · `typescript` · `python` · `json` · `yaml` · `toml` · `ini` · `html` · `css` · `sql` · `shell` · `powershell` · `ruby` · `php` · `lua` · `rust` · `go` · `kotlin` · `swift` · `shader` · `markdown`

安装并启用可选预览后，`mermaid` 和 `mmd` 可显示图表。即使未启用，也能编辑源码。[扩展](Extending.md)可增加渲染方式并调整导入和导出。

## 保存和再次导入

可视化编辑会尽量保留未修改部分的源码。修改过的块可能改变标记、空白或 HTML。对格式有严格要求时，请检查源码视图。打包导出会把已发布的工作表与文档信息、工作表标题合并为一个文件，并复制引用的附件。个人草稿不会导出。重新导入此文件时会创建一个工作表，无法自动还原原来的分表结构。
