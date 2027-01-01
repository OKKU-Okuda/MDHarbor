# Using MDHarbor with Unreal MCP

Open the intended project in Unreal Editor 5.9. Enable MDHarbor, the built-in Unreal MCP server and its toolset registry. Use a Development Editor build. Keep the server on loopback. The examples use Windows PowerShell 5.1 or PowerShell 7 and run at the project root. See the [Markdown reference](Markdown.md) before creating new content.

> Development scripts live at the root of the MDHarbor repository. Run their examples from `MDHarborSample.uproject` (./) in a full checkout. [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

## Preview and import an external Markdown file

Start with one UTF-8 `.md` or `.markdown` file. A UTF-8 byte-order mark is accepted. Put local PNG, JPEG or WebP images in a sibling `Attachments` directory. An image named `Factory floor.png` can be referenced as `![Factory floor](Attachments/Factory%20floor.png)`. For `Café #1.png`, use `![Map](Attachments/Caf%C3%A9%20%231.png)`. Keep the actual filename on disk. The exporter preserves the link spelling. Files in the directory that are never linked are left alone.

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

Replace the file and folder with your own. Omit `Folder` for the library root. Use `Title` to override the filename stem. When several editor processes are running, pass the expected PID in `ExpectedProcessId`. A preview does not create a document or stage media. Name collisions produce a fresh ID, including the folder.

Review the destination and every image name. Run the next command **once** for the reviewed import. Omit `-IncludeAttachments` for a text-only source. Add `-Open` to navigate immediately after publishing in the project session.

```powershell
$result = & $import @options -Plan $plan -IncludeAttachments -Apply
$result | Select-Object applied, opened, documentId, sheets, attachments
```

The client sends JSON text and only explicitly approved image bytes. The server never accepts an arbitrary system path for this operation. The source stays in place. When an operation times out, check the reviewed ID with `GetDocument` before doing anything else. A successful import can still report `opened = false` if the editor cannot switch documents.

### Append a sheet to an existing document

Choose a published document ID from `ListDocuments`. Use `AppendTo` in place of `Folder`. This example adds a text-only sheet to the document just created.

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

Review the proposed sheet name and attachment list. Apply the same plan once. If the new sheet links images, add `-IncludeAttachments` to the next command.

```powershell
$added = & $import @more -Plan $proposal -Apply
$added | Select-Object applied, documentId, sheetId
```

The original sheets retain their IDs, order and contents. An active edit, a draft, an existing attachment of the same name or an externally changed manifest prevents the append. Rename conflicting new media and update its links in the source. A change to the reviewed Markdown or list of image names requires a new preview. Only the names of linked images are reviewed during preview. Image bytes are read on apply.

### Limits

- The text limit is 1,048,576 UTF-16 code units. The image budget is 32 files and 4 MiB in total before Base64 encoding. Use the editor file picker for larger media or video.
- Local filenames are literal names below `Attachments/`. The client can import a single layer of UTF-8 percent encoding in Markdown. Leave `+` literal and avoid encoded percent signs, path separators and control characters. Do not follow symlinks or use drive paths, parent traversal or remote shares. Markdown links to HTTP or HTTPS destinations stay links.
- Code blocks, inline code and comments can contain sample links. They do not establish dependencies. Import rewrites live media paths for the sheet's location. Export rebases them for a Markdown file next to its attachment directory.

## Connect and check the result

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

For paginated lists, `offset` is a zero-based match index and `limit` is 1–100. For text, offsets and limits count UTF-16 code units. Follow `nextOffset` exactly until it is `-1`. A page can end early to keep both halves of a surrogate pair together. Line numbers are one-based.

### Find available slash commands

Use `Library.ListEditorCommands` to discover the enabled commands for the current editing surface. The result lists `command`, `aliases`, `label`, `description` and `owner` for each entry in `items[]`. The owner is `MDHarbor` or an extension ID. Listing commands never calls a block factory.

```powershell
$catalog = @{ session = 'project'; surface = 'cell'; query = ''; offset = 0; limit = 50 }
do {
    $commands = Invoke-MDHarborTool @library -Name ListEditorCommands -Arguments $catalog
    if (-not $commands.ok) { throw $commands.error }
    $commands.items | Select-Object command, aliases, label, description, owner
    $catalog.offset = $commands.nextOffset
} while ($catalog.offset -ge 0)
```

## Link to native types, Blueprint members and data assets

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

Insert the returned `markdown` in prose or a table cell. Native owners use `/Script/Module.Class`. Blueprint and data asset owners use object paths such as `/Game/Example/BP_Bench.BP_Bench`. The fragment identifies `#property/Name` or `#function/Name`. Reserved characters in names are percent-encoded. Display text can be translated or changed independently.

```markdown
[Actor](ueasset:/Script/Engine.Actor)
[Location getter](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation)
[Location result](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation/parameter/ReturnValue)
[Overlap event](ueasset:/Script/Engine.Actor#property/OnActorBeginOverlap)
[Bench cost](ueasset:/Game/Example/BP_Bench.BP_Bench#property/Build%20Cost)
```

An exposed event dispatcher is a property with `event` set. Native interface functions are available through their implementing class. The link keeps the chosen class as `owner` and records the interface under `declaredBy` unless a class already declares that function. The `editable` value reflects the selected class or instance. Use the public name as a caption, including punctuation. A Blueprint function called `Is Ready?` has the fragment `#function/Is%20Ready%3F`. Avoid typing fragments manually.

The bench path is illustrative. Use reflection names returned by the editor. A Markdown reader can display the caption even if it cannot open a `ueasset:` destination. The tools inspect metadata only. They do not run Blueprint logic, call functions or reveal instance values.

## Toolsets

While the editor is busy, UE 5.9 can explicitly refuse a request **before** running it. The client waits up to 45 seconds per operation and retries only that exact response for `list_toolsets` and `call_tool`. Pass `-SlowTaskTimeoutSeconds 0` to `Connect-MDHarborProject` or `Connect-MDHarbor` to fail immediately. Inspect `$client.SlowTaskWaits` to see how often it waited. Timeouts, lost responses and tool failures are never automatically replayed. Check the intended document and its current revision before repeating a write.

The [local PowerShell client](../../.agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1) initializes a session at `http://127.0.0.1:18590/mcp`, checks the server identity, calls `tools/list` and `list_toolsets`, then dispatches through `call_tool`. Respect the editor's MCP access settings. The client's short names map to these registered toolsets.

| Short name | Registered name | Use |
| --- | --- | --- |
| Library | `MDHarborMcp.MDHarborLibraryToolset` | Read, validate, export and publish Markdown |
| References | `MDHarborMcp.MDHarborReferenceToolset` | Inspect metadata and follow links in both directions |
| Structure | `MDHarborMcp.MDHarborStructureToolset` | Navigate headings, tasks, tables, diagrams and Unreal links inside one source |
| Verification | `MDHarborMcp.MDHarborToolset` | Exercise the real editor in a disposable workspace |

A direct MCP client can send these parameters to `tools/call` after initialization.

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

Check protocol errors and `isError`, parse the response's text content, then decode the JSON string in `returnValue`. The PowerShell client handles both layers. Check the resulting `ok` and `error` fields before using returned data.

### Library

All library calls require an explicit `session`. Use the literal `project` for the editor's library or the current verification session token for temporary documents. Unknown or expired tokens are rejected.

| Tool | Main arguments and behavior |
| --- | --- |
| `DescribeLibrary` | Confirm project, scope, text and media limits before submitting content. Each entry in `extensions[]` reports `id`, `enabled`, `registered` and `languages`. Browser readiness is separate. |
| `ListEditorCommands` | Set `surface` to `document`, `inline` or `cell`. Leave `query` blank or search a name, `/alias`, localized label or keyword. Use `offset` and `limit` as for `ListDocuments`. |
| `ListDocuments` | Send `query` or an empty string. Return published metadata and IDs. |
| `GetDocument` | Send `documentId` for ordered sheet IDs, attachments and draft indicators. |
| `ReadSheet` | Send `documentId`, `sheetId` and optional text pagination. A complete read includes a revision. |
| `SearchText` | Send `query` and `documentId`. Use an empty ID for all published sheets. Source search includes code examples. |
| `ValidateLinks` | Send `documentId`. Inspect broken destinations by sheet, label, line and reason. |
| `ExportMarkdown` | Send `documentId`. Get combined Markdown and attachment names after export hooks, without writing any files. |
| `ImportMarkdown` | Send `submission` with `title`, `folder` and `markdown`. Preview first. For apply use the returned `documentId` as `expectedId`, the returned `revision`, `bApply: true` and any `media` entries with literal `name` and Base64 `data`. |
| `ImportSheet` | Send `documentId` with the same `submission` structure and omit `folder`. Apply using the returned `sheetId` as `expectedId` and the reviewed `revision`. |
| `PatchSheet` | Send `documentId`, `sheetId`, `revision`, a nonempty literal `before` and a replacement `after`. Inspect `line`, `offset`, `changed` and lengths. Repeat with `bApply: true` to commit. |
| `PatchRanges` | Send `documentId`, `sheetId` and a `patch` containing `revision` and 1–32 edits in ascending source order. Review the preview, then add `previewId` and `bApply: true` to that same patch to publish once. |
| `UpdateSheet` | Send `documentId`, `sheetId`, complete replacement `markdown` and `revision`. Preview first, then submit with `bApply: true`. |
| `OpenDocument`, `OpenSheet` | Navigate in the project UI with the document ID and optional sheet selection. An active edit can block navigation. |

Use `PatchSheet` for a small correction or to replace a single phrase with `ResolveReference.markdown`. It matches case and whitespace exactly, including line endings. Supply enough context to identify one occurrence, including when a match also appears in a code block. Zero, duplicate or overlapping matches fail. An empty `after` removes only the matched text.

For every update, read the whole sheet in **one** call. The default read limit is 65,536. Increase it up to the reported maximum when necessary. Keep untouched text, line endings and link labels intact. A stale revision, active edit, local draft or new broken link prevents publication. Re-read a changed document and compare before proceeding. Never reapply a stale replacement over someone else's work.

### References

| Tool | Main arguments and behavior |
| --- | --- |
| `FindOwners` | Send `query` with optional `bNative` and `bAssets`. Refine a truncated search. |
| `ListMembers` | Send `owner`, `query` and `kind` of `all`, `property` or `function`. Set `bIncludeInherited` to false for declared members only. For `kind = 'parameter'`, pass the complete function target as `owner`. Results identify `parameter`, `functionTarget` and `direction` (`input`, `output` or `return`). |
| `ResolveReference` | Send `target` as an object path or a `ueasset:` destination. Get a canonical link and exposed metadata. |
| `InspectMarkdown` | Send `markdown` to inspect source positions without publishing. Add `bResolve` for metadata. |
| `ListReferences` | Send `session` and `documentId` for outgoing links. Add `bResolve` for details on the current page. |
| `FindBacklinks` | Send `session`, `target` and `documentId`. An empty ID searches the library. An owner includes its members. A member restricts the result to that exact target. |

Use `InspectMarkdown` to inspect an unmodified source string before editing it. Each row supplies `syntax`, `owner`, `kind`, optional `member` and a readable `caption` even when `bResolve` is false. All spans are zero-based UTF-16 with an exclusive end. Slice `start…end` for the entire link, `labelStart…labelEnd` for the original label and `targetStart…targetEnd` for the destination including `ueasset:`. This last range excludes enclosing angle brackets, quotes and titles. Read the raw substring before replacing it. Normalized targets can differ from the original spelling. Only use offsets from the same source revision.

`ListReferences` and `FindBacklinks` deduplicate the same target on the same line. Line zero identifies a manual document association. Private drafts are excluded unless `bIncludeDrafts` is explicitly enabled.

### Structure

Use `source = @{ session = 'text'; markdown = $body }` to inspect a supplied string without reading any library files. For a published sheet, use `source = @{ session = 'project'; documentId = $id; sheetId = $sheetId }` or substitute a live verification token. Mixing inline text with sheet IDs fails. These tools leave the open document, private drafts and asset registry alone.

Each result includes a `sourceId` fingerprint of the text. Add it to the next `source` to reject stale block IDs and positions. A fresh outline without a fingerprint starts a new review. Only a complete `Library.ReadSheet` supplies an edit revision.

| Tool | Main arguments and behavior |
| --- | --- |
| `Outline` | Send `source` and `filter` of `all`, `headings`, `lists`, `tables` or `diagrams`. Every row retains its original `block`, one-based `line`, absolute `start` and exclusive `end`. `parentHeading` is the closest enclosing heading or `-1`. |
| `ReadSection` | Send `source` and `block`. A heading includes descendants and whitespace before the next heading of equal or lower depth. Set `bBlockOnly` to read its marker and title alone. Other blocks return their exact Markdown. `offset` and `nextOffset` are relative to the returned `start`. |
| `ReadTableRange` | Send `source`, a table `block` and an `address` such as `B3`, `A1:C4` or `A:B`. Inspect up to 100 coordinates in source order. The `cells` array includes each merged origin once, even for a request inside a covered cell. |
| `ListTasks` | Send `source` and optionally `bOpenOnly`. Results include list item index, nesting depth, check state and text. Literal Markdown markers also expose `checkOffset` and the exact character `checkText` between the brackets. |
| `ListSectionReferences` | Send `source` and optionally a `block`. The default `-1` searches the whole sheet. The result includes owner and member identity, source spans, block, parent heading and the cell `address` for links in a table. Each occurrence is separate. Pass a returned target to `References.ResolveReference` for editor metadata. |

The `diagrams` filter identifies `mermaid` and `mmd` fences with the editor's language parser. `previewAllowed` checks the source length and configuration policy. A positive result does not validate diagram syntax or require the renderer to be installed.

`ReadTableRange` returns decoded `text`. Escape sequences and HTML can differ from the raw string between `start` and `end`. Read that original substring before editing. A missing range means the editor could not identify a physical source cell, for example in a short Markdown row.

Each call processes at most 65,536 UTF-16 units and 4,096 physical lines. For contiguous lines containing pipes, the line count multiplied by (the largest pipe count + 1) must fit a budget of 32,768 cells. Published structure queries and `PatchRanges` accept documents with up to 128 sheets and a manifest of at most 512 KiB. Only the selected Markdown body is requested for inspection. For a larger source, use `Library.ReadSheet` and inspect a complete, self-contained excerpt in `text` mode. Its offsets are relative to that excerpt.

#### Locate a reflected property in a table

This example starts with an inline document. It opens no editor window and does not load a reflected type.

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

#### Review changes at multiple source positions

Use `PatchRanges` when two tasks or labels contain the same words. Each `offset` refers to the original source. Supply a nonempty case-sensitive `before`, then a nonempty `after` or explicit `bDelete: true`. Ranges may touch but cannot overlap or split a CRLF or Unicode character. The example previews the first two open Markdown checkboxes on a sheet selected with the library calls above.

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

Review the selected tasks and the proposed offsets. To apply, add `$patch.previewId = $plan.previewId` and `$patch.bApply = $true`, then call `PatchRanges` once with the same arguments. A change to the ordered edits, editor process, scope or revision invalidates the plan. One failing anchor rejects the full request. Read the published sheet again before issuing any further edit.

## Verification without desktop input

The [review workflow](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Workflows/Invoke-MDHarborReviewWorkflow.ps1) imports two Japanese sheets, edits selected text with review tokens and checks exported Markdown in a temporary library. Follow the [verification guide](Testing.md) to run it and the offline dispatch checks.

Use `RunScenario` for one self-contained batch. It creates a hidden fixture, runs 1–64 actions and releases the workspace on success or failure. A failed assertion returns `failedAt` and stops the batch. The call refuses to take over an existing session.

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

The [structure checks](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborStructureChecks.ps1) exercise these examples with inline documents and a disposable library. Run them separately from any session-based checks.

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborStructureChecks.ps1"
```

`Describe` lists current fixtures, action names and parameters. `BeginSession` starts one isolated editor, `Perform` executes 1–64 ordered actions and stops at the first failure, `Inspect` returns the current state, and `EndSession` releases the workspace. Only one session is active at a time. Use the returned token for every library operation in a rehearsal.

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

### Exercise the visual editor

The verification toolset can inspect a sheet imported into the same disposable library. Use `preview` to finish the initial edit first. `openSheet` accepts a document and sheet ID from that session only. It limits fixture documents to 12 sheets of at most 65,536 UTF-16 units each.

The `reference` action requires a resolvable owner or exposed member in `text`. It supplies the result of one picker selection to the real editing callback. Use `target = 'card'` on an empty paragraph to exercise the matching slash command or `target = 'inline'` with an offset and length to preserve selected text as the link caption. For tables, select a single cell with `range` and use `target = 'cell'`. Existing text becomes the caption. Empty cells receive the standard link label. A multi-cell selection or a cell containing a picture or multiple lines is rejected.

The following self-contained rehearsal uses the connection and toolset parameters above. It creates a disposable document, opens it in the verification editor, links its first five letters and checks that saving returns to reading mode. A second step changes one phrase in that same disposable sheet.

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

A successful batch reports synchronous editor work in `actionsMs`, its slowest action in `peakMs` and `peakIndex`, and state capture in `inspectMs`. These measurements exclude HTTP scheduling, serialization and pending browser rendering. A failed batch stops immediately. Earlier actions are retained for inspection.

Run the [interaction checks](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1) and [library checks](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLibraryChecks.ps1) sequentially. Select `-Language ja` for Japanese test text or `en` for English. The library checks verify exported captions and tables in Markdown. PowerShell 7 also renders them independently with `ConvertFrom-Markdown`. No URLs are opened. The interaction driver exercises Slate text input, composition and file-drop handlers. It does not automate an OS input method or Explorer.

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1" -Language en
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLibraryChecks.ps1"
```

### Verify table edits without opening a window

Use the `table` fixture with `RunScenario`. Select the source with `range` and pass the top-left destination cell to `exchange`. Moving `A2:B2` to `B2` leaves `Board` in `A2` and puts `Box` and `Cut` in `B2:C2`.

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

- For `row` or `column`, set `target` to `beforegroup` or `aftergroup` to insert as many empty rows or columns as selected.
- Select a rectangle with `range`. Use `row` or `column` with `target = 'select'` to include each touched row or column. For one cell, including a merged cell, use `cellMode` with `edit` or `select`. Inspect `cellEditing` before sending text.
- The `sort` action uses the column at the end of the selection. Its `target` can be `ascending`, `descending`, `clear` (original order) or `apply` (write the visible order as one undoable edit). Use `Inspect` or `expect` with `sortColumn` and `sortDirection`. Both are empty without a temporary sort.
- For `fill` and `repeat`, pass the destination cell in `target`. Use `text = 'blanks'` to fill only empty cells within the existing table.
- For `size`, use `target` to choose `row` (minimum height 32–812 px), `column` (width 72–1216 px including padding) or `percent` (table width 20–100%). Put an integer string or `auto` in `text`. Use `fit` with `column` to fill remaining space or `fixed` to retain pixel widths.
- With one cell selected, `cellBlock` with `target = '/h2'` appends a heading. The fixture accepts only local built-ins allowed in a cell. Pickers, extension callbacks and nested tables are excluded.
- Use `web` with `index` and `target = 'card'` or `'inline'`. Pass the HTTP(S) address as `text` and an optional `offset` and `length` for selected text. Omit `text` to convert a complete link. On a card use `title`, `description` or `address` as `target` to edit that field. This action uses neither the network nor the clipboard.
- During a session, `Inspect` reports `fillColumn` (empty when unset), `widthPercent`, `columnPixels` and `rowPixels`. A pixel value of zero means no common size is available.

### Verify Mermaid source and rendering separately

The interaction checks insert `/mermaid`, edit the source, save and reopen it. The result reports `mermaid.source` and `mermaid.rendering` separately. In the default hidden workspace, rendering is `skipped` with reason `hidden`.

Add `-Visible` to allow a nonactivating verification window on the primary display. The script waits for the optional preview to finish loading. If it reports `unavailable` or `installing`, the script verifies that the fallback can still save code and records that reason for skipping rendering. An unexpected error, timeout or renderer loss during the rendering test fails the check. Use `-Visible -RequireMermaid` to require syntax recovery, theme switching, revision tracking and redraw in both editing and reading modes.

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1" -Visible -RequireMermaid
```

Follow the [editor guide](Guide.md) to install and enable the Mermaid extension before requiring rendered output. `Install-Mermaid.bat -Check -NoPause` checks the local runtime. With an active renderer, `theme` and `refresh` work in reading and editing modes. The `code` action requires editing. The verification toolset cannot install software.

[AI skills](Skills.md)
