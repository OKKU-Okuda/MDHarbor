# 通过 Unreal MCP 使用 MDHarbor

在 Unreal Editor 5.9 中打开目标项目，启用 MDHarbor、内置的 Unreal MCP 服务器及其工具集注册功能。使用 Development Editor 构建，并将服务器限制在本机回环地址。示例在项目根目录用 Windows PowerShell 5.1 或 PowerShell 7运行。创建内容前请查阅 [Markdown 格式](Markdown.md)。

> 开发脚本位于 MDHarbor 仓库根目录。请获取完整仓库，在 `MDHarborSample.uproject` (./) 下运行脚本示例。 [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

## 预览并导入外部 Markdown 文件

准备一个 UTF-8 的 `.md` 或 `.markdown` 文件。可带 UTF-8 BOM。将 PNG、JPEG 或 WebP 图片放到同级的 `Attachments` 目录。`Factory floor.png` 的引用写作 `![Factory floor](Attachments/Factory%20floor.png)`，`Café #1.png` 写作 `![Map](Attachments/Caf%C3%A9%20%231.png)`。磁盘文件名保持原样。导出会保留链接的写法，不处理未引用的文件。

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

换成自己的文件和目录。省略 `Folder` 可使用文档库根目录。用 `Title` 覆盖默认的文件名标题。有多个编辑器进程时，在 `ExpectedProcessId` 中指定目标 PID。预览不会创建文档或暂存媒体。若重名，会生成包含文件夹路径的新 ID。

核对目标位置和所有图片名称。以下命令对确认过的导入计划**只执行一次**。纯文本可省略 `-IncludeAttachments`。在项目会话中加 `-Open` 可在发布后立即打开文档。

```powershell
$result = & $import @options -Plan $plan -IncludeAttachments -Apply
$result | Select-Object applied, opened, documentId, sheets, attachments
```

客户端发送 JSON 文本和明确批准的图片数据。此操作不允许向服务器传入任意系统路径。原文件保留在原处。超时后先用 `GetDocument` 检查确认过的 ID。如果编辑器无法切换文档，即使导入成功也可能返回 `opened = false`。

### 把工作表追加到已有文档

从 `ListDocuments` 选择已发布的文档 ID，用 `AppendTo` 代替 `Folder`。本例在刚创建的文档中添加一张纯文本工作表。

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

核对工作表名称和附件列表。同一计划仅应用一次。如果新工作表引用图片，请在下一条命令中加上 `-IncludeAttachments`。

```powershell
$added = & $import @more -Plan $proposal -Apply
$added | Select-Object applied, documentId, sheetId
```

现有工作表的 ID、顺序和内容不变。正在编辑、存在草稿、附件重名或清单已被外部修改时无法追加。请重命名冲突的新附件并更新对应链接。已确认的 Markdown 或图片名称列表有变动时需要重新预览。预览仅检查引用的图片名称，应用时才读取图片数据。

### 限制

- 文本上限为 1,048,576 个 UTF-16 代码单元。图片最多 32 个，Base64 编码前共 4 MiB。更大的媒体或视频请用编辑器的文件选择器。
- 本地文件使用 `Attachments/` 下的实际文件名。Markdown 中允许一层 UTF-8 百分号编码。保留原始 `+`，避免编码的百分号、路径分隔符和控制字符。不要使用符号链接、盘符路径、任意上级路径或网络共享。HTTP 和 HTTPS 目标仍为链接。
- 代码块、行内代码和注释中的示例链接不会建立依赖关系。导入时将实际媒体路径改为相对工作表的位置，导出时改为相对同级附件目录的位置。

## 连接并检查结果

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

分页列表的 `offset` 从零开始，`limit` 在 1 到 100 之间。文本的偏移和长度按 UTF-16 代码单元计算。沿用返回的 `nextOffset`，直至其为 `-1`。为避免拆分代理项对，页面可能提前结束。行号从 1 开始。

### 查找可用的斜杠命令

使用 `Library.ListEditorCommands` 查看当前编辑区域已启用的命令。`items[]` 中的每一项都包含 `command`、`aliases`、`label`、`description` 和 `owner`。提供方为 `MDHarbor` 或扩展 ID。列出命令不会调用内容块工厂。

```powershell
$catalog = @{ session = 'project'; surface = 'cell'; query = ''; offset = 0; limit = 50 }
do {
    $commands = Invoke-MDHarborTool @library -Name ListEditorCommands -Arguments $catalog
    if (-not $commands.ok) { throw $commands.error }
    $commands.items | Select-Object command, aliases, label, description, owner
    $catalog.offset = $commands.nextOffset
} while ($catalog.offset -ge 0)
```

## 链接原生类型、Blueprint 成员和数据资产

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

把返回的 `markdown` 插入正文或单元格。原生类型用 `/Script/Module.Class`，Blueprint 和数据资产使用 `/Game/Example/BP_Bench.BP_Bench` 等对象路径。片段 `#property/Name` 或 `#function/Name` 标识具体成员。名称中的保留字符使用百分号编码。显示文字可以单独翻译或修改。

```markdown
[Actor](ueasset:/Script/Engine.Actor)
[Location getter](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation)
[Location result](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation/parameter/ReturnValue)
[Overlap event](ueasset:/Script/Engine.Actor#property/OnActorBeginOverlap)
[Bench cost](ueasset:/Game/Example/BP_Bench.BP_Bench#property/Build%20Cost)
```

公开的事件分发器是设有 `event` 的属性。可通过实现类找到原生接口函数。选中的类保留为 `owner`，若类本身尚未声明该函数，`declaredBy` 会记录接口。`editable` 取决于选中的类或实例。显示名可包含标点。Blueprint 函数 `Is Ready?` 的片段为 `#function/Is%20Ready%3F`。请避免手工拼写片段。

工作台路径仅为示例。请使用编辑器返回的反射名称。无法打开 `ueasset:` 的 Markdown 查看器也可以显示标签。工具只读取元数据，不运行业务逻辑、不调用函数，也不展示实例值。

## 工具集

UE 5.9 忙碌时可能在**执行前**明确拒绝请求。只有 `list_toolsets` 和 `call_tool` 收到完全匹配的拒绝消息时，客户端才会等待重试，每次操作最多等待 45 秒。向 `Connect-MDHarborProject` 或 `Connect-MDHarbor` 传入 `-SlowTaskTimeoutSeconds 0` 可立即失败。用 `$client.SlowTaskWaits` 查看等待次数。超时、响应丢失、工具失败都不会自动重试。再次写入前要检查目标文档和当前修订版。

[本地 PowerShell 客户端](../../.agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1)通过 `http://127.0.0.1:18590/mcp` 初始化会话并核对服务器身份，接着调用 `tools/list` 和 `list_toolsets`，再通过 `call_tool` 分派请求。遵守编辑器的 MCP 访问设置。简称对应以下注册名。

| 简称 | 注册名 | 用途 |
| --- | --- | --- |
| Library | `MDHarborMcp.MDHarborLibraryToolset` | 读取、验证、导出和发布 Markdown |
| References | `MDHarborMcp.MDHarborReferenceToolset` | 查看元数据，双向查找链接 |
| Structure | `MDHarborMcp.MDHarborStructureToolset` | 定位同一份源码中的标题、任务、表格、图表和 Unreal 链接 |
| Verification | `MDHarborMcp.MDHarborToolset` | 在临时工作区测试真实编辑器的行为 |

直接使用 MCP 的客户端可在初始化后将这些参数传给 `tools/call`。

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

先检查协议错误和 `isError`，再解析响应中的文本并解码 `returnValue` 中的 JSON 字符串。PowerShell 客户端处理这两层解析。使用数据前检查 `ok` 和 `error`。

### Library

文档库的每次调用都需明确指定 `session`。编辑器文档库用 `project`，临时文档用有效的验证会话令牌。未知或过期的令牌会被拒绝。

| 工具 | 主要参数与行为 |
| --- | --- |
| `DescribeLibrary` | 提交内容前确认项目、作用范围、文本和媒体上限。 `extensions[]` 中的每一项都返回 `id`、`enabled`、`registered` 和 `languages`。浏览器是否就绪需另行确认。 |
| `ListEditorCommands` | 将 `surface` 设为 `document`、`inline` 或 `cell`。`query` 可留空，也可按名称、`/alias`、本地化标签或关键词搜索。`offset` 和 `limit` 的用法与 `ListDocuments` 相同。 |
| `ListDocuments` | 在 `query` 中传入搜索词或空字符串。返回已发布的元数据和 ID。 |
| `GetDocument` | 指定 `documentId`，取得有序的工作表 ID、附件及草稿标记。 |
| `ReadSheet` | 传入 `documentId`、`sheetId` 和可选的文本分页参数。一次读取完整文本时会返回修订版。 |
| `SearchText` | 传入 `query` 和 `documentId`。ID 为空时搜索所有已发布工作表的源文本，含代码示例。 |
| `ValidateLinks` | 指定 `documentId`，按工作表、标签、行号和原因排查失效目标。 |
| `ExportMarkdown` | 传入 `documentId`，取得经过导出钩子处理后的合并 Markdown 和附件名称，不写入文件。 |
| `ImportMarkdown` | 在 `submission` 中传入 `title`、`folder` 和 `markdown` 进行预览。应用时将返回的 `documentId` 设为 `expectedId`，传入 `revision`、`bApply: true`，必要时附上带原始 `name` 和 Base64 `data` 的 `media` 项。 |
| `ImportSheet` | 传入 `documentId` 并使用同一 `submission` 结构，省略 `folder`。应用时将返回的 `sheetId` 用作 `expectedId`，使用已确认的 `revision`。 |
| `PatchSheet` | 传入 `documentId`、`sheetId`、`revision`、非空原文 `before` 和替换文本 `after`。检查 `line`、`offset`、`changed` 与长度后，再以 `bApply: true` 提交。 |
| `PatchRanges` | 传入 `documentId`、`sheetId` 和 `patch`。补丁含 `revision` 及按原始位置升序排列的 1 到 32 项编辑。核对预览后，在相同补丁中加入 `previewId` 和 `bApply: true`，仅发布一次。 |
| `UpdateSheet` | 指定 `documentId`、`sheetId`、替换全文 `markdown` 和 `revision`。先预览，再用 `bApply: true` 提交。 |
| `OpenDocument`, `OpenSheet` | 根据文档 ID 和可选的工作表选择，在项目界面中跳转。正在编辑时跳转可能被阻止。 |

使用 `PatchSheet` 修正一小处内容或把一个短语替换为 `ResolveReference.markdown`。大小写、空白和换行符必须完全一致。请提供足够的上下文，确保只有一处匹配，注意代码块中也可能出现相同文本。没有匹配、重复或重叠都会失败。`after` 为空时仅删除匹配的文本。

每次更新前都要在**一次调用中**读取整张工作表。默认上限是 65,536，可按需提高到返回的最大值。保留未改动的文字、换行和链接标签。修订版过期、正在编辑、本地草稿或新增的无效链接都会阻止发布。如果文档发生变化，先重新读取并比较，避免用过期替换覆盖他人的工作。

### References

| 工具 | 主要参数与行为 |
| --- | --- |
| `FindOwners` | 传入 `query` 和可选的 `bNative`、`bAssets`。若结果被截断，请缩小搜索范围。 |
| `ListMembers` | 传入 `owner`、`query` 和 `kind`，类型为 `all`、`property` 或 `function`。`bIncludeInherited` 为 false 时仅列出自身声明的成员。 指定 `kind = 'parameter'` 时，将完整的函数链接目标作为 `owner` 传入。结果包括 `parameter`、`functionTarget` 和 `direction`（`input`、`output` 或 `return`）。 |
| `ResolveReference` | `target` 可为对象路径或 `ueasset:` 地址，返回规范链接与公开元数据。 |
| `InspectMarkdown` | 用 `markdown` 检查源码中的位置，无需发布。加 `bResolve` 可取得元数据。 |
| `ListReferences` | 用 `session` 和 `documentId` 查看向外引用。加 `bResolve` 获取当前页详情。 |
| `FindBacklinks` | 传入 `session`、`target` 和 `documentId`。ID 为空则搜索整个文档库。选所有者时包含其成员，选成员时仅匹配该成员。 |

编辑前用 `InspectMarkdown` 检查原始字符串。即便 `bResolve` 为 false，每项也提供 `syntax`、`owner`、`kind`、可选 `member` 和可读的 `caption`。所有范围都从零开始，按 UTF-16 计，且不含终点。`start…end` 表示完整链接，`labelStart…labelEnd` 表示原始标签，`targetStart…targetEnd` 表示含 `ueasset:` 的地址，不含外层尖括号、引号和标题。规范化的目标与原文可能不同，替换前请截取原始子串。偏移量仅适用于同一修订版。

`ListReferences` 和 `FindBacklinks` 对同一行的同一目标去重。第 0 行表示手动关联的文档。只有显式启用 `bIncludeDrafts` 时才包含个人草稿。

### Structure

用 `source = @{ session = 'text'; markdown = $body }` 检查传入的字符串，无需读取文档库文件。已发布的工作表使用 `source = @{ session = 'project'; documentId = $id; sheetId = $sheetId }`，也可以换成有效的验证令牌。内联文本与工作表 ID 不能混用。这些工具不会改动打开的文档、个人草稿或资产注册表。

每项结果都包含文本指纹 `sourceId`。把它加入下一次调用的 `source`，可拒绝过期的块 ID 和位置。省略指纹获取新大纲会开始新一轮核对。只有完整的 `Library.ReadSheet` 才提供编辑修订版。

| 工具 | 主要参数与行为 |
| --- | --- |
| `Outline` | 传入 `source` 和 `filter`，筛选值为 `all`、`headings`、`lists`、`tables` 或 `diagrams`。每项保留原始 `block`、从 1 开始的 `line`、绝对位置 `start` 和不包含在范围内的 `end`。`parentHeading` 是最近的父标题或 `-1`。 |
| `ReadSection` | 传入 `source` 和 `block`。标题范围包括所有下级内容以及下一个同级或更高级标题之前的空白。用 `bBlockOnly` 只读标题标记和标题文字。其余块返回精确的 Markdown。`offset`、`nextOffset` 相对于返回的 `start`。 |
| `ReadTableRange` | 传入 `source`、表格 `block` 以及 `B3`、`A1:C4` 或 `A:B` 等 `address`。按源码顺序最多检查 100 个坐标。即使选中了合并单元格的覆盖区域，`cells` 也只包含一次合并起点。 |
| `ListTasks` | 传入 `source` 和可选的 `bOpenOnly`。返回列表项索引、嵌套深度、勾选状态和文字。原生 Markdown 复选框还会返回 `checkOffset` 及括号中的原始字符 `checkText`。 |
| `ListSectionReferences` | 传入 `source` 和可选的 `block`。默认 `-1` 搜索整张表。每次出现都单独返回所有者、成员、源码范围、块、父标题和表格中的 `address`。将返回的目标传给 `References.ResolveReference` 可获取编辑器元数据。 |

`diagrams` 用编辑器的语言解析器识别 `mermaid` 和 `mmd` 代码块。`previewAllowed` 检查源码长度及配置策略。返回 true 不表示已验证语法或安装渲染器。

`ReadTableRange` 返回解码后的 `text`。转义符和 HTML 可能与 `start` 到 `end` 之间的原文不同。编辑前先读取原始子串。无法识别对应的源码单元格时不会返回范围，例如某行缺少列时。

每次调用最多 65,536 个 UTF-16 代码单元和 4,096 个物理行。包含竖线的连续行数乘以该区域单行最大竖线数加一，结果不得超过 32,768 个单元格。已发布文档的结构查询和 `PatchRanges` 支持最多 128 张工作表和不超过 512 KiB 的清单。只读取指定工作表的正文。更大的文本请用 `Library.ReadSheet` 读取，再以 `text` 模式检查可独立解析的完整片段。偏移量相对于该片段。

#### 定位表格中的反射属性

此示例直接传入文本，不打开编辑器窗口，也不加载反射类型。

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

#### 核对多处源码修改

多个任务或标签用词相同时可使用 `PatchRanges`。每个 `offset` 都基于原文。指定非空、大小写敏感的 `before`，并提供非空的 `after` 或明确的 `bDelete: true`。范围可以相邻，但不能重叠或拆分 CRLF 和 Unicode 字符。示例预览在前面所选工作表中勾选前两个未完成的 Markdown 任务。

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

核对任务及位置。应用时加入 `$patch.previewId = $plan.previewId` 和 `$patch.bApply = $true`，用相同参数调用 `PatchRanges` 一次。编辑项或顺序、编辑器进程、范围或修订版发生变化都会使计划失效。任何一项匹配失败都会拒绝整个请求。继续编辑前重新读取已发布的工作表。

## 无需操作桌面的验证

[核对工作流](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Workflows/Invoke-MDHarborReviewWorkflow.ps1)在临时文档库中导入两张日语工作表，使用核对令牌编辑选定文本并检查导出的 Markdown。参照[验证指南](Testing.md)运行该工作流和离线请求分派测试。

用 `RunScenario` 执行一次独立的批处理。它创建隐藏的测试环境，运行 1 到 64 个动作。无论成功或失败都会释放工作区。断言失败时返回 `failedAt` 并停止。已有会话时不会接管该会话。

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

[结构检查](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborStructureChecks.ps1)使用内联文档和临时文档库验证这些示例。请与其他使用会话的检查分开运行。

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborStructureChecks.ps1"
```

`Describe` 列出当前测试数据、动作名称和参数。`BeginSession` 打开一个隔离的编辑器，`Perform` 顺序执行 1 到 64 个动作，遇到第一个错误即停止。`Inspect` 返回当前状态，`EndSession` 释放工作区。同时只能使用一个会话。演练中的所有文档库操作都要传入返回的令牌。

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

### 验证可视化编辑器

可以检查导入到同一临时文档库的工作表。先用 `preview` 结束初始编辑。`openSheet` 只接受本次会话中的文档 ID 和工作表 ID。测试文档上限为 12 张工作表，每张 65,536 个 UTF-16 代码单元。

`reference` 的 `text` 必须是可解析的所有者或公开成员。该动作将选择器中的单次选择传给实际编辑回调。对空段落使用 `target = 'card'` 可验证对应的斜杠命令。使用 `target = 'inline'`、偏移和长度可保留选中文字作为标签。表格中用 `range` 选择一个单元格并指定 `target = 'cell'`。现有文字成为标签，空单元格使用默认标签。多选、含图片或多行文本的单元格会被拒绝。

以下独立演练使用前面的连接和工具集参数。它创建临时文档，在验证编辑器中打开，把前五个字母变成链接，再检查保存后是否回到阅读模式。第二步会在同一工作表中修改一个短语。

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

批处理成功时，`actionsMs` 表示编辑器同步操作耗时，`peakMs` 和 `peakIndex` 表示最慢的动作，`inspectMs` 表示状态采集耗时。这些数据不含 HTTP 调度、序列化和待完成的浏览器渲染。失败时立即停止，保留之前的动作以便排查。

按顺序执行[交互检查](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1)与[文档库检查](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLibraryChecks.ps1)。`-Language ja` 选择日语测试文本，`en` 选择英语。文档库检查会验证导出的 Markdown 标签和表格结构。PowerShell 7 还会使用 `ConvertFrom-Markdown` 独立渲染，无需打开 URL。交互检查调用 Slate 的文本输入、输入法组合及文件拖放处理程序，不自动控制操作系统的输入法或 Explorer。

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1" -Language en
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLibraryChecks.ps1"
```

### 在不打开窗口的情况下验证表格编辑

在 `RunScenario` 中使用 `table` 测试数据。用 `range` 选择源区域，将目标左上角的单元格传给 `exchange`。把 `A2:B2` 移到 `B2` 后，`A2` 的值变为 `Board`，`B2:C2` 依次为 `Box` 和 `Cut`。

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

- 将 `row` 或 `column` 的 `target` 设为 `beforegroup` 或 `aftergroup`，即可在选区前后插入与所选数量相同的空行或空列。
- 用 `range` 选定区域后，将 `row` 或 `column` 的 `target` 设为 `select` 即可选择所涉及的整行或整列。单个单元格或合并单元格可通过 `cellMode` 的 `edit` 和 `select` 切换编辑与选择。输入前可查看 `cellEditing`。
- `sort` 根据选区终点所在列排序。`target` 可设为 `ascending`（升序）、`descending`（降序）、`clear`（恢复原始顺序）或 `apply`（写入当前顺序，可一次撤销）。可用 `Inspect` 或 `expect` 查看 `sortColumn` 和 `sortDirection`。未使用临时排序时，两者均为空字符串。
- 使用 `fill` 或 `repeat` 时，将目标终点单元格填入 `target`。设置 `text = 'blanks'` 只填充现有表格中的空单元格。
- `size` 的 `target` 可设为 `row`（最小高度 32–812 px）、`column`（包括内边距的列宽 72–1216 px）或 `percent`（表宽 20–100%）。在 `text` 中填入整数字符串或 `auto`。使用 `fit` 时，`column` 用所选列填满余宽，`fixed` 按像素固定当前列宽。
- 选中一个单元格，向 `cellBlock` 传入 `target = '/h2'` 即可追加标题。仅支持适用于单元格的本地内置命令。选择对话框、扩展回调和嵌套表格均不支持。
- 对 `web` 指定块的 `index` 和 `target = 'card'` 或 `'inline'`。用 `text` 传入 HTTP(S) 地址，可用 `offset` 和 `length` 指定选区。转换完整链接时省略 `text`。对于已有卡片，将 `target` 设为 `title`、`description` 或 `address` 可编辑对应字段。此操作不使用网络或剪贴板。
- 在会话中用 `Inspect` 查看 `fillColumn`（未设置时为空）、`widthPercent`、`columnPixels` 和 `rowPixels`。像素值为 0 表示无法取得统一尺寸。

### 分别验证 Mermaid 源码和渲染

交互检查会插入 `/mermaid`，编辑源码，保存并重新打开。`mermaid.source` 和 `mermaid.rendering` 分别报告结果。默认的隐藏工作区将渲染标记为 `skipped`，原因为 `hidden`。

添加 `-Visible` 允许在主显示器上打开不抢焦点的验证窗口。脚本等待可选预览加载。若报告 `unavailable` 或 `installing`，则验证回退界面仍可保存源码，并记录跳过渲染的原因。渲染测试中的意外错误、超时或渲染器丢失都会使检查失败。使用 `-Visible -RequireMermaid` 强制检查语法错误恢复、主题切换、修订追踪及编辑和阅读模式下的重绘。

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1" -Visible -RequireMermaid
```

需要渲染结果前，请按[操作指南](Guide.md)安装并启用 Mermaid 扩展。`Install-Mermaid.bat -Check -NoPause` 可检查本地运行环境。渲染器启用后，`theme` 和 `refresh` 在阅读和编辑模式都可用。`code` 要求进入编辑模式。验证工具不能安装软件。

[AI skills](Skills.md)
