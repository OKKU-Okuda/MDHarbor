#requires -Version 5.1
<#
 @file Invoke-MDHarborReviewWorkflow.ps1
.SYNOPSIS
    Review a Japanese specification and its test record in a disposable Unreal MCP library.
.DESCRIPTION
    Import both checked-in Markdown files through the normal command-line importer. Verify a
    pending review across a sheet addition, then compare the published text with the hidden
    visual editor. PowerShell 7 also renders the links independently. All edits stay in a hidden session.
.PARAMETER ExpectedProcessId
    Required process ID of the local Unreal Editor serving MCP on 127.0.0.1:18590.
.EXAMPLE
    powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File ./Invoke-MDHarborReviewWorkflow.ps1 -ExpectedProcessId 12345
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [ValidateRange(1, 2147483647)]
    [int] $ExpectedProcessId,
    [Parameter(DontShow)] [hashtable] $SharedClient
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$clock = [Diagnostics.Stopwatch]::StartNew()
# The inbox Windows shell has no Markdown renderer. Keep independent source checks in both hosts.
$hasRenderer = $PSVersionTable.PSEdition -eq 'Core' -and
    [bool](Get-Command -Name ConvertFrom-Markdown -CommandType Cmdlet -ErrorAction SilentlyContinue)
$fixtures = Join-Path $PSScriptRoot '../Fixtures'
$importer = Join-Path $PSScriptRoot '../../../../mdharbor-mcp/scripts/Import-MDHarborMarkdown.ps1'
Import-Module (Join-Path $PSScriptRoot '../../../../mdharbor-mcp/scripts/MDHarbor.Mcp.psm1') -Force:($null -eq $SharedClient) -ErrorAction Stop
$stats = @{ checks = 0; rejected = 0 }

<#
 @brief Report invariant failures without emitting the fixture contents, project name or session token.
#>
function Assert-ReviewResult {
    param([bool] $Condition, [string] $Message)
    if (-not $Condition) { throw $Message }
    $stats.checks++
}

<#
 @brief Bind every request to the token acquired by this run. No project or inline scope is accepted.
#>
function Invoke-ReviewTool {
    param(
        [ValidateSet('Library', 'Structure', 'References', 'Verification')] [string] $Toolset,
        [string] $Name,
        [hashtable] $Data = @{},
        [switch] $ExpectStale
    )
    if ($Toolset -eq 'Structure') {
        $Data.source = @{ session = $token } + $Data.source
    }
    else {
        $Data = @{ session = $token } + $Data
    }
    $reply = Invoke-MDHarborTool -Client $client -Toolset $Toolset -Name $Name -Arguments $Data
    if ($ExpectStale) {
        # A disconnected editor or a generic validation error is not proof of conflict detection.
        Assert-ReviewResult (-not $reply.ok -and $reply.error.StartsWith('Stale revision.', [StringComparison]::Ordinal)) 'A stale approval was not rejected for its revision.'
        $stats.rejected++
    }
    elseif (-not $reply.ok) {
        if ($Name -eq 'Perform' -and $reply.PSObject.Properties['failedAt']) {
            throw "The hidden editor failed at action $($reply.failedAt)."
        }
        throw "$Toolset.$Name failed."
    }
    return $reply
}

<#
 @brief Review the actual file importer plan and pin both the project and destination when applying.
