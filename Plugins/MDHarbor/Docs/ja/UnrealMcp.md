# Unreal MCP から MDHarbor を使う

対象プロジェクトを Unreal Editor 5.9 の Development Editor 構成で開き、MDHarbor、UE 標準の Unreal MCP サーバー、ツールセット登録機能を有効にします。接続先はループバックに限定します。例はプロジェクト直下で Windows PowerShell 5.1 または PowerShell 7 を使って実行します。新規作成時は[対応する Markdown 書式](Markdown.md)を確認してください。

> 開発用スクリプトは MDHarbor リポジトリのルートにあります。スクリプトの例はリポジトリを取得し、`MDHarborSample.uproject` (./) から実行してください。 [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

## 外部 Markdown のプレビューと取り込み

UTF-8 の `.md` または `.markdown` を 1 件用意します。UTF-8 の BOM はあっても構いません。PNG・JPEG・WebP 画像は同じ階層の `Attachments` フォルダに入れます。`Factory floor.png` は `![Factory floor](Attachments/Factory%20floor.png)`、`Café #1.png` は `![Map](Attachments/Caf%C3%A9%20%231.png)` と書きます。実ファイル名は変更しません。書き出しでもリンクの表記を保持し、参照されないファイルには触れません。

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

パスとフォルダを実際の値に置き換えます。ライブラリ直下なら `Folder` を省略します。ファイル名から付けるタイトルを変更するには `Title` を指定します。UE が複数起動している場合は `ExpectedProcessId` で対象の PID を指定します。プレビューでは文書の作成や画像の仮コピーを行いません。同名の文書があると、フォルダを含む新しい ID が割り当てられます。

作成先とすべての画像名を確認し、次のコマンドを**一度だけ**実行します。本文だけなら `-IncludeAttachments` を省略します。プロジェクトで公開後すぐに開くときは `-Open` を加えます。

```powershell
$result = & $import @options -Plan $plan -IncludeAttachments -Apply
$result | Select-Object applied, opened, documentId, sheets, attachments
```

クライアントは JSON テキストと明示的に許可した画像データのみを送ります。この操作でサーバーが任意のシステムパスを受け取ることはありません。元ファイルは残ります。タイムアウトしたら `GetDocument` で予定の ID を先に確認します。エディタで文書を切り替えられなかった場合、取り込み成功後でも `opened = false` になります。

### 既存文書にシートを追加する

`ListDocuments` で公開済みの文書 ID を選び、`Folder` の代わりに `AppendTo` を指定します。例では直前に作った文書に本文だけのシートを追加します。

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

シート名と添付一覧を確認し、同じ計画を一度だけ適用します。画像へのリンクを含む場合は次のコマンドに `-IncludeAttachments` を加えます。

```powershell
$added = & $import @more -Plan $proposal -Apply
$added | Select-Object applied, documentId, sheetId
```

既存シートの ID、順序、内容は保持されます。編集中、下書きあり、同名の添付あり、管理ファイルが外部更新済みのいずれかでは追加できません。名前が重なる画像は新しい側を改名し、元の Markdown のリンクも修正します。確認した本文や画像名の一覧が変わったら再度プレビューします。プレビューは参照された画像名のみを確認し、画像の中身は適用時に読みます。

### 上限と注意点

- 本文は UTF-16 換算で 1,048,576 コード単位まで、画像は Base64 変換前に 32 件、合計 4 MiB までです。大きなファイルや動画はエディタのファイル選択から取り込みます。
- ファイル名は `Attachments/` 直下の実名を使います。リンク中の UTF-8 パーセントエンコードは 1 回分を解釈します。`+` はそのまま残します。パーセント記号、パス区切り、制御文字を符号化して埋め込むのは避けてください。シンボリックリンクをたどらず、ドライブパス、任意の親階層、共有フォルダは使いません。HTTP・HTTPS の参照はリンクとして残ります。
- コードブロック、行内コード、コメント内のリンク例は依存ファイルに数えません。取り込み時は有効なメディア参照をシートからの相対パスへ、書き出し時は添付フォルダと並ぶ Markdown からの相対パスへ調整します。

## 接続して結果を確認する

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

一覧の `offset` は 0 始まりの一致位置、`limit` は 1～100 です。本文の位置と長さは UTF-16 コード単位です。`nextOffset` が `-1` になるまで返された値をそのまま使います。サロゲートペアの分断を避けるためページが短くなる場合があります。行番号は 1 始まりです。

### 使用できるスラッシュコマンドを調べる

`Library.ListEditorCommands` は編集箇所に応じて有効なコマンドを列挙します。`items[]` の各要素には `command`、`aliases`、`label`、`description`、`owner` が入ります。`owner` は `MDHarbor` または拡張機能の ID です。一覧を取得してもブロックの生成処理は実行されません。

```powershell
$catalog = @{ session = 'project'; surface = 'cell'; query = ''; offset = 0; limit = 50 }
do {
    $commands = Invoke-MDHarborTool @library -Name ListEditorCommands -Arguments $catalog
    if (-not $commands.ok) { throw $commands.error }
    $commands.items | Select-Object command, aliases, label, description, owner
    $catalog.offset = $commands.nextOffset
} while ($catalog.offset -ge 0)
```

## ネイティブ型、Blueprint メンバー、データアセットへのリンク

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

返された `markdown` を本文や表のセルに挿入します。ネイティブ型は `/Script/Module.Class`、Blueprint やデータアセットは `/Game/Example/BP_Bench.BP_Bench` のようなオブジェクトパスです。末尾の `#property/Name`、`#function/Name` で対象を区別し、予約文字をパーセントエンコードします。表示名は独立して翻訳・変更できます。

```markdown
[Actor](ueasset:/Script/Engine.Actor)
[Location getter](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation)
[Location result](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation/parameter/ReturnValue)
[Overlap event](ueasset:/Script/Engine.Actor#property/OnActorBeginOverlap)
[Bench cost](ueasset:/Game/Example/BP_Bench.BP_Bench#property/Build%20Cost)
```

公開イベントディスパッチャーは `event` が設定されたプロパティです。ネイティブインターフェースの関数は実装クラスから選べます。選択したクラスが `owner`、クラス側で同じ関数を宣言していなければインターフェースが `declaredBy` になります。`editable` は選んだクラスやインスタンスに応じた値です。表示名は記号を含めて使えます。Blueprint 関数 `Is Ready?` の末尾は `#function/Is%20Ready%3F` です。手入力を避けてください。

ベンチのパスは一例です。実際には UE が返すリフレクション名を使います。`ueasset:` が開けないビューアーでも表示名は読めます。ツールが調べるのはメタデータのみです。Blueprint ロジックや関数は実行せず、インスタンスの値も公開しません。

## ツールセット

UE 5.9 は処理中に要求を**実行前に**明示的に拒否する場合があります。クライアントは `list_toolsets` と `call_tool` でその応答に完全一致した場合だけ、操作ごとに最長 45 秒待って再試行します。`Connect-MDHarborProject` または `Connect-MDHarbor` に `-SlowTaskTimeoutSeconds 0` を渡せば即時終了します。待機回数は `$client.SlowTaskWaits` で確認できます。タイムアウト、応答喪失、ツールの失敗は自動再送しません。再度書き込む前に対象文書と現在のリビジョンを確認します。

[ローカル PowerShell クライアント](../../.agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1)は `http://127.0.0.1:18590/mcp` でセッションを初期化し、サーバーの識別情報を確認します。`tools/list`、`list_toolsets` の順に呼び出し、`call_tool` で操作を指定します。エディタ側の MCP アクセス設定に従います。略称と登録名の対応は次のとおりです。

| 略称 | 登録名 | 用途 |
| --- | --- | --- |
| Library | `MDHarborMcp.MDHarborLibraryToolset` | Markdown の読み込み、検証、書き出し、公開 |
| References | `MDHarborMcp.MDHarborReferenceToolset` | メタデータ確認と参照の双方向検索 |
| Structure | `MDHarborMcp.MDHarborStructureToolset` | 1 つの原文の見出し、タスク、表、図、Unreal リンクの検索 |
| Verification | `MDHarborMcp.MDHarborToolset` | 一時作業領域で実際のエディタ処理を検証 |

MCP を直接使う場合は、初期化後に `tools/call` に以下のパラメーターを送れます。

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

プロトコルのエラーと `isError` を確認してから、応答のテキスト部分を解析し、`returnValue` 内の JSON 文字列を読み取ります。PowerShell 版は両段階を処理します。データを使う前に `ok` と `error` を確認します。

### Library

すべてのライブラリ操作で `session` を明示します。エディタのライブラリは `project`、一時文書は有効な検証セッションのトークンを使います。未知または期限切れのトークンは拒否されます。

| ツール | 主な引数と動作 |
| --- | --- |
| `DescribeLibrary` | 投稿前に対象プロジェクト、範囲、文字数・添付上限を確認します。 `extensions[]` の各要素に `id`、`enabled`、`registered`、`languages` が返ります。ブラウザーの準備状態は別に確認します。 |
| `ListEditorCommands` | `surface` は `document`、`inline`、`cell` のいずれかです。`query` は空欄にするか、名前、`/alias`、翻訳済みの表示名、キーワードで検索します。`offset` と `limit` は `ListDocuments` と同じです。 |
| `ListDocuments` | `query` に検索語または空文字列を指定し、公開済みのメタデータと ID を取得します。 |
| `GetDocument` | `documentId` から順序付きのシート ID、添付、下書きの有無を取得します。 |
| `ReadSheet` | `documentId`、`sheetId` と任意のページ指定で本文を取得します。全体の読み込みにはリビジョンが付きます。 |
| `SearchText` | `query` と `documentId` を指定します。空の ID なら公開済みシート全体をコード例も含めて原文検索します。 |
| `ValidateLinks` | `documentId` を指定し、無効な参照先のシート、表示名、行番号、理由を調べます。 |
| `ExportMarkdown` | `documentId` から書き出しフック適用後の結合済み Markdown と添付名を取得します。ファイルは作りません。 |
| `ImportMarkdown` | `title`、`folder`、`markdown` を含む `submission` でプレビューします。適用時は返された `documentId` を `expectedId` に設定し、`revision`、`bApply: true`、必要に応じて実名の `name` と Base64 の `data` を持つ `media` を指定します。 |
| `ImportSheet` | `documentId` と同じ構造の `submission` を使い、`folder` は省略します。返された `sheetId` を `expectedId` とし、確認した `revision` で適用します。 |
| `PatchSheet` | `documentId`、`sheetId`、`revision`、空でない検索文字列 `before`、置換文字列 `after` を指定します。`line`、`offset`、`changed` と長さを確認し、`bApply: true` で適用します。 |
| `PatchRanges` | `documentId`、`sheetId` と、`revision` および原文位置の昇順に並べた 1～32 件の編集を含む `patch` を渡します。プレビュー後、同じ内容に `previewId` と `bApply: true` を追加して一度だけ公開します。 |
| `UpdateSheet` | `documentId`、`sheetId`、全文の `markdown`、`revision` を指定します。先にプレビューし、`bApply: true` で適用します。 |
| `OpenDocument`, `OpenSheet` | 文書 ID と任意のシート指定でプロジェクトの画面を移動します。編集中は移動できない場合があります。 |

小さな修正や 1 箇所を `ResolveReference.markdown` に置き換えるときは `PatchSheet` を使います。大文字・小文字、空白、改行を含めて完全一致します。コード内にも同じ文がある場合を考慮し、一意になる前後の文字を含めます。該当なし、重複、重なる一致は失敗します。`after` を空にすると該当部分だけを削除します。

更新の前に必ず**1 回で**シート全体を読みます。既定の上限は 65,536 で、必要に応じて通知された最大値まで増やせます。対象外の文、改行、リンク名は維持します。リビジョン不一致、編集中、下書きあり、新たなリンク切れは公開を妨げます。ほかの人の変更があれば、古い内容を再適用せずに読み直して比較してください。

### References

| ツール | 主な引数と動作 |
| --- | --- |
| `FindOwners` | `query` と任意の `bNative`、`bAssets` を指定します。結果が途中で切れたら条件を絞ります。 |
| `ListMembers` | `owner`、`query` と `kind` に `all`、`property`、`function` のいずれかを指定します。直接宣言したメンバーだけなら `bIncludeInherited` を false にします。 `kind = 'parameter'` の場合は `owner` に関数リンクの完全な宛先を渡します。結果には `parameter`、`functionTarget` と `direction`（`input`、`output`、`return`）が含まれます。 |
| `ResolveReference` | `target` にオブジェクトパスまたは `ueasset:` の参照先を渡し、正規のリンクと公開情報を取得します。 |
| `InspectMarkdown` | `markdown` の原文位置を公開せずに確認します。メタデータを得るには `bResolve` を指定します。 |
| `ListReferences` | `session` と `documentId` で文書からの参照を取得します。現在のページの詳細には `bResolve` を使います。 |
| `FindBacklinks` | `session`、`target`、`documentId` を指定します。ID が空ならライブラリ全体が対象です。所有元を選ぶとメンバーも検索し、メンバーを選ぶと同じ参照先に限定します。 |

編集前に `InspectMarkdown` で未変更の原文を調べます。`bResolve` が false でも各行に `syntax`、`owner`、`kind`、必要なら `member`、読みやすい `caption` が返ります。範囲は UTF-16 の 0 始まりで終端を含みません。`start…end` はリンク全体、`labelStart…labelEnd` は元の表示名、`targetStart…targetEnd` は `ueasset:` を含む参照先で、外側の山括弧・引用符・タイトルは除きます。正規化した参照先と元の綴りが異なる場合があるため、置換前に原文を切り出します。位置情報は同じリビジョンにだけ使います。

`ListReferences` と `FindBacklinks` は同じ行の同じ参照先をまとめます。0 行目は手動の文書関連付けです。個人の下書きは `bIncludeDrafts` を明示的に有効にした場合だけ対象になります。

### Structure

`source = @{ session = 'text'; markdown = $body }` でファイルを開かずに文字列を調べます。公開シートは `source = @{ session = 'project'; documentId = $id; sheetId = $sheetId }` を使います。検証中は有効なトークンに差し替えられます。文字列とシート ID を併記すると失敗します。開いている文書、個人の下書き、アセットレジストリは変更しません。

各結果に本文の識別子 `sourceId` が含まれます。次の `source` に加えると古いブロック ID や位置の使用を防げます。識別子を省略したアウトラインは新しい確認の開始です。編集用リビジョンは `Library.ReadSheet` で全体を読んだ場合のみ取得できます。

| ツール | 主な引数と動作 |
| --- | --- |
| `Outline` | `source` と `filter` に `all`、`headings`、`lists`、`tables`、`diagrams` のいずれかを指定します。各行は元の `block`、1 始まりの `line`、絶対位置 `start` と範囲に含まれない終端 `end` を保持します。`parentHeading` は直近の親見出しか `-1` です。 |
| `ReadSection` | `source` と `block` を指定します。見出しには子要素と同じ階層以上の次の見出し直前の空白を含みます。`bBlockOnly` で見出し記号と題名だけを読みます。他のブロックは正確な Markdown を返します。`offset`、`nextOffset` は返された `start` からの相対位置です。 |
| `ReadTableRange` | `source`、表の `block`、`B3`、`A1:C4`、`A:B` などの `address` を指定します。原文順に最大 100 座標を調べます。結合で覆われた位置を指定しても、`cells` は結合元を 1 回だけ含みます。 |
| `ListTasks` | `source` と任意の `bOpenOnly` を渡し、項目番号、階層、完了状態、本文を得ます。Markdown のチェック記号には `checkOffset` と括弧内の実文字 `checkText` も付きます。 |
| `ListSectionReferences` | `source` と任意の `block` を渡します。既定の `-1` はシート全体です。所有元とメンバー、原文範囲、ブロック、親見出し、表内なら `address` を出現ごとに返します。返された対象を `References.ResolveReference` に渡すと UE 側の情報を取得できます。 |

`diagrams` はエディタの言語判定で `mermaid` と `mmd` のコードブロックを抽出します。`previewAllowed` は長さと設定上の制約を確認します。true でも構文の正しさや描画機能の導入は保証しません。

`ReadTableRange` は復号済みの `text` を返します。エスケープや HTML は `start` と `end` の間の原文と異なる場合があります。編集前にその部分を読みます。行が短いなど、該当する原文のセルが特定できない場合は範囲が付きません。

1 回の上限は 65,536 UTF-16 コード単位と 4,096 物理行です。縦棒を含む連続行の行数 ×（1 行の縦棒の最大数 + 1）は 32,768 セル以内にします。公開文書の構造照会と `PatchRanges` は最大 128 シート、管理ファイル 512 KiB までです。本文は指定シートだけを要求します。より大きな原文は `Library.ReadSheet` で読み、意味の完結した部分を `text` モードで調べます。位置は抜き出した部分を基準にします。

#### 表の中のリフレクション対象プロパティを探す

文字列を直接渡す例です。エディタウィンドウは開かず、型の読み込みも行いません。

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

#### 複数箇所の修正を確認する

複数のタスクや表示名に同じ文言がある場合は `PatchRanges` を使います。各 `offset` は変更前の原文基準です。大文字・小文字を区別する空でない `before` に、空でない `after` または `bDelete: true` を指定します。隣接は可能ですが重複や CRLF・Unicode 文字の分断はできません。例では先にライブラリで選んだシートの未完了チェック項目を先頭から 2 件プレビューします。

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

対象タスクと位置を確認し、`$patch.previewId = $plan.previewId` と `$patch.bApply = $true` を加えて同じ引数の `PatchRanges` を一度だけ呼びます。変更の内容や順序、UE プロセス、範囲、リビジョンが変わると計画は無効です。1 件でも照合に失敗すれば要求全体が拒否されます。次の編集前に公開済みのシートを読み直します。

## デスクトップを操作せずに検証する

[レビュー手順](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Workflows/Invoke-MDHarborReviewWorkflow.ps1)は一時ライブラリに日本語のシートを 2 枚取り込み、確認用トークンで選択箇所を編集し、書き出した Markdown を検証します。実行方法とオフラインの再試行テストは[検証ガイド](Testing.md)を参照してください。

単発の一括検証には `RunScenario` を使います。非表示の作業領域で 1～64 操作を実行し、成功・失敗にかかわらず解放します。検証に失敗すると `failedAt` を返して停止します。既存セッションを引き継ぐことはできません。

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

[構造検証](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborStructureChecks.ps1)は直接渡した文書と一時ライブラリで上記の例を確認します。セッションを使う他の検証とは別々に実行します。

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborStructureChecks.ps1"
```

`Describe` は検証用データ、操作名、パラメーターを列挙します。`BeginSession` は隔離したエディタを 1 つ開きます。`Perform` は 1～64 操作を順に進めて最初の失敗で止まり、`Inspect` は状態を返し、`EndSession` は領域を解放します。同時に使用できるのは 1 セッションです。検証中のライブラリ操作には必ず返されたトークンを指定します。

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

### 見たまま編集を検証する

同じ一時ライブラリに取り込んだシートも検証できます。先に `preview` で初期編集を終了します。`openSheet` は同じセッションの文書 ID とシート ID のみを受け取ります。検証用文書は 12 シートまで、各 65,536 UTF-16 コード単位までです。

`reference` は解決できる所有元または公開メンバーを `text` に指定します。選択画面で 1 件選んだ結果を実際の編集処理に渡します。空段落で `target = 'card'` を指定すると対応するスラッシュコマンドを確認できます。`target = 'inline'` と位置・長さで選択範囲をリンク名として維持します。表は `range` で 1 セルを選び `target = 'cell'` を使います。既存の文字がリンク名になり、空のセルは既定の表示名を使います。複数セル、画像や複数行を含むセルは使えません。

以下では先に用意した接続情報とツールセットを使い、一時文書を作成して検証画面で開きます。先頭 5 文字をリンクにして、保存後に閲覧へ戻ることを確認します。次に同じシートの 1 箇所を置き換えます。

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

成功時の `actionsMs` はエディタの同期処理時間です。最も遅い操作は `peakMs` と `peakIndex`、状態の取得時間は `inspectMs` です。HTTP の待ち時間、シリアライズ、未完了のブラウザー描画は含みません。失敗したら即時停止し、それまでの操作は調査用に残ります。

[操作検証](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1)と[ライブラリ検証](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLibraryChecks.ps1)は順に実行します。テスト本文の言語は `-Language ja` で日本語、`en` で英語です。5.1 では書き出した Markdown のリンク表記、表示名、表構造を検証します。PowerShell 7 ではさらに `ConvertFrom-Markdown` を使って実際の表示も確認します。URL は開きません。操作検証では Slate の入力・変換・ドロップ処理を呼びます。OS の IME や Explorer は自動操作しません。

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1" -Language en
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLibraryChecks.ps1"
```

### ウィンドウを開かずに表の編集を検証する

`RunScenario` に `table` を指定します。`range` で移動元を選び、`exchange` には移動先の左上のセルを渡します。`A2:B2` を `B2` に移すと `A2` に `Board` が入り、`B2:C2` に `Box` と `Cut` が並びます。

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

- `row` または `column` の `target` に `beforegroup` または `aftergroup` を指定すると、選択した数だけ空の行や列を前後に挿入します。
- `range` で範囲を選び、`row` または `column` に `target = 'select'` を指定すると、選択範囲にかかる行または列の全体を選べます。単一セルと結合セルでは、`cellMode` の `edit` と `select` で編集・選択を切り替えます。入力前に `cellEditing` を確認できます。
- `sort` の対象は選択終点の列です。`target` に `ascending`（昇順）、`descending`（降順）、`clear`（元の順に戻す）、`apply`（表示順を表に反映）を指定します。反映は 1 回の Undo で戻せます。`Inspect` と `expect` の `sortColumn` と `sortDirection` は表示を並べ替えていないときは空文字です。
- `fill` と `repeat` では `target` に終点のセルを指定します。`text = 'blanks'` を追加すると既存の表の空欄だけを埋めます。
- `size` の `target` は `row`（最小高さ 32～812 px）、`column`（余白を含む列幅 72～1216 px）、`percent`（表幅 20～100%）のいずれかです。`text` に整数の文字列か `auto` を指定します。`fit` の `column` は選択列で余白を埋め、`fixed` は現在の列幅をピクセルで固定します。
- セルを 1 つ選択し、`cellBlock` に `target = '/h2'` を渡すと末尾に見出しが入ります。検証で使えるのはセルに対応する組み込みコマンドだけです。選択ダイアログや拡張処理の呼び出し、表の入れ子は対象外です。
- `web` はブロックの `index` と表示形式 `target = 'card'` または `'inline'` を指定します。`text` に HTTP(S) の URL、必要に応じて `offset` と `length` に選択範囲を渡します。リンク全体の表示を切り替えるときは `text` を省略します。既存のカードでは `target` を `title`、`description`、`address` にして各欄を更新できます。通信やクリップボード操作は行いません。
- セッション中は `Inspect` で `fillColumn`（未設定時は空欄）、`widthPercent`、`columnPixels`、`rowPixels` を確認できます。ピクセル値が 0 の場合は、選択範囲に共通する寸法を取得できていません。

### Mermaid の原文と描画を個別に検証する

操作検証では `/mermaid` を挿入し、原文を編集、保存して開き直します。結果は `mermaid.source` と `mermaid.rendering` に分かれます。既定の非表示検証では描画は `skipped`、理由は `hidden` です。

`-Visible` を付けると主画面にフォーカスを奪わない検証ウィンドウを表示できます。プレビューの起動を待ち、`unavailable` または `installing` なら原文保存を検証して描画を省略した理由を記録します。描画中の予期しないエラー、時間切れ、描画機能の消失は失敗です。`-Visible -RequireMermaid` では構文エラーからの復帰、テーマ変更、リビジョン追跡、編集・閲覧両モードの再描画を必須にします。

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1" -Visible -RequireMermaid
```

描画が必要なテストの前に[操作ガイド](Guide.md)に従い Mermaid 拡張を導入・有効化します。`Install-Mermaid.bat -Check -NoPause` で実行環境を検証できます。描画が有効なら `theme` と `refresh` は閲覧中も編集中も使えます。`code` は編集時専用です。検証ツールからソフトウェアの導入はできません。

[AI skills](Skills.md)
