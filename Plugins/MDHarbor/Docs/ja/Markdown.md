# Markdown の書き方と表示仕様

[MDHarbor](../../README_ja.md) · [操作ガイド](Guide.md) · [Unreal MCP で取り込む](UnrealMcp.md) · [プロジェクト用スキル](Skills.md)

外部で仕様書を書くときや AI に作成を依頼するときは、以下の書式を使えます。一般の Markdown ビューアーでは、独自ブロックの原文が表示されたり、HTML が非表示になったりする場合があります。

旧形式の文書リンク、カード、段落や表の設定コメント、画像サイズ、結合セルの情報も引き続き読み書きできます。新しく書くときは、このページの書式を使ってください。コード例や本文中の文字列を一括で置換する必要はありません。

## ファイルと添付

- **エディタ**　ローカルの `.md` または `.markdown` を 1 件ずつ開きます。UTF-8 は BOM の有無を問いません。UTF-16 には BOM が必要です。本文中のヌル文字は除去してください。8 MiB を超えると確認が表示されます。
- **Windows PowerShell 5.1 または PowerShell 7・MCP**　UTF-8 を使います。1 回の取り込みは UTF-16 換算で 1,048,576 コード単位までです。PNG・JPG・JPEG・WebP の画像は最大 32 件、合計 4 MiB までです。画像がある場合は添付一覧を確認し、適用時に `-IncludeAttachments` を指定します。
- 画像や動画は、取り込むファイルの隣にある `Attachments/` の直下へ置きます。リンクでは区切りを `/` にし、空白は `%20`、ファイル名中の `#` は `%23` と書きます。実ファイル名は変えません。保存後は `Sheets/` 内から見た `../Attachments/` に、書き出し時は `Attachments/` に参照先が調整されます。絶対パス、共有フォルダ、シンボリックリンク、任意の親階層への参照は避けてください。

## 本文とリスト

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

- 見出しは `#` を 1～6 個書き、空白を挟んで本文を続けます。段落は空行で区切ります。引用する各行の先頭は `>` です。水平線は `-`、`*`、`_` のどれか 1 種類を 3 個以上並べます。
- 太字には `__text__`、斜体には `_text_` も使えます。記号の内側に空白を入れずに文字を囲みます。記号をそのまま表示するには直前にバックスラッシュを置きます。行内コードはバッククォート 1 個ずつで囲みます。脚注は参照と定義の ID を合わせます。
- 箇条書きは `-`、`+`、`*`、番号付きは 9 桁までの数字とピリオドを使い、後ろに空白を置きます。箇条書きの記号に `[ ]`、`[x]`、`[X]` を続けるとチェック項目になります。連続する項目を空白 2 個・4 個またはタブで字下げすると入れ子になります。編集画面では `Tab` で深く、`Shift+Tab` で浅くします。編集後は連番や字下げが整えられることがあります。
- 番号はすべての階層で数字を使います。上の `Transfer` の下にある 3 項目は、見たまま編集では A.、B.、C. と表示されます。深くするたびに数字と英字が交互に切り替わり、Z の次は AA になります。

## 文字揃えと行内 HTML

```html
<p align="left">A</p>
<h2 style="text-align:center">A + B</h2>
<p align="right"><strong>20</strong><br>kg</p>
<ol style="text-align:center" start="3"><li>A</li><li>B</li></ol>
```

通常の本文は左揃えです。`align` または CSS の `text-align` に `left`、`center`、`right` のいずれかを指定します。`p`、`h1`～`h6`、`ul`、`ol` は開始タグから終了タグまでをそれぞれ 1 行に収めます。左揃えに戻すと通常の Markdown で保存されることがあります。

文字揃えを指定したブロックと HTML 表のセル内では `br`、`strong`/`b`、`em`/`i`、`del`/`s`/`strike`、`code`、`u`、`mark`、文字色やサイズの `span`、`a href`、`img src` を扱えます。未対応の属性や複雑な入れ子は編集後に変わる場合があります。生の HTML、スクリプト、iframe は実行せずに原文を表示します。

### 文字の装飾と行間・余白の指定

```markdown
<!-- mdharbor-text:line=150;after=8 -->
Feed <u>Line A</u> at <mark>20/min</mark> with <span style="color:#2277CC;font-size:130%">2 belts</span>.

<!-- mdharbor-text:line=0;after=0;align=right -->
> 20 / min
```