#>
function Import-ReviewFixture {
    param(
        [ValidateSet('受け渡し台', '確認記録')] [string] $Name,
        [string] $AppendTo = ''
    )
    $options = @{
        Path = Join-Path $fixtures "$Name.md"
        Session = $token
        ExpectedProcessId = $client.EditorProcessId
        ExpectedProject = $scope.project
    }
    if ($AppendTo) {
        $options.AppendTo = $AppendTo
        $destination = $AppendTo
        $operation = 'ImportSheet'
    }
    else {
        $options.Folder = 'レビュー'
        $destination = "$($options.Folder)/$Name"
        $operation = 'ImportMarkdown'
    }
    $plan = & $importer @options
    Assert-ReviewResult ($plan.scope -ceq 'verification' -and -not $plan.applied -and -not $plan.opened -and
        $plan.operation -ceq $operation -and $plan.documentId -ceq $destination -and $plan.attachments.Count -eq 0 -and
        $plan.sheetId -and $plan.revision -and (-not $AppendTo -or $plan.sheetId -ceq $Name)) 'Unexpected file import plan.'
    $created = & $importer @options -Plan $plan -ExpectedDocumentId $destination -Apply
    Assert-ReviewResult ($created.applied -and -not $created.opened -and $created.scope -ceq 'verification' -and
        $created.documentId -ceq $destination -and $created.sheetId -ceq $plan.sheetId) 'Import did not match the reviewed plan.'
    return @{ documentId = $destination; sheetId = $created.sheetId }
}

<#
 @brief Read the complete published text and compare ordinal UTF-16 units, including all line endings.
#>
function Read-ReviewedSheet {
    param([hashtable] $Sheet, [string] $Expected)
    $snapshot = Invoke-ReviewTool Library ReadSheet $Sheet
    Assert-ReviewResult ($snapshot.complete -and $snapshot.revision -and -not $snapshot.hasDraft -and
        -not $snapshot.editing -and $snapshot.markdown.Equals($Expected, [StringComparison]::Ordinal)) 'Published source or editor state differs from the reviewed file.'
    return $snapshot
}

