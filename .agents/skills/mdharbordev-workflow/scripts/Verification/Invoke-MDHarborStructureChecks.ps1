#requires -Version 5.1
<#
 @file Invoke-MDHarborStructureChecks.ps1
.SYNOPSIS
Verify structured Markdown navigation, reviewed batch edits and one-shot interactions.
.DESCRIPTION
Only inline Markdown and an isolated, hidden verification library are used. No project sheet
is selected or changed. The Mermaid preflight checks do not require a browser.
#>
[CmdletBinding()]
param(
    [int] $ExpectedProcessId = 0,
    [Parameter(DontShow)] [hashtable] $SharedClient,
    [Parameter(DontShow)] [hashtable] $CheckPacing
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$clock = [Diagnostics.Stopwatch]::StartNew()
Import-Module (Join-Path $PSScriptRoot '../../../mdharbor-mcp/scripts/MDHarbor.Mcp.psm1') -Force:($null -eq $SharedClient) -ErrorAction Stop
$client = & (Join-Path $PSScriptRoot 'Connect-MDHarborCheck.ps1') -ExpectedProcessId $ExpectedProcessId -SharedClient $SharedClient
$priorWaits = $client.SlowTaskWaits
$connectMs = $clock.ElapsedMilliseconds

$firstRequest = $client.Id
$stats = @{ calls = 0; checks = 0; rejected = 0 }

<#
 @brief Stop at the first incorrect result. All temporary session actions remain inside a finally block.
#>
function Assert-StructureResult {
    param([bool] $Condition, [string] $Message)
    if (-not $Condition) { throw $Message }
    $stats.checks++
}

<#
 @brief Require a structured success or rejection. Transport failures never count as expected rejections.
#>
function Invoke-StructureCheck {
    param([string] $Name, [hashtable] $Arguments, [string] $Toolset = 'Structure', [switch] $Reject)

    # Renew only at a check boundary, including after a slow one-shot scenario.
    if ($CheckPacing) {
        Update-MDHarborCheckPacing -Pacing $CheckPacing
    }

    $result = Invoke-MDHarborTool -Client $client -Toolset $Toolset -Name $Name -Arguments $Arguments
    $stats.calls++
    if ($Reject) {
        if ($result.ok) { throw "$Toolset.$Name unexpectedly succeeded." }
        $stats.rejected++
    }
    elseif (-not $result.ok) { throw "$Toolset.$Name failed. $($result.error)" }
    return $result
}

# A failed assertion must release the private editor as reliably as a successful one-shot run.
$badScenario = @{ fixture = 'paragraph'; actions = @(@{ op = 'expect'; target = 'contains'; text = 'not present' }) }
$failed = Invoke-StructureCheck RunScenario $badScenario Verification -Reject
Assert-StructureResult ($failed.failedAt -eq 0) 'The failed one-shot action index was lost.'
$scenario = @{ fixture = 'blank'; actions = @(
    @{ op = 'type'; index = 0; text = 'シート 🚧' },
    @{ op = 'expect'; target = 'contains'; text = 'シート 🚧' },
    @{ op = 'save' },
    @{ op = 'expect'; target = 'editing'; text = 'false' }
) }
$one = Invoke-StructureCheck RunScenario $scenario Verification
Assert-StructureResult ($one.closed -and -not $one.visible -and -not $one.PSObject.Properties['session'] -and $one.performed -eq 4) 'A one-shot check kept an active token or visible window.'

# Two 4,096-unit cells plus a tab place the last supplementary character across the selection limit.
$padding = 'x' * 4094
$value = $padding + '🚧'
$clip = Invoke-StructureCheck RunScenario @{ fixture = 'table'; actions = @(
    @{ op = 'range'; index = 0; target = 'A2:B2' },
    @{ op = 'value'; text = $value }
) } Verification
Assert-StructureResult ($clip.closed -and $clip.selectionTruncated -and $clip.selection -ceq ($value + [char]9 + $padding)) 'The selection limit split a Unicode character.'

# Exercise published IDs and a single atomic edit in a disposable session. Never address the project library.
$workspace = Invoke-StructureCheck BeginSession @{ fixture = 'paragraph'; bShowWindow = $false } Verification
$token = $workspace.session
try {
    # Run the independent inline reads while the same hidden editor is already servicing the batch.
    # Each source remains explicitly scoped to text. No document or session ID is substituted.
    # Use skipped heading levels, duplicate labels and CRLF so an index from normalized text cannot pass.
    $owner = 'ueasset:/Script/Engine.Actor'
    $property = "$owner#property/OnActorBeginOverlap"
    $function = "$owner#function/K2_GetActorLocation"
    $blueprint = 'ueasset:/Game/Example/BP_Fixture.BP_Fixture#property/Build%20Cost'
    $lines = @(
        '# 仕様 🚧', '',
        '- Routine', '    - [ ] Verify', '    - [X] Review', '    1. Follow up', '',
        '### 駆動', '',
        '| 項目 | 参照 |', '| --- | --- |',
        "| 火\|花 | [実績]($property) [別名]($property) |", "| 位置 | [取得]($function) |", '',
        '~~~md', '# Literal', '- [ ] Fake', "[hidden]($owner)", '~~~', '',
        '~~~mmd:Flow', 'flowchart LR', '  A --> B', '~~~', '',
        '# 次', '', '- [ ] Verify', '', "[費用]($blueprint)", '',
        '~~~mermaid', '%%{init: {}}%%', 'graph TD', 'A --> B', '~~~', ''
    )
    $body = $lines -join "`r`n"
    $inline = @{ session = 'text'; markdown = $body }
    $all = Invoke-StructureCheck Outline @{ source = $inline; filter = 'all' }
    Assert-StructureResult ($all.total -eq $all.blockCount -and $all.sourceLength -eq $body.Length -and $all.nextOffset -eq -1) 'Invalid block index.'
    Assert-StructureResult (-not $all.PSObject.Properties['revision'] -and -not $all.PSObject.Properties['session']) 'An inspection exposed a revision or session.'
    $inline.sourceId = $all.sourceId
    $heads = Invoke-StructureCheck Outline @{ source = $inline; filter = 'headings'; limit = 2 }
    $more = Invoke-StructureCheck Outline @{ source = $inline; filter = 'headings'; offset = $heads.nextOffset }
    Assert-StructureResult ($heads.total -eq 3 -and $heads.nextOffset -eq 2 -and $more.items.Count -eq 1 -and $more.nextOffset -eq -1) 'Bad heading pagination.'
    $first = $heads.items[0]
    $child = $heads.items[1]
    $peer = $more.items[0]
    Assert-StructureResult ($first.block -eq 0 -and $first.parentHeading -eq -1 -and $first.title -ceq '仕様 🚧' -and
        $child.level -eq 3 -and $child.line -eq 8 -and $child.parentHeading -eq $first.block -and $peer.parentHeading -eq -1) 'Wrong heading ancestry.'
    Assert-StructureResult ($first.sectionEnd -eq $peer.start -and $child.sectionEnd -eq $peer.start) 'A sibling was included in the preceding section.'
    $section = Invoke-StructureCheck ReadSection @{ source = $inline; block = $child.block }
    Assert-StructureResult ($section.markdown -ceq $body.Substring($child.start, $peer.start - $child.start) -and $section.complete) 'A nested section lost its original line endings.'
    $emoji = $body.IndexOf('🚧', [StringComparison]::Ordinal)
    $part = Invoke-StructureCheck ReadSection @{ source = $inline; block = 0; bBlockOnly = $true; limit = $emoji + 1 }
    $last = Invoke-StructureCheck ReadSection @{ source = $inline; block = 0; bBlockOnly = $true; offset = $part.nextOffset }
    Assert-StructureResult ($part.nextOffset -eq $emoji -and $part.markdown + $last.markdown -ceq $lines[0]) 'A section split a supplementary character.'
    $null = Invoke-StructureCheck ReadSection @{ source = $inline; block = 0; offset = $emoji + 1 } -Reject
    $empty = Invoke-StructureCheck Outline @{ source = @{ session = 'text'; markdown = " `r`n" }; filter = 'all' }
    Assert-StructureResult ($empty.total -eq 0 -and $empty.items.Count -eq 0) 'A placeholder was exposed as a stored paragraph.'

    # The same parser drives the visual editor, including nested checkboxes and aliases for fenced diagrams.
    $tasks = Invoke-StructureCheck ListTasks @{ source = $inline }
    $open = Invoke-StructureCheck ListTasks @{ source = $inline; bOpenOnly = $true; limit = 1; offset = 1 }
    Assert-StructureResult ($tasks.total -eq 3 -and $tasks.items[0].depth -eq 1 -and $tasks.items[0].item -eq 1 -and
        $tasks.items[1].checked -and $tasks.items[1].checkText -ceq 'X' -and $open.total -eq 2 -and $open.items[0].parentHeading -eq $peer.block) 'Nested task state or pagination was lost.'
    foreach ($task in $tasks.items) {
        Assert-StructureResult ($body.Substring($task.checkOffset - 1, 3) -ceq ('[' + $task.checkText + ']')) 'An anchor is outside its literal checkbox.'
    }
    $diagrams = Invoke-StructureCheck Outline @{ source = $inline; filter = 'diagrams' }
    Assert-StructureResult ($diagrams.total -eq 2 -and $diagrams.items[0].previewAllowed -and -not $diagrams.items[1].previewAllowed -and
        $diagrams.items[1].previewError.Length -gt 0) 'The editor preview policy did not identify a blocked configuration directive.'

    # Select the table with full-width coordinates, and compare original spans against decoded text.
    $tables = Invoke-StructureCheck Outline @{ source = $inline; filter = 'tables' }
    $table = $tables.items[0]
    Assert-StructureResult ($tables.total -eq 1 -and $table.rows -eq 3 -and $table.columns -eq 2 -and $table.parentHeading -eq $child.block) 'Bad table dimensions or ancestry.'
    $grid = Invoke-StructureCheck ReadTableRange @{ source = $inline; block = $table.block; address = 'Ｂ３：Ａ２' }
    $cell = $grid.cells[0]
    Assert-StructureResult ($grid.range -ceq 'A2:B3' -and $grid.cells.Count -eq 4 -and $cell.text -ceq '火|花' -and
        $body.Substring($cell.start, $cell.end - $cell.start) -ceq '火\|花' -and $cell.line -eq 12) 'The escaped pipe cell points to the wrong source.'
    $references = Invoke-StructureCheck ListSectionReferences @{ source = $inline; block = $child.block }
    Assert-StructureResult ($references.total -eq 3 -and $references.items[0].address -ceq 'B2' -and $references.items[1].address -ceq 'B2' -and
        $references.items[2].address -ceq 'B3' -and $references.items[2].kind -ceq 'function') 'Links were deduplicated or lost their cell addresses.'
    foreach ($entry in $references.items) {
        Assert-StructureResult ($entry.block -eq $table.block -and $entry.parentHeading -eq $child.block -and
            $body.Substring($entry.targetStart, $entry.targetEnd - $entry.targetStart) -ceq $entry.target) 'A reflected target lost its source position.'
    }
    $whole = Invoke-StructureCheck ListSectionReferences @{ source = $inline; offset = 3; limit = 1 }
    Assert-StructureResult ($whole.total -eq 4 -and $whole.items[0].member -ceq 'Build Cost' -and $whole.items[0].target -ceq $blueprint) 'The synthetic Blueprint link requires an unnecessary asset load.'
    $htmlLink = '<a href="' + $owner + '">Actor</a>'
    $html = @('<table>', '<tr><th>A</th><th>B</th></tr>', ('<tr><td colspan="2">' + $htmlLink + '</td></tr>'), '</table>') -join "`r`n"
    $merged = @{ session = 'text'; markdown = $html }
    $covered = Invoke-StructureCheck ReadTableRange @{ source = $merged; block = 0; address = 'B2' }
    $origins = Invoke-StructureCheck ReadTableRange @{ source = $merged; block = 0; address = 'A2:B2' }
    $link = Invoke-StructureCheck ListSectionReferences @{ source = $merged; block = 0 }
    Assert-StructureResult ($covered.cells.Count -eq 1 -and $origins.cells.Count -eq 1 -and $covered.cells[0].range -ceq 'A2:B2' -and
        $link.items[0].address -ceq 'A2' -and $html.Substring($covered.cells[0].start, $covered.cells[0].end - $covered.cells[0].start) -ceq $htmlLink) 'The merged origin was duplicated or missing.'

    # Reject invalid pages, malformed scope combinations and oversized bodies before doing project work.
    foreach ($source in @(
        @{ session = 'text'; markdown = 'changed'; sourceId = $inline.sourceId },
        @{ session = 'text'; markdown = $body; documentId = '../outside' },
        @{ session = 'text'; markdown = ('x' * 65537) },
        @{ session = 'text'; markdown = ("`n" * 4096) },
        @{ session = 'text'; markdown = (('|' * 2048) + ("`n|" * 30)) },
        @{ session = 'invalid'; documentId = 'NoDocument'; sheetId = 'NoSheet' }
    )) {
        $null = Invoke-StructureCheck Outline @{ source = $source; filter = 'all' } -Reject
    }
    $null = Invoke-StructureCheck Outline @{ source = $inline; filter = 'unknown' } -Reject
    $null = Invoke-StructureCheck ListTasks @{ source = $inline; limit = 101 } -Reject
    $null = Invoke-StructureCheck ReadTableRange @{ source = $inline; block = 0; address = 'A1' } -Reject
    $null = Invoke-StructureCheck ReadTableRange @{ source = $inline; block = $table.block; address = 'A1:Z2' } -Reject
    $longTable = "| A | B |`n| --- | --- |`n" + ("| 0 | 0 |`n" * 50)
    $null = Invoke-StructureCheck ReadTableRange @{ source = @{ session = 'text'; markdown = $longTable }; block = 0; address = 'A:B' } -Reject

    $null = Invoke-StructureCheck RunScenario $scenario Verification -Reject
    $scope = Invoke-StructureCheck DescribeLibrary @{ session = $token } Library
    Assert-StructureResult ($scope.scope -ceq 'verification') 'An isolated fixture is required.'
    $busy = @{ session = $token; documentId = $workspace.documentId; sheetId = $workspace.sheetId }
    $busyRead = Invoke-StructureCheck ReadSheet $busy Library
    $null = Invoke-StructureCheck PatchRanges ($busy + @{ patch = @{ revision = $busyRead.revision
        edits = @(@{ offset = 0; before = 'Production'; after = 'Never' }) } }) Library -Reject
    $text = @('# Review', '', '- [ ] 同じ 🚧', '- [ ] 同じ 🚧', '', "| Value | Link |", '| --- | --- |',
        "| 同じ | [Actor]($owner) |", '', 'Remove me') -join "`r`n"
    $submission = @{ title = 'Range review'; markdown = $text }
    $request = @{ session = $token; submission = $submission }
    $preview = Invoke-StructureCheck ImportMarkdown $request Library
    $submission.expectedId = $preview.documentId
    $submission.revision = $preview.revision
    $submission.bApply = $true
    $created = Invoke-StructureCheck ImportMarkdown $request Library
    $sheet = @{ session = $token; documentId = $created.documentId; sheetId = $created.sheets[0].sheetId }
    $published = Invoke-StructureCheck ReadSheet $sheet Library
    Assert-StructureResult ($published.complete -and $published.markdown -ceq $text) 'The imported text changed before review.'
    $sheetTasks = Invoke-StructureCheck ListTasks @{ source = $sheet }
    $checkedSource = $sheet + @{ sourceId = $sheetTasks.sourceId }
    $sheetTables = Invoke-StructureCheck Outline @{ source = $checkedSource; filter = 'tables' }
    $sheetGrid = Invoke-StructureCheck ReadTableRange @{ source = $checkedSource; block = $sheetTables.items[0].block; address = 'A2' }
    $sheetRef = Invoke-StructureCheck ListSectionReferences @{ source = $checkedSource; block = 0 }
    Assert-StructureResult ($sheetRef.total -eq 1 -and $sheetRef.items[0].address -ceq 'B2') 'The published reference cannot be located by heading.'
    $change = @(
        @{ offset = $sheetTasks.items[1].checkOffset; before = ' '; after = 'x' },
        @{ offset = $sheetGrid.cells[0].start; before = '同じ'; after = '更新しました' },
        @{ offset = $sheetRef.items[0].labelStart; before = 'Actor'; after = '所有者' },
        @{ offset = $text.IndexOf('Remove me', [StringComparison]::Ordinal); before = 'Remove me'; bDelete = $true }
    )
    $patch = @{ revision = $published.revision; edits = $change }
    $plan = Invoke-StructureCheck PatchRanges ($sheet + @{ patch = $patch }) Library
    Assert-StructureResult ($plan.changed -and -not $plan.applied -and $plan.edits.Count -eq 4 -and $plan.edits[0].line -eq 4 -and
        $plan.edits[1].line -eq 8 -and $plan.edits[2].afterOffset -gt $plan.edits[2].offset) 'The preview lost a range, line or cumulative offset.'
    foreach ($invalid in @(
        @{ edits = @($change[1], $change[0]) },
        @{ edits = @($change[0], $change[0]) },
        @{ edits = @($change[0], @{ offset = $change[1].offset; before = '違う'; after = 'Error' }) },
        @{ edits = @(@{ offset = 0; before = '# Review' }) },
        @{ edits = @(@{ offset = 0; before = '#'; after = 'x'; bDelete = $true }) },
        @{ edits = @(@{ offset = $text.IndexOf("`r", [StringComparison]::Ordinal); before = "`r"; after = 'x' }) },
        @{ edits = @(@{ offset = [int]::MaxValue; before = 'x'; after = 'y' }) },
        @{ edits = @(@{ offset = 0; before = '#'; after = '[escape](../../outside.md)' }) },
        @{ edits = @(@{ offset = 0; before = '#'; after = '[bad](ueasset:/Script/Engine.Actor#property/MissingField)' }) },
        @{ edits = @($change[0]) * 33 },
        @{ edits = $change; bApply = $true },
        @{ edits = @($change[0]); bApply = $true; previewId = $plan.previewId }
    )) {
        $invalid.revision = $published.revision
        $null = Invoke-StructureCheck PatchRanges ($sheet + @{ patch = $invalid }) Library -Reject
    }
    $null = Invoke-StructureCheck Outline @{ source = ($sheet + @{ markdown = 'mixed' }); filter = 'all' } -Reject
    $null = Invoke-StructureCheck Outline @{ source = @{ session = $token; documentId = '../outside'; sheetId = 'sheet' }; filter = 'all' } -Reject
    $before = Invoke-StructureCheck ReadSheet $sheet Library
    Assert-StructureResult ($before.revision -ceq $published.revision -and $before.markdown -ceq $text) 'A preview or rejected proposal changed the sheet.'
    $patch.bApply = $true
    $patch.previewId = $plan.previewId
    $applied = Invoke-StructureCheck PatchRanges ($sheet + @{ patch = $patch }) Library
    $null = Invoke-StructureCheck PatchRanges ($sheet + @{ patch = $patch }) Library -Reject
    $null = Invoke-StructureCheck ReadSection @{ source = $checkedSource; block = 0 } -Reject
    $after = Invoke-StructureCheck ReadSheet $sheet Library
    $expected = $text.Remove($change[3].offset).Replace('[Actor]', '[所有者]').Replace('| 同じ |', '| 更新しました |')
    $expected = $expected.Remove($change[0].offset, 1).Insert($change[0].offset, 'x')
    Assert-StructureResult ($applied.applied -and $after.revision -cne $published.revision -and $after.markdown -ceq $expected) 'Unrelated text changed or a partial edit escaped.'
    $remaining = Invoke-StructureCheck ListTasks @{ source = $sheet; bOpenOnly = $true }
    Assert-StructureResult ($remaining.total -eq 1 -and $remaining.items[0].line -eq 3) 'The wrong repeated task changed.'
}
finally {
    $null = Invoke-StructureCheck EndSession @{ session = $token } Verification
}
$null = Invoke-StructureCheck Outline @{ source = $sheet; filter = 'all' } -Reject
[pscustomobject]@{
    passed = $true; calls = $stats.calls; checks = $stats.checks; rejected = $stats.rejected; released = $true
    requests = $client.Id - $firstRequest - $(if ($CheckPacing) { $CheckPacing.Requests } else { 0 })
    connectMs = $connectMs; slowTaskWaits = $client.SlowTaskWaits - $priorWaits; seconds = [Math]::Round($clock.Elapsed.TotalSeconds, 2)
}