- 下線は `<u>` と `</u>`、マーカーは `<mark>` と `</mark>` で囲みます。`span` の `color` に `#RRGGBB`、`font-size` に `70%`～`250%` の整数を指定できます。片方だけでも併用でも構いません。サイズはその段落や見出しが基準です。ほかの閲覧環境では装飾が反映されない場合があります。
- 間隔を指定するときは、段落・見出し・リスト・引用・注記・折りたたみの直前の行に `mdharbor-text` コメントを書きます。例の空白と項目順を保ってください。`line` は行間の倍率を表す 100～240 の整数で、150 は 1.5 倍、0 は標準です。`after` は下に加える余白で 0～48 px です。リストは先頭項目の直前に 1 回だけ書きます。
- 引用・注記・折りたたみには末尾に `;align=center` または `;align=right` を付けられます。左揃えでは省略します。ほかの対象ブロックの配置には前述の HTML を使います。両方の数値が 0 で配置の指定もない場合は、コメントごと省略します。

## 画像と動画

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

画像を独立したブロックで表示するには、画像だけを 1 行に書きます。最初の書式は外部ビューアーでも扱いやすい形式です。文章の途中に Markdown の画像を入れた場合はラベルを表示します。表のセルにも画像を置けます。説明は `alt`、任意のタイトルは `title` に指定します。

`src` に改行は入れません。`alt` と `title` で改行するには `&#10;` と書きます。文字として `&#10;` を表示するには `&amp;#10;` と書きます。表のセルを含め、説明の改行は LF に統一され、タグは 1 行で保存されます。

画像の `width=fill` は本文やセルの幅に追従し、`width=auto` は元の画像サイズで表示します。`width=420px` は幅を 420 ピクセルに固定します。HTML の `width="420"` のような単位なしの値はピクセル（1～16384）です。幅いっぱいに表示する場合は、他のビューア向けの `width="100%"` と `data-mdharbor-size="fill"` を併記します。

表のセル内で画像の大きさを指定するときは HTML の書き方を使います。単独の Markdown 画像でピクセル指定する場合は、割合と区別するため `px` を付けてください。

倍率は `%` を付けて指定します（10～300%、既定は 100%）。本文に単独で置いた画像は、元の画像を最大 420 × 260 px に収めたプレビューが基準です。基準幅が 420 px なら 60% は 252 px です。小さい画像や縦長の画像では基準幅が狭くなります。倍率指定時の幅は最小 24 px で、表示領域がさらに狭ければ縦横比を保って縮小します。動画も倍率で指定します。

プレビューに画像が表示されるのは PNG と JPEG です。WebP と GIF は添付へのリンクを保持し、ファイル名で表示します。画像プレビューは縦・横それぞれ 16384 px までです。ファイルと展開後の画素データはそれぞれ 256 MiB 以内に収めてください。MCP 経由の取り込みには冒頭の上限も適用されます。

配置には `align` を使います。`style` に `margin-left:auto` を指定すると右揃え、さらに `margin-right:auto` を指定すると中央揃えになります。末尾の `{width=60% align=right}` がタグの指定より優先されます。画像の幅や配置を編集すると、HTML に変換されることがあります。

```html
<video controls src="Attachments/Demo.mp4" title="Demo" width="75%" align="left"></video>
```

エディタからは GIF 画像と MP4・WebM・MOV・M4V 動画も扱えます。再生可否はコーデックに依存します。これらのファイルはエディタで取り込んでください。外部 URL を指定するだけではローカルに添付されません。

## 表

```markdown
<!-- mdharbor-table: width=100 fill=2 columns=120,240,90 heights=32,48 cell-align=A2:center -->
| ID | Route | Qty |
| :--- | :---: | ---: |
| A | IN \| OUT<br>OK | 20 |
```

見出し行と区切り行の列数を合わせます。`:---` は左揃え、`:---:` は中央揃え、`---:` は右揃えです。セル中の縦棒は `\|`、改行は `<br>` と書きます。表の直後には空行を置きます。

`mdharbor-table` コメントは任意で、表の直前の行に置きます。`width` は 20～100% の数値、`fill=2` は余った幅を 2 列目に割り当てる指定です。エディタの単位で `columns` は 56～1200、`heights` は 20～800 です。0 は自動調整です。`cell-align` は `A2:center,B3:right` のようにカンマで区切ります。先頭行・先頭列を見出しにするかは `first-row-header` と `first-column-header` に `true` または `false` を指定します。