# The shared client checks the local listener PID and discovers toolsets before any fixture is created.
$client = & (Join-Path $PSScriptRoot '../../Verification/Connect-MDHarborCheck.ps1') -ExpectedProcessId $ExpectedProcessId -SharedClient $SharedClient
$priorWaits = $client.SlowTaskWaits
$connectMs = $clock.ElapsedMilliseconds
$firstRequest = $client.Id
foreach ($required in 'Verification', 'Library', 'Structure', 'References') {
    if (-not $client.Toolsets.ContainsKey($required)) { throw "Required toolset unavailable: $required." }
}
$workspace = Invoke-MDHarborTool -Client $client -Toolset Verification -Name BeginSession -Arguments @{ fixture = 'blank'; bShowWindow = $false }
if (-not $workspace.ok -or $workspace.session -cnotmatch '\A[0-9a-fA-F]{32}\z') {
    throw 'A new private session could not be acquired. Leave any existing verification session untouched.'
}
$token = $workspace.session
try {
    $scope = Invoke-ReviewTool Library DescribeLibrary
    Assert-ReviewResult (-not $workspace.visible -and $scope.scope -ceq 'verification' -and
        -not [string]::IsNullOrWhiteSpace($scope.project)) 'A hidden verification library is required.'

    # Use the exact file on disk. A Git checkout may use LF or CRLF.
    $sheet = Import-ReviewFixture '受け渡し台'
    $original = [IO.File]::ReadAllText((Join-Path $fixtures '受け渡し台.md'), [Text.UTF8Encoding]::new($false, $true))
    $first = Read-ReviewedSheet $sheet $original
    $document = @{ documentId = $sheet.documentId }
    $headings = Invoke-ReviewTool Structure Outline @{ source = $sheet; filter = 'headings' }
    $source = $sheet + @{ sourceId = $headings.sourceId }
    Assert-ReviewResult ($headings.total -eq 5 -and $headings.items[0].title -ceq '受け渡し台 🌱' -and
        $headings.items[1].title -ceq '検知条件' -and $headings.items[2].title -ceq '受入試験') 'Heading identities changed during import.'
    $section = $headings.items[1]
    $tables = Invoke-ReviewTool Structure Outline @{ source = $source; filter = 'tables' }
    $diagrams = Invoke-ReviewTool Structure Outline @{ source = $source; filter = 'diagrams' }
    Assert-ReviewResult ($tables.total -eq 1 -and $tables.items[0].parentHeading -eq $section.block -and
        $diagrams.total -eq 1 -and $diagrams.items[0].previewAllowed -and
        $diagrams.items[0].parentHeading -eq $headings.items[3].block) 'A table or Mermaid diagram lost its enclosing section.'
    $table = $tables.items[0]
    $references = Invoke-ReviewTool Structure ListSectionReferences @{ source = $source; block = $section.block }
    $event = 'ueasset:/Script/Engine.Actor#property/OnActorBeginOverlap'
    $location = 'ueasset:/Script/Engine.Actor#function/K2_GetActorLocation'
    Assert-ReviewResult ($references.total -eq 2 -and $references.items[0].address -ceq 'B2' -and
        $references.items[0].target -ceq $event -and $references.items[1].address -ceq 'B3' -and
        $references.items[1].target -ceq $location) 'Expected a native event and function in distinct table rows.'

    # Inspect a real native return pin through metadata-only tools. These calls have no session or write arguments.
    $reader = @{ Client = $client; Toolset = 'References' }
    $pinQuery = @{ owner = $location; kind = 'parameter'; query = ''; limit = 10 }
    $pins = Invoke-MDHarborTool @reader -Name ListMembers -Arguments $pinQuery
    $pinTarget = $location + '/parameter/ReturnValue'
    Assert-ReviewResult ($pins.ok -and $pins.total -eq 1 -and $pins.items[0].target -ceq $pinTarget -and
        $pins.items[0].parameter -ceq 'ReturnValue' -and $pins.items[0].direction -ceq 'return' -and
        $pins.items[0].functionTarget -ceq $location) 'The native return pin lost its function identity.'
    $pin = Invoke-MDHarborTool @reader -Name ResolveReference -Arguments @{ target = $pinTarget }
    Assert-ReviewResult ($pin.ok -and $pin.kind -ceq 'parameter' -and
        $pin.markdown -ceq "[Actor.K2_GetActorLocation().ReturnValue]($pinTarget)") 'The return pin link is not portable.'
    $inspected = Invoke-MDHarborTool @reader -Name InspectMarkdown -Arguments @{ markdown = $pin.markdown; bResolve = $true }
    Assert-ReviewResult ($inspected.ok -and $inspected.total -eq 1 -and $inspected.items[0].resolution.ok -and
        $inspected.items[0].resolution.target -ceq $pinTarget -and $inspected.items[0].parameter -ceq 'ReturnValue') 'The pin failed a Markdown round trip.'
    $missing = Invoke-MDHarborTool @reader -Name ResolveReference -Arguments @{ target = $location + '/parameter/Missing_MDHARBOR' }
    Assert-ReviewResult (-not $missing.ok -and $missing.kind -ceq 'parameter') 'A missing pin resolved to its parent function.'
    if ($hasRenderer) {
        $pinHtml = (ConvertFrom-Markdown -InputObject $pin.markdown).Html
        Assert-ReviewResult ($pinHtml.Contains('href="' + $pinTarget + '">Actor.K2_GetActorLocation().ReturnValue</a>')) 'The native pin caption is not portable.'
    }

    # Only the first result and the corresponding task belong to this review.
    $grid = Invoke-ReviewTool Structure ReadTableRange @{ source = $source; block = $table.block; address = 'C2:C3' }
    $tasks = Invoke-ReviewTool Structure ListTasks @{ source = $source; bOpenOnly = $true }
    Assert-ReviewResult ($grid.cells.Count -eq 2 -and $grid.cells[0].text -ceq '未確認' -and $grid.cells[1].text -ceq '未確認' -and
        $tasks.total -eq 2 -and $tasks.items[0].text -ceq '搬入を一度だけ記録する' -and $tasks.items[0].depth -eq 1 -and
        $tasks.items[0].parentHeading -eq $headings.items[2].block) 'The task or the review column is ambiguous.'
    $edits = @(
        @{ offset = $grid.cells[0].start; before = '未確認'; after = '確認済み' }
        @{ offset = $tasks.items[0].checkOffset; before = ' '; after = 'x' }
    )
    $draft = @{ revision = $first.revision; edits = $edits }
    $pending = Invoke-ReviewTool Library PatchRanges ($sheet + @{ patch = $draft })
    Assert-ReviewResult ($pending.changed -and -not $pending.applied -and $pending.previewId -and
        $pending.edits[0].line -eq $grid.cells[0].line -and $pending.edits[1].line -eq $tasks.items[0].line) 'Review locations do not match the source.'

    # Adding a sibling changes the write revision even though the original source offsets still match.
    $record = Import-ReviewFixture '確認記録' -AppendTo $sheet.documentId
    $recordText = [IO.File]::ReadAllText((Join-Path $fixtures '確認記録.md'), [Text.UTF8Encoding]::new($false, $true))
    $null = Read-ReviewedSheet $record $recordText
    $stale = $draft + @{ bApply = $true; previewId = $pending.previewId }
    $null = Invoke-ReviewTool Library PatchRanges ($sheet + @{ patch = $stale }) -ExpectStale
    $current = Read-ReviewedSheet $sheet $original
    $sameSection = Invoke-ReviewTool Structure ReadSection @{ source = $source; block = $section.block }
    Assert-ReviewResult ($current.revision -cne $first.revision -and $sameSection.complete -and
        $sameSection.markdown.Equals($original.Substring($section.start, $section.sectionEnd - $section.start),
            [StringComparison]::Ordinal)) 'The sheet addition changed the original source or failed to invalidate its write permission.'

    # A covered cell in the evidence sheet and the pipe table in the specification point to one event.
    $evidence = Invoke-ReviewTool Structure Outline @{ source = $record; filter = 'tables' }
    Assert-ReviewResult ($evidence.total -eq 1 -and $evidence.items[0].merges -eq 1) 'The evidence table lost its merge.'
    $proof = $record + @{ sourceId = $evidence.sourceId }
    $covered = Invoke-ReviewTool Structure ReadTableRange @{ source = $proof; block = $evidence.items[0].block; address = 'B2' }
    $links = Invoke-ReviewTool Structure ListSectionReferences @{ source = $proof; block = $evidence.items[0].block }
    Assert-ReviewResult ($covered.cells.Count -eq 1 -and $covered.cells[0].range -ceq 'A2:B2' -and $links.total -eq 1 -and
        $links.items[0].address -ceq $covered.cells[0].address -and $links.items[0].target -ceq $event) 'The evidence link lost its merged origin.'
    $hits = Invoke-ReviewTool References FindBacklinks ($document + @{ target = $event })
    Assert-ReviewResult ($hits.total -eq 2 -and $sheet.sheetId -cin $hits.items.sheetId -and $record.sheetId -cin $hits.items.sheetId) 'Expected one backlink per sheet and none in the fenced example.'

    # Review the edit again after observing both sheets. Check the new offsets as well as the plan ID.
    $fresh = @{ revision = $current.revision; edits = $edits }
    $review = Invoke-ReviewTool Library PatchRanges ($sheet + @{ patch = $fresh })
    Assert-ReviewResult ($review.changed -and -not $review.applied -and $review.previewId -cne $pending.previewId -and
        $review.edits.Count -eq 2 -and $review.edits[0].offset -eq $edits[0].offset -and
        $review.edits[1].afterOffset -eq ($edits[1].offset + 1)) 'The renewed review did not account for the longer status text.'
    $apply = $fresh + @{ bApply = $true; previewId = $review.previewId }
    $saved = Invoke-ReviewTool Library PatchRanges ($sheet + @{ patch = $apply })
    Assert-ReviewResult $saved.applied 'The renewed review was not applied.'

    # Compute the expected result independently of the offsets supplied by the server.
    $expected = $original.Replace("[接触イベント]($event) | 未確認 |", "[接触イベント]($event) | 確認済み |")
    $expected = $expected.Replace('    - [ ] 搬入を一度だけ記録する', '    - [x] 搬入を一度だけ記録する')
    $published = Read-ReviewedSheet $sheet $expected
    $null = Read-ReviewedSheet $record $recordText
    $remaining = Invoke-ReviewTool Structure ListTasks @{ source = $sheet; bOpenOnly = $true }
    Assert-ReviewResult ($published.revision -cne $current.revision -and $remaining.sourceId -cne $source.sourceId -and
        $remaining.total -eq 1 -and $remaining.items[0].text -ceq '表示位置がずれない') 'An unrelated task or code sample was changed.'

    # Cross-check the indexed range with the actual visual editor, without a desktop window or clipboard.
    $visual = Invoke-ReviewTool Verification Perform @{ actions = @(
        @{ op = 'preview' }
        @{ op = 'openSheet'; target = $sheet.documentId; text = $sheet.sheetId }
        @{ op = 'expect'; target = 'exact'; text = $expected }
        @{ op = 'edit' }
        @{ op = 'range'; index = $table.block; target = 'C2:C3' }
        @{ op = 'expect'; target = 'selection'; text = "確認済み`r`n未確認" }
        @{ op = 'preview' }
        @{ op = 'openSheet'; target = $record.documentId; text = $record.sheetId }
        @{ op = 'expect'; target = 'exact'; text = $recordText }
    ) }
    Assert-ReviewResult (-not $visual.visible -and -not $visual.editing -and -not $visual.draft -and
        $visual.sheets -eq 2 -and $visual.sheetId -ceq $record.sheetId) 'The hidden review changed the editor state or created a draft.'

    # Export to memory only. A standard Markdown renderer must still expose all three readable captions.
    $issues = Invoke-ReviewTool Library ValidateLinks $document
    $bundle = Invoke-ReviewTool Library ExportMarkdown $document
    $firstAt = $bundle.markdown.IndexOf($expected, [StringComparison]::Ordinal)
    $secondAt = $bundle.markdown.IndexOf($recordText, [StringComparison]::Ordinal)
    Assert-ReviewResult ($issues.total -eq 0 -and $bundle.complete -and $bundle.attachments.Count -eq 0 -and
        $firstAt -ge 0 -and $secondAt -gt $firstAt) 'The portable export changed a sheet, its order or its links.'
    Assert-ReviewResult ($bundle.markdown.Contains("[接触イベント]($event)") -and
        $bundle.markdown.Contains('<a href="' + $event + '">接触イベントの記録</a>') -and
        $bundle.markdown.Contains("[位置を取得]($location)")) 'The Markdown and HTML captions lost their destinations.'
    if ($hasRenderer) {
        $html = (ConvertFrom-Markdown -InputObject $bundle.markdown).Html
        Assert-ReviewResult ($html.Contains('href="' + $event + '">接触イベント</a>') -and
            $html.Contains('href="' + $event + '">接触イベントの記録</a>') -and
            $html.Contains('href="' + $location + '">位置を取得</a>')) 'The exported reference captions are not portable.'
    }
}
finally {
    $closed = Invoke-ReviewTool Verification EndSession
    Assert-ReviewResult $closed.closed 'The temporary library was not released.'
}

[pscustomobject]@{
    passed = $true
    scope = 'verification'
    checks = $stats.checks
    rejected = $stats.rejected
    sheets = $visual.sheets
    reviewedEdits = $review.edits.Count
    openTasks = $remaining.total
    renderer = $hasRenderer
    released = $closed.closed
    requests = $client.Id - $firstRequest
    connectMs = $connectMs
    slowTaskWaits = $client.SlowTaskWaits - $priorWaits
    seconds = [Math]::Round($clock.Elapsed.TotalSeconds, 2)
}