```html
<table>
<tr><th rowspan="2">ID</th><th colspan="2">Qty</th></tr>
<tr><th>IN</th><th>OUT</th></tr>
<tr><td>A</td><td align="right">20</td><td bgcolor="#336699">18</td></tr>
</table>
```

見たまま編集でセルを結合すると HTML の `rowspan` と `colspan` を使います。結合範囲を重ねず、覆われるセルは省略してください。元が Markdown の表なら、最後の結合を解除したときに元の形式へ戻せる場合があります。不正な結合や極端に空きの多い表は原文表示になることがあります。外部編集では自動生成されたレイアウト用コメントを残してください。

## リンクと Unreal の参照

```markdown
[Guide](https://example.org/guide "Guide")
[Factory](mdharbor-spec:Systems/Factory)
[Rates](mdharbor-sheet:Systems/Factory/Rates)
[Valve](ueasset:/Game/Factory/BP_Valve.BP_Valve)
[Tags](ueasset:/Script/Engine.Actor#property/Tags)
[Scale](ueasset:/Script/Engine.Actor#function/GetActorScale3D)
[Location result](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation/parameter/ReturnValue)
```

ピンの形式は `#function/関数名/parameter/ピン名` です。2 つの内部名を別々にパーセントエンコードします。表示名は通常の Markdown として読めます。リンクはメタデータだけを扱い、非表示ピンと内部用ピンは除外します。

各リンクは 1 行に書きます。空白や括弧を含む宛先は `[概要](<mdharbor-spec:Design (v2)>)` のように山括弧で囲みます。HTTP・HTTPS の URL だけの行も、原文を保ったままインラインで表示します。例の文書・シート・アセットのパスは、実際の ID に置き換えてください。公開されたプロパティや呼び出し可能な関数の参照は、選択画面か MCP の `ResolveReference` で取得します。返されたリンク先とパーセントエンコードは保持します。専用リンクを開けない外部ビューアーでもラベルは読めます。

Web、仕様書、シート、UE 参照は、1 行に 1 リンクだけを置き、末尾に `<!-- mdharbor:card -->` を付けるとカードになります。このコメントがなければ、単独行でも文中リンクと同じ鎖アイコンと表示名で表示します。角括弧内は表示名、任意の Markdown タイトルは説明です。本文やセル内のリンクにはコメントを付けません。表示のために外部サイトへ接続することはありません。

```markdown
[Label](<https://example.org/a> "Description")

[Label](<https://example.org/a> "Description") <!-- mdharbor:card -->
[Factory](mdharbor-spec:Systems/Factory) <!-- mdharbor:card -->
[Rates](mdharbor-sheet:Systems/Factory/Rates) <!-- mdharbor:card -->
[Tags](ueasset:/Script/Engine.Actor#property/Tags) <!-- mdharbor:card -->
```

## 注記と折りたたみ

```markdown
:::note warn
A > B
:::

<details open>
<summary>A + B</summary>

A → B
</details>
```

`:::note` に `info`、`warn`、`alert` を指定し、`:::` だけの行で閉じます。最初から折りたたむ場合は `open` を省略します。`summary` は本文より前に置きます。

## コードと図

```markdown
~~~cpp:Rates.cpp
int32 Rate = 20;
~~~

~~~mermaid
flowchart LR
    A --> B
~~~
```

バッククォートまたはチルダを 3 個以上並べて開始します。手前の空白は 3 個までです。終了行には同じ記号を開始時と同数以上並べます。言語名の後にコロンで区切ってファイル名を指定できます。組み込みの構文色分けで使える言語 ID は以下のとおりです。

`cpp` · `csharp` · `java` · `javascript` · `typescript` · `python` · `json` · `yaml` · `toml` · `ini` · `html` · `css` · `sql` · `shell` · `powershell` · `ruby` · `php` · `lua` · `rust` · `go` · `kotlin` · `swift` · `shader` · `markdown`

`mermaid` と `mmd` は任意のプレビュー拡張が導入・有効化されていると図になります。無効な場合もコードを編集できます。[拡張機能](Extending.md)から表示形式の追加、取り込みや書き出しの調整も行えます。

## 保存・書き出し時の変化

見たまま編集では、触れていない部分の原文をできるだけ保持します。編集したブロックは記号、空白、HTML が変わる場合があるため、厳密な記法が必要な場合は原文表示で確認します。一括書き出しでは公開済みの各シートに文書情報と見出しを付けて 1 ファイルにまとめ、参照された添付をコピーします。個人の下書きは含まれません。書き出したファイルを再度取り込むと 1 シートになり、元のシート区切りは復元されません。
