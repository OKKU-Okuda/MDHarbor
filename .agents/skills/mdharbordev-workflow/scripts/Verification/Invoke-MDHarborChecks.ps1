#requires -Version 5.1
<#
 @file Invoke-MDHarborChecks.ps1
.SYNOPSIS
    Exercise MDHarbor in temporary editor workspaces through Unreal MCP.
.DESCRIPTION
    Uses only the plugin's loopback client. No operating-system input, clipboard, external
    application or existing document is required. All sessions are released in finally blocks.
    Assertions inspect stable fields and document text and work in English and Japanese editors.
.PARAMETER ExpectedProcessId
    If positive, require this editor process to own the local MCP listener.
.PARAMETER Language
    Choose English or Japanese fixture labels. Both runs include a Japanese IME conversion.
    The script leaves the editor's language unchanged.
.PARAMETER Suite
    Full preserves all checks. Quick covers publication, IME, tables, rejected edits and diagram source.
    Editing, Tables and Mermaid isolate the corresponding fixtures.
.PARAMETER Visible
    Also open a nonactivating verification host on the primary display for asynchronous Mermaid checks.
    Unavailable renderers skip only the drawing checks. The source tests always run in a hidden fixture.
.PARAMETER RequireMermaid
    With Visible, fail if the optional Mermaid renderer is unavailable or installation is in progress.
    The verification driver never starts installation.
.PARAMETER TimeoutSeconds
    Maximum polling time per Mermaid transition.
.PARAMETER SlowTaskTimeoutSeconds
    Set the slow-task retry budget per request, including discovery and project verification.
    Zero disables this wait. Ambiguous failures and transport timeouts are never retried.
.EXAMPLE
    powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File ./Invoke-MDHarborChecks.ps1 -ExpectedProcessId 12345 -Language ja
.EXAMPLE
    powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File ./Invoke-MDHarborChecks.ps1 -Language en -Visible
#>
[CmdletBinding()]
param(
    [ValidateRange(0, 2147483647)] [int] $ExpectedProcessId = 0,
    [ValidateSet('en', 'ja')] [string] $Language = 'en',
    [switch] $Visible,
    [switch] $RequireMermaid,
    [ValidateRange(5, 180)] [int] $TimeoutSeconds = 45,
    [ValidateRange(0, 180)] [int] $SlowTaskTimeoutSeconds = 45,
    [ValidateSet('Full','Quick','Editing','Tables','Mermaid')] [string] $Suite = 'Full',
    [Parameter(DontShow)] [hashtable] $SharedClient,
    [Parameter(DontShow)] [hashtable] $CheckPacing
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ($RequireMermaid -and -not $Visible) { throw 'Use -Visible -RequireMermaid to require a rendered diagram.' }
if ($RequireMermaid -and $Suite -notin 'Full','Mermaid') { throw 'Rendered diagram checks require the Full or Mermaid suite.' }
Import-Module (Join-Path $PSScriptRoot '../../../mdharbor-mcp/scripts/MDHarbor.Mcp.psm1') -Force:($null -eq $SharedClient)
$checks = [System.Collections.Generic.List[string]]::new()
$statistics = @{ assertions = 0; rejectedBatches = 0; actions = 0; performMs = 0.0; inspectMs = 0.0; peakMs = 0.0; peakOp = ''; diagramWaitMs = 0L }
$clock = [System.Diagnostics.Stopwatch]::StartNew()
$timings = [Collections.Generic.List[object]]::new()
$quickChecks = @('Heading, search and publication','IME conversion and cancellation','Table ranges, merge and TSV',
    'Rejected commands and batch isolation','Mermaid slash insertion, source editing and save')
$heading = if ($Language -eq 'ja') { '組立手順' } else { 'Assembly instructions' }
$sheetTitle = if ($Language -eq 'ja') { '加工工程' } else { 'Machining' }
$renamedTitle = if ($Language -eq 'ja') { '最終検査' } else { 'Inspection' }
$mermaid = @{ source = 'pending'; rendering = 'skipped'; reason = 'hidden' }
if ($Suite -in 'Tables','Editing') { $mermaid.source = 'skipped'; $mermaid.reason = 'selection' }

$client = & (Join-Path $PSScriptRoot 'Connect-MDHarborCheck.ps1') -ExpectedProcessId $ExpectedProcessId -SharedClient $SharedClient -SlowTaskTimeoutSeconds $SlowTaskTimeoutSeconds
$priorWaits = $client.SlowTaskWaits
$connectMs = $clock.ElapsedMilliseconds
$firstRequest = $client.Id

<#
 @brief Fail immediately with a bounded diagnostic and no fixture paths or session tokens.
#>
function Assert-HubCondition {
    param([bool] $Condition, [string] $Message)
    $statistics.assertions++
    if (-not $Condition) { throw $Message }
}

<#
 @brief Read the current editor state and verify that the session still owns it.
#>
function Get-HubFixtureState {
    param([Parameter(Mandatory)] [string] $Session)
    $state = Invoke-MDHarborTool -Client $client -Name 'Inspect' -Arguments @{ session = $Session }
    if (-not $state.ok) { throw "Inspect failed. $($state.error)" }
    Assert-HubCondition ($state.session -ceq $Session -and -not $state.truncated) 'Unexpected or truncated fixture state.'
    return $state
}

<#
 @brief Run a batch once. Expected failures must stop at the precise failing operation.
 @param FailureAt Zero-based rejected action index, or minus one for a successful batch.
#>
function Invoke-HubFixtureActions {
    param(
        [Parameter(Mandatory)] [string] $Session,
        [Parameter(Mandatory)] [hashtable[]] $Actions,
        [int] $FailureAt = -1
    )
    $arguments = @{ session = $Session; actions = $Actions }
    $state = Invoke-MDHarborTool -Client $client -Name 'Perform' -Arguments $arguments
    if ($FailureAt -ge 0) {
        Assert-HubCondition (-not $state.ok) "Action $FailureAt should have been rejected."
        Assert-HubCondition ($state.failedAt -eq $FailureAt -and $state.error.Length -gt 0) 'Incorrect failure index or missing diagnostic.'
        $statistics.rejectedBatches++
        $statistics.actions += $FailureAt
        return Get-HubFixtureState $Session
    }
    if (-not $state.ok) {
        if ($state.PSObject.Properties['failedAt']) {
            $op = $Actions[[int]$state.failedAt].op
            throw "Perform failed at $($state.failedAt) ($op). $($state.error)"
        }
        throw "Perform failed. $($state.error)"
    }
    Assert-HubCondition ($state.performed -eq $Actions.Count -and $state.session -ceq $Session) 'Incomplete action batch.'
    Assert-HubCondition (-not $state.truncated) 'The fixture exceeded the inspection limit.'
    # These are game-thread timings, excluding dispatch and asynchronous work. Report them without machine-specific thresholds.
    Assert-HubCondition ($state.peakIndex -ge 0 -and $state.peakIndex -lt $Actions.Count -and $state.peakMs -le $state.actionsMs) 'Invalid editor timing sample.'
    $statistics.performMs += $state.actionsMs
    $statistics.inspectMs += $state.inspectMs
    if ($state.peakMs -gt $statistics.peakMs) {
        $statistics.peakMs = $state.peakMs
        $statistics.peakOp = $Actions[$state.peakIndex].op
    }
    $statistics.actions += $state.performed
    return $state
}

<#
 @brief Own and release one workspace, even when its test body or an assertion fails.
#>
function Invoke-HubFixture {
    param([string] $Name, [string] $Fixture, [scriptblock] $Run, [switch] $Show)
    $diagram = $Name.StartsWith('Mermaid ', [StringComparison]::Ordinal)
    if (($Suite -eq 'Quick' -and $Name -cnotin $quickChecks) -or
        ($Suite -eq 'Tables' -and $Fixture -ne 'table') -or
        ($Suite -eq 'Editing' -and ($Fixture -eq 'table' -or $diagram)) -or
        ($Suite -eq 'Mermaid' -and !$diagram)) { return }

    if ($CheckPacing) {
        Update-MDHarborCheckPacing -Pacing $CheckPacing
    }
    $started = $clock.Elapsed.TotalMilliseconds
    $beforeRequest = $client.Id
    Write-Verbose "Checking $Name"
    $initial = Invoke-MDHarborTool -Client $client -Name 'BeginSession' -Arguments @{
        fixture = $Fixture
        bShowWindow = [bool]$Show
    }
    if (-not $initial.ok) { throw "Could not begin $Name. $($initial.error)" }
    $session = [string]$initial.session
    if ([string]::IsNullOrEmpty($session)) { throw "The $Name fixture did not return a session." }
    try {
        Assert-HubCondition ($initial.visible -eq [bool]$Show -and $initial.editing) 'Unexpected fixture visibility or editing mode.'
        # BeginSession already returns the full Inspect snapshot. Preserve the checks on that first state.
        Assert-HubCondition ($initial.session -cmatch '\A[0-9a-fA-F]{32}\z' -and -not $initial.truncated) 'Unexpected or truncated fixture state.'
        Assert-HubCondition ($initial.actions -eq 0 -and $initial.sheets -eq 1) 'The initial fixture was not isolated.'
        & $Run $session $initial
    }
    catch {
        throw "Fixture '$Name' failed. $($_.Exception.Message)"
    }
    finally {
        $end = Invoke-MDHarborTool -Client $client -Name 'EndSession' -Arguments @{ session = $session }
        if (-not $end.ok) { throw "Could not release $Name. $($end.error)" }
        Assert-HubCondition $end.closed 'EndSession did not acknowledge cleanup.'
    }
    $stale = Invoke-MDHarborTool -Client $client -Name 'Inspect' -Arguments @{ session = $session }
    Assert-HubCondition (-not $stale.ok) 'The released session still accepts requests.'
    $checks.Add($Name)
    $timings.Add([pscustomobject]@{
        name = $Name; requests = $client.Id - $beforeRequest
        ms = [Math]::Round($clock.Elapsed.TotalMilliseconds - $started, 2)
    })
}

<#
 @brief Poll Inspect without resending any edit. Ignore callbacks from an earlier revision.
#>
function Wait-HubDiagram {
    param([string] $Session, [ValidateSet('ready', 'error')] [string] $Status, [int] $After = 0, [switch] $Probe)
    $timer = [System.Diagnostics.Stopwatch]::StartNew()
    $delay = 25
    do {
        $snapshot = Get-HubFixtureState $Session
        Assert-HubCondition ($snapshot.visible -and @($snapshot.diagrams).Count -eq 1) 'Expected one visible Mermaid diagram.'
        $diagram = $snapshot.diagrams[0]
        # An optional extension may have no rendering revision while the user has not installed it.
        if ($diagram.status -cin @('unavailable', 'installing')) {
            if ($Probe) { return $diagram }
            throw "The Mermaid renderer became $($diagram.status) during an active rendering test."
        }
        if ($diagram.requested -gt $After) {
            if ($diagram.status -ceq $Status) {
                if ($Status -eq 'ready') {
                    Assert-HubCondition ($diagram.rendered -eq $diagram.requested) 'Ready state belongs to an old diagram.'
                }
                return $diagram
            }
            if ($diagram.status -ceq 'error') { throw "Mermaid rendering failed. $($diagram.message)" }
        }
        $remaining = $TimeoutSeconds * 1000 - $timer.ElapsedMilliseconds
        if ($remaining -le 0) { break }
        $pause = [Math]::Min([long]$delay, $remaining)
        Start-Sleep -Milliseconds $pause
        $statistics.diagramWaitMs += $pause
        $delay = [Math]::Min(250, 2 * $delay)
    } while ($timer.Elapsed.TotalSeconds -lt $TimeoutSeconds)
    throw "Mermaid did not reach $Status. Last result $($diagram.status), revision $($diagram.requested), rendered $($diagram.rendered)."
}

<#
 @brief Compare two hidden fixtures of the same text immediately after a view change.
#>
function Assert-HubTextLayout {
    param($Expected, $Actual, [string] $Stage)
    Assert-HubCondition ($Expected.markdown -ceq $Actual.markdown -and $Expected.zoomPercent -eq $Actual.zoomPercent) "$Stage changed the text or zoom."
    Assert-HubCondition (@($Expected.prose).Count -eq 2 -and @($Actual.prose).Count -eq 2) "$Stage did not expose both text fields."
    foreach ($index in 0, 1) {
        $before = $Expected.prose[$index]
        $after = $Actual.prose[$index]
        Assert-HubCondition ($after.block -eq $index -and $after.characters -eq $before.characters) "$Stage changed the visible text length in block $index."
        Assert-HubCondition ($after.initialFontSize -eq $after.fontSize -and $before.fontSize -eq $after.fontSize -and $after.fontSize -gt 0) "$Stage changed the font in block $index from $($before.fontSize) to $($after.initialFontSize) then $($after.fontSize)."
        Assert-HubCondition ($before.lineHeight -eq $after.lineHeight -and $after.firstLineHeight -gt 0 -and [Math]::Abs($after.firstLineHeight - $before.firstLineHeight) -lt 0.01) "$Stage changed the line height in block $index from $($before.firstLineHeight) to $($after.firstLineHeight)."
    }
}

# Connect-MDHarbor has already discovered the plugin via Unreal MCP's list_toolsets.
if ($CheckPacing) {
    Update-MDHarborCheckPacing -Pacing $CheckPacing
}
$description = Invoke-MDHarborTool -Client $client -Name 'Describe'
foreach ($name in @('imeStart', 'dropImage', 'slash', 'range', 'cellMode', 'sortColumn', 'sortDirection', 'fill/repeat', 'moveSheet', 'Inspect.prose', 'EndSession')) {
    Assert-HubCondition ($description -is [string] -and $description.Contains($name)) "Required verification capability missing: $name"
}

Invoke-HubFixture 'Heading, search and publication' 'blank' {
    param($Session, $Before)
    $query = Invoke-HubFixtureActions $Session @(@{ op = 'type'; text = '/h2' })
    Assert-HubCondition ($query.slashOpen -and $query.slashCommand -ceq '/h2') 'Heading command was not selected.'
    Assert-HubCondition ($query.markdown -ceq $Before.markdown) 'Transient query changed the draft.'
    $edited = Invoke-HubFixtureActions $Session @(
        @{ op = 'key'; target = 'Enter' }
        @{ op = 'type'; text = $heading }
        @{ op = 'expect'; target = 'contains'; text = "## $heading" }
        @{ op = 'find'; text = $heading }
    )
    Assert-HubCondition ($edited.matches -eq 1 -and $edited.dirty) 'Heading search or change tracking failed.'
    $saved = Invoke-HubFixtureActions $Session @(
        @{ op = 'closeFind' }
        @{ op = 'draft' }
        @{ op = 'expect'; target = 'draft'; text = 'true' }
        @{ op = 'save' }
    )
    Assert-HubCondition (-not $saved.editing -and -not $saved.draft -and -not $saved.dirty) 'Publication left a draft or active editor.'
    $reopened = Invoke-HubFixtureActions $Session @(@{ op = 'edit' })
    Assert-HubCondition ($reopened.editing -and $reopened.markdown -ceq $saved.markdown) 'Saved heading did not reopen unchanged.'
}

Invoke-HubFixture 'Web card and inline link round trip' 'blank' {
    param($Session, $Before)
    $url = 'https://example.invalid/Design_(A)?rev=2'
    $link = '[Review](<' + $url + '> "Draft")'
    $created = Invoke-HubFixtureActions $Session @(
        @{ op = 'web'; target = 'card'; text = $url }
        @{ op = 'web'; target = 'title'; text = 'Review' }
        @{ op = 'web'; target = 'description'; text = 'Draft' }
        @{ op = 'expect'; target = 'contains'; text = ($link + ' <!-- mdharbor:card -->') }
    )
    Assert-HubCondition ($created.dirty -and $created.canUndo) 'Card editing did not participate in history.'
    $converted = Invoke-HubFixtureActions $Session @(
        @{ op = 'web'; target = 'inline' }
        @{ op = 'expect'; target = 'contains'; text = $link }
        @{ op = 'expect'; target = 'excludes'; text = '<!-- mdharbor:card -->' }
        @{ op = 'web'; target = 'card'; offset = 1 }
        @{ op = 'save' }
    )
    Assert-HubCondition (-not $converted.editing -and $converted.markdown -ceq $created.markdown) 'Card conversion changed the named link.'
}

Invoke-HubFixture 'Typed slash queries and literal slashes' 'blank' {
    param($Session, $Before)
    $query = Invoke-HubFixtureActions $Session @(
        @{ op = 'type'; text = '/' }
        @{ op = 'type'; text = 'h' }
        @{ op = 'type'; text = '2' }
    )
    Assert-HubCondition ($query.slashOpen -and $query.slashCommand -ceq '/h2' -and $query.prose[0].characters -eq 3) 'Incremental typing failed to select the exact heading command.'
    Assert-HubCondition ($query.markdown -ceq $Before.markdown -and -not $query.dirty -and -not $query.canUndo) 'The query leaked into the document or its history.'
    $shorter = Invoke-HubFixtureActions $Session @(@{ op = 'key'; target = 'BackSpace' })
    Assert-HubCondition ($shorter.slashOpen -and $shorter.prose[0].characters -eq 2 -and -not $shorter.dirty) 'Backspace should edit only the search query.'
    $cleared = Invoke-HubFixtureActions $Session @(
        @{ op = 'key'; target = 'BackSpace' }
        @{ op = 'key'; target = 'BackSpace' }
    )
    Assert-HubCondition (-not $cleared.slashOpen -and $cleared.prose[0].characters -eq 0 -and -not $cleared.canUndo) 'Deleting the last slash left input or history behind.'
    $literal = Invoke-HubFixtureActions $Session @(
        @{ op = 'type'; text = 'h2' }
        @{ op = 'type'; offset = 0; text = '/' }
    )
    Assert-HubCondition (-not $literal.slashOpen -and $literal.markdown -ceq '/h2') 'Prefixing existing text unexpectedly started a command.'
    $path = Invoke-HubFixtureActions $Session @(@{ op = 'type'; text = '/part' })
    Assert-HubCondition (-not $path.slashOpen -and $path.markdown -ceq '/h2/part') 'Literal slash-separated text was swallowed.'
}

Invoke-HubFixture 'Reading and editing text at a stable size' 'paragraph' {
    param($Session, $Before)
    $reading = Invoke-HubFixtureActions $Session @(@{ op = 'preview' })
    Assert-HubCondition (-not $reading.editing -and -not $reading.draft) 'Opening the unchanged preview created a draft.'
    Assert-HubTextLayout $Before $reading 'Reading'
    $editing = Invoke-HubFixtureActions $Session @(@{ op = 'edit' })
    Assert-HubTextLayout $reading $editing 'Entering edit mode'
    $middle = Invoke-HubFixtureActions $Session @(
        @{ op = 'select'; index = 0 }
        @{ op = 'key'; target = 'Enter' }
        @{ op = 'type'; index = 1; text = '/h2' }
    )
    Assert-HubCondition ($middle.slashOpen -and $middle.slashCommand -ceq '/h2' -and -not $middle.markdown.Contains('/h2')) 'Search appeared in the document between two paragraphs.'
    $empty = Invoke-HubFixtureActions $Session @(@{ op = 'key'; target = 'Tab' })
    Assert-HubCondition (-not $empty.slashOpen -and $empty.prose[1].characters -eq 0) 'Accepting with Tab left the query in the heading.'
    $titled = Invoke-HubFixtureActions $Session @(@{ op = 'type'; index = 1; text = $heading })
    $pattern = '^Production notes\s+## ' + [regex]::Escape($heading) + '\s+Deliver a crate\.\s*$'
    Assert-HubCondition ($titled.markdown -cmatch $pattern) 'Creating the heading rewrote an adjacent paragraph.'
    Assert-HubCondition ($titled.prose[0].fontSize -eq $Before.prose[0].fontSize -and $titled.prose[1].fontSize -gt $titled.prose[0].fontSize) 'The heading size affected the body text.'
    $published = Invoke-HubFixtureActions $Session @(@{ op = 'save' })
    Assert-HubTextLayout $titled $published 'Publishing a heading'
    $reopened = Invoke-HubFixtureActions $Session @(@{ op = 'edit' })
    Assert-HubTextLayout $published $reopened 'Editing a saved heading'
}

Invoke-HubFixture 'Empty details and slash navigation' 'blank' {
    param($Session, $Before)
    $all = Invoke-HubFixtureActions $Session @(@{ op = 'type'; text = '/' })
    Assert-HubCondition ($all.slashOpen -and $all.slashOptions -gt 1) 'Slash menu did not offer multiple options.'
    $cycled = Invoke-HubFixtureActions $Session @(
        @{ op = 'key'; target = 'Down' }
        @{ op = 'key'; target = 'Up' }
    )
    Assert-HubCondition ($cycled.slashCommand -ceq $all.slashCommand) 'Command selection did not return to its initial position.'
    $cancelled = Invoke-HubFixtureActions $Session @(@{ op = 'key'; target = 'Escape' })
    Assert-HubCondition (-not $cancelled.slashOpen -and $cancelled.prose[0].characters -eq 0 -and $cancelled.markdown -ceq $Before.markdown) 'Dismissed command modified the paragraph.'
    $details = Invoke-HubFixtureActions $Session @(@{ op = 'slash'; target = '/details' })
    Assert-HubCondition ($details.markdown -cmatch '^<details>\s*<summary></summary>\s*</details>\s*$') 'Details should have an empty title and body.'
    $body = Invoke-HubFixtureActions $Session @(@{ op = 'type'; text = $heading })
    $pattern = '^<details>\s*<summary></summary>\s*' + [regex]::Escape($heading) + '\s*</details>\s*$'
    Assert-HubCondition ($body.markdown -cmatch $pattern) 'The details body retained a placeholder or changed the title.'
    $saved = Invoke-HubFixtureActions $Session @(@{ op = 'save' })
    Assert-HubCondition (-not $saved.editing -and $saved.markdown -ceq $body.markdown) 'Saving a collapsed section lost its body.'
    $reopened = Invoke-HubFixtureActions $Session @(@{ op = 'edit' })
    Assert-HubCondition ($reopened.prose[0].characters -eq $heading.Length -and $reopened.markdown -ceq $body.markdown) 'Reopening added or lost body text.'
    $extended = Invoke-HubFixtureActions $Session @(@{ op = 'type'; text = '!' })
    Assert-HubCondition ($extended.markdown -ceq $body.markdown.Replace($heading, "$heading!")) 'The body could not be extended after reopening.'
}

Invoke-HubFixture 'IME conversion and cancellation' 'paragraph' {
    param($Session, $Before)
    $pending = Invoke-HubFixtureActions $Session @(
        @{ op = 'imeStart'; offset = 0; length = 10; text = 'せい' }
        @{ op = 'imeUpdate'; text = 'せいぞう' }
    )
    Assert-HubCondition ($pending.imeActive -and $pending.imeCandidate -ceq 'せいぞう' -and $pending.imeIsolated) 'Candidate changed the document prematurely.'
    Assert-HubCondition ($pending.markdown -ceq $Before.markdown -and $pending.canUndo -eq $Before.canUndo) 'Preedit leaked into history.'
    $blocked = Invoke-HubFixtureActions $Session @(@{ op = 'key'; target = 'Enter' }) -FailureAt 0
    Assert-HubCondition $blocked.imeActive 'An editor key interrupted the candidate.'
    $cancelled = Invoke-HubFixtureActions $Session @(@{ op = 'imeCancel' })
    Assert-HubCondition (-not $cancelled.imeActive -and $cancelled.markdown -ceq $Before.markdown -and -not $cancelled.dirty) 'Cancellation lost the selected text.'
    $committed = Invoke-HubFixtureActions $Session @(
        @{ op = 'imeStart'; offset = 0; length = 10; text = 'せいぞう' }
        @{ op = 'imeCommit'; text = '製造' }
    )
    Assert-HubCondition (-not $committed.imeActive -and $committed.markdown.Contains('製造 notes') -and $committed.canUndo) 'IME commit failed.'
    $undo = Invoke-HubFixtureActions $Session @(@{ op = 'undo' })
    Assert-HubCondition ($undo.markdown -ceq $Before.markdown -and $undo.canRedo) 'Undo did not restore the pre-composition text.'
    $redo = Invoke-HubFixtureActions $Session @(@{ op = 'redo' })
    Assert-HubCondition ($redo.markdown -ceq $committed.markdown) 'Redo did not restore the converted text.'
}

Invoke-HubFixture 'Numbered item nesting' 'numbered' {
    param($Session, $Before)
    $nested = Invoke-HubFixtureActions $Session @(
        @{ op = 'select'; index = 0; item = 1 }
        @{ op = 'key'; target = 'Tab' }
    )
    Assert-HubCondition ($nested.markdown -cmatch '(?m)^[ \t]+\d+\.\s+Build') 'Tab did not indent the second list item.'
    $restored = Invoke-HubFixtureActions $Session @(@{ op = 'key'; target = 'Shift+Tab' })
    Assert-HubCondition ($restored.markdown -ceq $Before.markdown) 'Shift+Tab did not restore the numbered list.'
    $added = Invoke-HubFixtureActions $Session @(
        @{ op = 'select'; index = 0; item = 1 }
        @{ op = 'key'; target = 'Enter' }
        @{ op = 'compose'; index = 0; item = 2; target = 'てんけん'; text = '点検' }
    )
    Assert-HubCondition ($added.markdown -cmatch '(?m)^3\.\s+点検' -and $added.markdown -cmatch '(?m)^4\.\s+Deliver') 'Enter or IME did not preserve numbering.'
    $saved = Invoke-HubFixtureActions $Session @(@{ op = 'save' })
    Assert-HubCondition (-not $saved.editing -and $saved.markdown.Contains('点検')) 'Published list lost its new item.'
}

Invoke-HubFixture 'Nested list draft and publication' 'numbered' {
    param($Session, $Before)
    $nested = Invoke-HubFixtureActions $Session @(
        @{ op = 'select'; index = 0; item = 1 }
        @{ op = 'key'; target = 'Tab' }
        @{ op = 'draft' }
    )
    Assert-HubCondition ($nested.draft -and $nested.markdown -cmatch '(?m)^[ \t]+\d+\.\s+Build') 'The nested list did not reach the draft.'
    $published = Invoke-HubFixtureActions $Session @(@{ op = 'preview' })
    Assert-HubCondition ($published.draft -and $published.markdown -ceq $Before.markdown) 'Saving a draft changed the published list.'
    $resumed = Invoke-HubFixtureActions $Session @(@{ op = 'edit' })
    Assert-HubCondition ($resumed.markdown -ceq $nested.markdown) 'Reopening the draft lost the indentation.'
    $saved = Invoke-HubFixtureActions $Session @(@{ op = 'save' })
    Assert-HubCondition (-not $saved.editing -and -not $saved.draft -and $saved.markdown -ceq $nested.markdown) 'Publishing lost the nested item.'
    $reopened = Invoke-HubFixtureActions $Session @(@{ op = 'edit' })
    Assert-HubCondition ($reopened.markdown -ceq $nested.markdown) 'Reopening the published list lost the indentation.'
    $restored = Invoke-HubFixtureActions $Session @(
        @{ op = 'select'; index = 0; item = 1 }
        @{ op = 'key'; target = 'Shift+Tab' }
    )
    Assert-HubCondition ($restored.markdown -ceq $Before.markdown) 'The reloaded item no longer responds to Shift+Tab.'
}

Invoke-HubFixture 'Sheet name, order and drafts' 'paragraph' {
    param($Session, $Before)
    $created = Invoke-HubFixtureActions $Session @(
        @{ op = 'addSheet'; text = $sheetTitle }
        @{ op = 'expect'; target = 'sheet'; text = $sheetTitle }
        @{ op = 'rename'; text = $renamedTitle }
    )
    Assert-HubCondition ($created.sheets -eq 2 -and $created.sheet -ceq $renamedTitle -and $created.sheetIndex -eq 1) 'Sheet creation or rename failed.'
    $draft = Invoke-HubFixtureActions $Session @(
        @{ op = 'type'; text = $heading }
        @{ op = 'draft' }
        @{ op = 'preview' }
    )
    Assert-HubCondition (-not $draft.editing -and $draft.draft) 'Leaving editing should retain a draft.'
    $first = Invoke-HubFixtureActions $Session @(
        @{ op = 'edit' }
        @{ op = 'sheet'; index = 0 }
    )
    Assert-HubCondition ($first.sheet -ceq $Before.sheet -and $first.markdown -ceq $Before.markdown) 'Another sheet inherited the test draft.'
    $second = Invoke-HubFixtureActions $Session @(
        @{ op = 'sheet'; index = 1 }
        @{ op = 'expect'; target = 'contains'; text = $heading }
        @{ op = 'moveSheet'; target = 'left' }
    )
    Assert-HubCondition ($second.sheetIndex -eq 0 -and $second.sheetTitles[0] -ceq $renamedTitle -and $second.markdown.Contains($heading)) 'Moving a sheet lost its identity or text.'
    $restored = Invoke-HubFixtureActions $Session @(@{ op = 'moveSheet'; target = 'right' })
    Assert-HubCondition ($restored.sheetIndex -eq 1 -and $restored.sheetTitles[0] -ceq $Before.sheet) 'Original tab order was not restored.'
}

Invoke-HubFixture 'Table ranges, merge and TSV' 'table' {
    param($Session, $Before)
    $range = Invoke-HubFixtureActions $Session @(@{ op = 'range'; target = 'B2:C3' })
    Assert-HubCondition ($range.range -ceq 'B2:C3' -and $range.tableRows -eq 5 -and $range.tableColumns -eq 4) 'Range did not address the expected grid.'
    Assert-HubCondition ($range.selection -ceq "Cut`tBoard`r`nFit`tWheel") 'Unexpected display-order selection.'
    $joined = Invoke-HubFixtureActions $Session @(
        @{ op = 'merge' }
        @{ op = 'expect'; target = 'contains'; text = 'rowspan' }
        @{ op = 'expect'; target = 'contains'; text = 'colspan' }
    )
    Assert-HubCondition ($joined.merges -eq 1 -and $joined.range -ceq 'B2:C3') 'Merged region or selection was lost.'
    $blocked = Invoke-HubFixtureActions $Session @(@{ op = 'fill'; target = 'B5' }) -FailureAt 0
    Assert-HubCondition ($blocked.markdown -ceq $joined.markdown) 'An invalid fill modified a merged region.'
    $split = Invoke-HubFixtureActions $Session @(@{ op = 'split' })
    Assert-HubCondition ($split.merges -eq 0 -and $split.selection -ceq $range.selection) 'Unmerge did not preserve the original contents.'
    $pasteText = "Rivet`tFrame`r`nBolt`tPanel"
    $pasted = Invoke-HubFixtureActions $Session @(
        @{ op = 'range'; target = 'B2:C3' }
        @{ op = 'paste'; text = $pasteText }
        @{ op = 'expect'; target = 'selection'; text = $pasteText }
    )
    Assert-HubCondition ($pasted.canUndo -and $pasted.markdown.Contains('Rivet')) 'TSV did not create one editable change.'
    $undone = Invoke-HubFixtureActions $Session @(@{ op = 'undo' })
    Assert-HubCondition ($undone.markdown -ceq $split.markdown) 'One undo failed to restore the pre-paste document.'
    $redone = Invoke-HubFixtureActions $Session @(@{ op = 'redo' })
    Assert-HubCondition ($redone.markdown -ceq $pasted.markdown) 'Redo failed to recover the pasted cells.'
}

Invoke-HubFixture 'Series, repeat and table growth' 'table' {
    param($Session, $Before)
    $filled = Invoke-HubFixtureActions $Session @(
        @{ op = 'range'; target = 'D2:D3' }
        @{ op = 'fill'; target = 'D5' }
        @{ op = 'range'; target = 'D5' }
        @{ op = 'expect'; target = 'selection'; text = '8' }
    )
    Assert-HubCondition ($filled.tableRows -eq 5 -and $filled.selection -ceq '8') 'Series did not continue by two.'
    $expanded = Invoke-HubFixtureActions $Session @(
        @{ op = 'range'; target = 'D2:D3' }
        @{ op = 'fill'; target = 'D7' }
        @{ op = 'range'; target = 'D7' }
    )
    Assert-HubCondition ($expanded.tableRows -eq 7 -and $expanded.selection -ceq '12') 'Vertical fill did not extend the table.'
    $repeated = Invoke-HubFixtureActions $Session @(
        @{ op = 'range'; target = 'D2:D3' }
        @{ op = 'repeat'; target = 'D5' }
        @{ op = 'range'; target = 'D4:D5' }
    )
    Assert-HubCondition ($repeated.selection -ceq "2`r`n4") 'Forced repetition unexpectedly generated a sequence.'
    $horizontal = Invoke-HubFixtureActions $Session @(
        @{ op = 'range'; target = 'D2' }
        @{ op = 'fill'; target = 'F2' }
        @{ op = 'range'; target = 'F2' }
        @{ op = 'fit'; target = 'full' }
    )
    Assert-HubCondition ($horizontal.tableColumns -eq 6 -and $horizontal.widthPercent -eq 100 -and $horizontal.selection -ceq '2') 'Horizontal expansion or full width failed.'
}

Invoke-HubFixture 'Headers, bands and blanks' 'table' {
    param($Session, $Before)
    $data = Invoke-HubFixtureActions $Session @(
        @{ op = 'range'; target = 'D1:D5' }
        @{ op = 'value'; target = 'blanks'; text = '12' }
        @{ op = 'range'; target = 'D1:D5' }
    )
    Assert-HubCondition ($data.selection -ceq "Time`r`n2`r`n4`r`n6`r`n12") 'Blank-only entry changed an existing value or header.'
    $keys = Invoke-HubFixtureActions $Session @(
        @{ op = 'range'; target = 'B2' }
        @{ op = 'key'; target = 'Shift+Right' }
        @{ op = 'expect'; target = 'range'; text = 'B2:C2' }
        @{ op = 'key'; target = 'Shift+Space' }
    )
    Assert-HubCondition ($keys.range -ceq 'A2:D2') 'Row keyboard selection missed part of the table.'
    $duplicate = Invoke-HubFixtureActions $Session @(@{ op = 'row'; target = 'duplicate' })
    Assert-HubCondition ($duplicate.tableRows -eq 6) 'Duplicating the selected row failed.'
    $inserted = Invoke-HubFixtureActions $Session @(
        @{ op = 'range'; target = 'C2' }
        @{ op = 'column'; target = 'after' }
    )
    Assert-HubCondition ($inserted.tableColumns -eq 5) 'Inserting a column did not resize the grid.'
}

Invoke-HubFixture 'Cell exchange and grouped insertion' 'table' {
    param($Session, $Before)
    $moved = Invoke-HubFixtureActions $Session @(
        @{ op = 'range'; target = 'A2:B2' }
        @{ op = 'exchange'; target = 'B2' }
        @{ op = 'expect'; target = 'range'; text = 'B2:C2' }
        @{ op = 'expect'; target = 'selection'; text = "Box`tCut" }
        @{ op = 'range'; target = 'A2' }
    )
    Assert-HubCondition ($moved.selection -ceq 'Board') 'The displaced value was lost during an overlapping move.'
    $blocked = Invoke-HubFixtureActions $Session @(@{ op = 'exchange'; target = 'A1' }) -FailureAt 0
    Assert-HubCondition ($blocked.markdown -ceq $moved.markdown) 'A data move overwrote a header.'
    $undo = Invoke-HubFixtureActions $Session @(@{ op = 'undo' })
    Assert-HubCondition ($undo.markdown -ceq $Before.markdown -and $undo.range -ceq 'A2:B2') 'Undo failed to restore the source range.'
    $rows = Invoke-HubFixtureActions $Session @(
        @{ op = 'range'; target = 'A2:B3' }
        @{ op = 'row'; target = 'beforegroup' }
    )
    Assert-HubCondition ($rows.tableRows -eq 7 -and $rows.range -ceq 'A2:D3') 'The inserted row count did not match the selection.'
    $columns = Invoke-HubFixtureActions $Session @(
        @{ op = 'range'; target = 'B2:C2' }
        @{ op = 'column'; target = 'aftergroup' }
    )
    Assert-HubCondition ($columns.tableColumns -eq 6 -and $columns.range -ceq 'D1:E7') 'The inserted column count did not match the selection.'
    $saved = Invoke-HubFixtureActions $Session @(
        @{ op = 'save' }
        @{ op = 'edit' }
        @{ op = 'range'; target = 'B4:C4' }
    )
    Assert-HubCondition ($saved.selection -ceq "Cut`tBoard") 'Grouped insertion failed to preserve the original cells on reload.'
}

Invoke-HubFixture 'Selection scope, cell mode and protected headers' 'table' {
    param($Session, $Before)
    $bands = Invoke-HubFixtureActions $Session @(
        @{ op = 'range'; target = 'C3:B2' }
        @{ op = 'row'; target = 'select' }
        @{ op = 'expect'; target = 'range'; text = 'A2:D3' }
        @{ op = 'range'; target = 'B2:C3' }
        @{ op = 'column'; target = 'select' }
        @{ op = 'expect'; target = 'range'; text = 'B1:C5' }
        @{ op = 'range'; target = '2:3' }
        @{ op = 'key'; target = 'Ctrl+Space' }
    )
    Assert-HubCondition ($bands.range -ceq 'A1:D5' -and -not $bands.cellEditing) 'Selection expansion lost part of the original range.'
    $multi = Invoke-HubFixtureActions $Session @(@{ op = 'cellMode'; target = 'edit' }) -FailureAt 0
    Assert-HubCondition ($multi.range -ceq $bands.range -and -not $multi.cellEditing) 'A multi-cell edit silently chose one cell.'
    foreach ($target in @('before', 'earlier', 'remove')) {
        $blocked = Invoke-HubFixtureActions $Session @(
            @{ op = 'range'; target = '1:1' }
            @{ op = 'row'; target = $target }
        ) -FailureAt 1
        Assert-HubCondition ($blocked.markdown -ceq $Before.markdown -and $blocked.range -ceq 'A1:D1') 'A header edit changed data or selection.'
    }
    $mode = Invoke-HubFixtureActions $Session @(
        @{ op = 'range'; target = 'B3' }
        @{ op = 'cellMode'; target = 'edit' }
        @{ op = 'cellMode'; target = 'edit' }
        @{ op = 'expect'; target = 'cellEditing'; text = 'true' }
        @{ op = 'cellMode'; target = 'select' }
        @{ op = 'expect'; target = 'cellEditing'; text = 'false' }
        @{ op = 'expect'; target = 'selection'; text = 'Fit' }
    )
    Assert-HubCondition ($mode.markdown -ceq $Before.markdown -and $mode.range -ceq 'B3' -and -not $mode.canUndo) 'Changing cell mode created an edit.'
    $merged = Invoke-HubFixtureActions $Session @(
        @{ op = 'range'; target = 'B2:C3' }
        @{ op = 'merge' }
        @{ op = 'cellMode'; target = 'edit' }
        @{ op = 'expect'; target = 'cellEditing'; text = 'true' }
        @{ op = 'cellMode'; target = 'select' }
    )
    Assert-HubCondition ($merged.range -ceq 'B2:C3' -and $merged.merges -eq 1 -and -not $merged.cellEditing) 'A merged cell lost its footprint on exit.'
    $blockedMerge = Invoke-HubFixtureActions $Session @(@{ op = 'sort'; target = 'ascending' }) -FailureAt 0
    Assert-HubCondition ($blockedMerge.markdown -ceq $merged.markdown -and -not $blockedMerge.sortColumn) 'A sort split a merged cell.'
}

Invoke-HubFixture 'Temporary sort and explicit document order' 'table' {
    param($Session, $Before)
    $original = "Box`r`nCart`r`nPaint"
    $descending = "Paint`r`nCart`r`nBox"
    $view = Invoke-HubFixtureActions $Session @(
        @{ op = 'range'; target = 'D2' }
        @{ op = 'sort'; target = 'ascending' }
        @{ op = 'expect'; target = 'sortDirection'; text = 'ascending' }
        @{ op = 'sort'; target = 'descending' }
        @{ op = 'expect'; target = 'sortColumn'; text = 'D' }
        @{ op = 'expect'; target = 'range'; text = 'D4' }
        @{ op = 'range'; target = 'A2:A4' }
        @{ op = 'expect'; target = 'selection'; text = $descending }
    )
    Assert-HubCondition ($view.markdown -ceq $Before.markdown -and -not $view.canUndo) 'A temporary sort rewrote the document.'
    foreach ($target in @('after', 'duplicate', 'remove')) {
        $blocked = Invoke-HubFixtureActions $Session @(@{ op = 'row'; target = $target }) -FailureAt 0
        Assert-HubCondition ($blocked.markdown -ceq $Before.markdown -and $blocked.selection -ceq $descending) 'A sorted row operation targeted source positions.'
    }
    $clear = Invoke-HubFixtureActions $Session @(@{ op = 'sort'; target = 'clear' })
    Assert-HubCondition (-not $clear.sortDirection -and -not $clear.sortColumn -and $clear.selection -ceq $original) 'Clearing a temporary sort failed to recover source order.'
    $applied = Invoke-HubFixtureActions $Session @(
        @{ op = 'range'; target = 'D2' }
        @{ op = 'sort'; target = 'descending' }
        @{ op = 'range'; target = 'A2:A4' }
        @{ op = 'sort'; target = 'apply' }
        @{ op = 'expect'; target = 'selection'; text = $descending }
    )
    Assert-HubCondition ($applied.markdown -cne $Before.markdown -and $applied.canUndo -and -not $applied.sortColumn) 'Applying the sort did not commit the visible order.'
    $undo = Invoke-HubFixtureActions $Session @(@{ op = 'undo' })
    Assert-HubCondition ($undo.markdown -ceq $Before.markdown -and $undo.sortDirection -ceq 'descending' -and $undo.selection -ceq $descending) 'Undo failed to restore the sorted view.'
    $redo = Invoke-HubFixtureActions $Session @(@{ op = 'redo' })
    Assert-HubCondition ($redo.markdown -ceq $applied.markdown -and -not $redo.sortColumn) 'Redo left the temporary sort active.'
    $saved = Invoke-HubFixtureActions $Session @(
        @{ op = 'save' }
        @{ op = 'edit' }
        @{ op = 'range'; target = 'A2:A4' }
    )
    Assert-HubCondition ($saved.selection -ceq $descending -and -not $saved.sortDirection) 'The reordered document changed when reopened.'
}

Invoke-HubFixture 'Sort column identity across structural undo' 'table' {
    param($Session, $Before)
    $expanded = Invoke-HubFixtureActions $Session @(
        @{ op = 'range'; target = 'D2' }
        @{ op = 'sort'; target = 'descending' }
        @{ op = 'range'; target = 'B2' }
        @{ op = 'column'; target = 'before' }
    )
    Assert-HubCondition ($expanded.tableColumns -eq 5 -and $expanded.sortColumn -ceq 'E' -and $expanded.range -ceq 'B2') 'Column insertion changed the sorted record or sort key.'
    $undo = Invoke-HubFixtureActions $Session @(@{ op = 'undo' })
    Assert-HubCondition ($undo.markdown -ceq $Before.markdown -and $undo.sortColumn -ceq 'D' -and $undo.selection -ceq 'Mix') 'Undo followed the wrong column or row.'
    $removed = Invoke-HubFixtureActions $Session @(
        @{ op = 'redo' }
        @{ op = 'expect'; target = 'sortColumn'; text = 'E' }
        @{ op = 'range'; target = 'E:E' }
        @{ op = 'column'; target = 'remove' }
    )
    Assert-HubCondition ($removed.tableColumns -eq 4 -and -not $removed.sortColumn) 'Deleting the sort column left a stale key.'
    $restored = Invoke-HubFixtureActions $Session @(@{ op = 'undo' })
    Assert-HubCondition ($restored.markdown -ceq $expanded.markdown -and $restored.sortColumn -ceq 'E' -and $restored.range -ceq 'E1:E5') 'Undo did not restore the deleted sort key and complete column.'
}

Invoke-HubFixture 'Fill existing blanks and preserve user values' 'table' {
    param($Session, $Before)
    $seed = Invoke-HubFixtureActions $Session @(
        @{ op = 'range'; target = 'D4' }
        @{ op = 'paste'; text = '19' }
        @{ op = 'range'; target = 'D2:D3' }
    )
    foreach ($bad in @(
        @{ op = 'fill'; target = 'D6'; text = 'blanks' }
        @{ op = 'repeat'; target = 'C5'; text = 'blanks' }
        @{ op = 'repeat'; target = 'D5'; text = 'blankz' }
    )) {
        $denied = Invoke-HubFixtureActions $Session @($bad) -FailureAt 0
        Assert-HubCondition ($denied.markdown -ceq $seed.markdown -and $denied.range -ceq 'D2:D3') 'An invalid fill grew the grid or overwrote an existing value.'
    }
    $series = Invoke-HubFixtureActions $Session @(@{ op = 'fill'; target = 'D5'; text = 'blanks' })
    Assert-HubCondition ($series.selection -ceq "2`r`n4`r`n19`r`n8") 'The empty-only series skipped a sequence position or replaced a user value.'
    $repeated = Invoke-HubFixtureActions $Session @(
        @{ op = 'undo' }
        @{ op = 'expect'; target = 'range'; text = 'D2:D3' }
        @{ op = 'repeat'; target = 'D5'; text = 'blanks' }
    )
    Assert-HubCondition ($repeated.selection -ceq "2`r`n4`r`n19`r`n4") 'The empty-only repeat changed a protected value or generated a series.'
    $undo = Invoke-HubFixtureActions $Session @(@{ op = 'undo' })
    Assert-HubCondition ($undo.markdown -ceq $seed.markdown) 'A single undo did not reverse the empty-only fill.'
}

Invoke-HubFixture 'Precise sizing and nested cell elements' 'table' {
    param($Session, $Before)
    $precise = Invoke-HubFixtureActions $Session @(
        @{ op = 'range'; target = 'B2:C3' }
        @{ op = 'size'; target = 'row'; text = '56' }
        @{ op = 'size'; target = 'column'; text = '176' }
    )
    Assert-HubCondition ($precise.columnPixels -eq 176 -and $precise.rowPixels -eq 56) 'Selected dimensions do not include the cell inset.'
    foreach ($bad in @('12px', '-20', '1217', '99.5')) {
        $denied = Invoke-HubFixtureActions $Session @(@{ op = 'size'; target = 'column'; text = $bad }) -FailureAt 0
        Assert-HubCondition ($denied.markdown -ceq $precise.markdown) 'An invalid dimension modified the document.'
    }
    $fill = Invoke-HubFixtureActions $Session @(@{ op = 'fit'; target = 'column' })
    Assert-HubCondition ($fill.fillColumn -ceq 'C' -and $fill.widthPercent -eq 100) 'Fill did not follow the selected column.'
    $fixed = Invoke-HubFixtureActions $Session @(@{ op = 'fit'; target = 'fixed' })
    Assert-HubCondition (-not $fixed.fillColumn -and $fixed.widthPercent -eq 0) 'Fixed widths retained the responsive fill mode.'
    $relative = Invoke-HubFixtureActions $Session @(
        @{ op = 'size'; target = 'percent'; text = '75' }
        @{ op = 'range'; target = 'A5' }
    )
    Assert-HubCondition ($relative.widthPercent -eq 75) 'A relative width was not applied.'
    foreach ($bad in @('/image', '/table', '/asset', '/unknown')) {
        $denied = Invoke-HubFixtureActions $Session @(@{ op = 'cellBlock'; target = $bad }) -FailureAt 0
        Assert-HubCondition ($denied.markdown -ceq $relative.markdown -and -not $denied.cellEditing) 'An unsupported cell command changed the editor.'
    }
    $headingCell = Invoke-HubFixtureActions $Session @(
        @{ op = 'cellBlock'; target = '/h2' }
        @{ op = 'type'; index = 0; text = 'Inspection' }
    )
    Assert-HubCondition ($headingCell.cellEditing -and $headingCell.markdown.Contains('## Inspection')) 'The cell heading did not use the insertion menu path.'
}

<#
 @brief Verify a single generated drop through undo, redo, publication and reopening.
 @param Cell Expect a private logical target in a table instead of a redacted document path.
#>
function Test-HubGeneratedImage {
    param([string] $Session, $Before, [switch] $Cell)
    $inserted = Invoke-HubFixtureActions $Session @(@{ op = 'dropImage' })
    Assert-HubCondition ($inserted.imageDrops -eq 1 -and $inserted.draftAttachments -eq 1) 'Generated image was not staged exactly once.'
    Assert-HubCondition (-not $inserted.markdown.Contains('MDHarborChecks')) 'A local staging path leaked into inspection.'
    if ($Cell) {
        Assert-HubCondition ($inserted.markdown -cmatch '\./\.mdharbor_drafts/images/[0-9a-fA-F]{32}\.png' -and
            -not $inserted.markdown.Contains('fixture:') -and $inserted.markdown.Contains('図')) 'The cell lost its logical image target or its existing text.'
    }
    else {
        Assert-HubCondition ($inserted.markdown.Contains('fixture:') -and $inserted.markdown.Contains('Verification-1.png') -and
            $inserted.markdown.Contains('Production notes')) 'The document lost its masked attachment or its existing text.'
    }
    $undo = Invoke-HubFixtureActions $Session @(@{ op = 'undo' })
    Assert-HubCondition ($undo.draftAttachments -eq 0 -and $undo.markdown -ceq $Before.markdown) 'Undo did not remove just the dropped image.'
    $redo = Invoke-HubFixtureActions $Session @(@{ op = 'redo' })
    Assert-HubCondition ($redo.draftAttachments -eq 1 -and $redo.markdown -ceq $inserted.markdown) 'Redo did not restore the same image target.'
    $saved = Invoke-HubFixtureActions $Session @(@{ op = 'save' })
    Assert-HubCondition (-not $saved.editing -and $saved.draftAttachments -eq 0 -and
        $saved.markdown.Contains('../Attachments/Verification-1.png') -and -not $saved.markdown.Contains('.mdharbor_drafts') -and
        -not $saved.markdown.Contains('fixture:')) 'The saved image must use the final relative target.'
    $reopened = Invoke-HubFixtureActions $Session @(@{ op = 'edit' })
    Assert-HubCondition ($reopened.editing -and $reopened.markdown -ceq $saved.markdown) 'Reopening changed the published image reference.'
}

Invoke-HubFixture 'Cell IME and generated file drop' 'table' {
    param($Session, $Before)
    $active = Invoke-HubFixtureActions $Session @(
        @{ op = 'range'; target = 'A5' }
        @{ op = 'key'; target = 'F2' }
    )
    Assert-HubCondition $active.cellEditing 'F2 did not activate the nested Markdown editor.'
    $converted = Invoke-HubFixtureActions $Session @(
        @{ op = 'compose'; target = 'ず'; text = '図' }
        @{ op = 'expect'; target = 'contains'; text = '図' }
    )
    Assert-HubCondition ($converted.cellEditing -and -not $converted.imeActive) 'An IME conversion moved to another cell.'
    $denied = Invoke-HubFixtureActions $Session @(@{ op = 'dropImage'; target = 'untrusted.png' }) -FailureAt 0
    Assert-HubCondition ($denied.imageDrops -eq 0 -and $denied.draftAttachments -eq 0) 'A caller-supplied drop source was accepted.'
    Test-HubGeneratedImage $Session $converted -Cell
}

if ($Visible) {
    # A document needs arranged geometry to choose the drop line. Cell tests also run in a detached session.
    Invoke-HubFixture 'Document drop and relative attachment publication' 'paragraph' -Show {
        param($Session, $Before)
        Test-HubGeneratedImage $Session $Before
    }
}

Invoke-HubFixture 'Rejected commands and batch isolation' 'blank' {
    param($Session, $Before)
    foreach ($command in @('/image', '/asset', '/spec')) {
        $blocked = Invoke-HubFixtureActions $Session @(@{ op = 'slash'; target = $command }) -FailureAt 0
        Assert-HubCondition ($blocked.markdown -ceq $Before.markdown -and -not $blocked.slashOpen) 'Blocked picker modified the fixture.'
    }
    $menu = Invoke-HubFixtureActions $Session @(@{ op = 'type'; text = '/image' })
    Assert-HubCondition $menu.slashOpen 'Image picker command was not found.'
    $ignored = Invoke-HubFixtureActions $Session @(@{ op = 'key'; target = 'Enter' }) -FailureAt 0
    Assert-HubCondition ($ignored.slashOpen -and -not $ignored.dirty) 'A picker escaped the keyboard guard.'
    $stopped = Invoke-HubFixtureActions $Session @(
        @{ op = 'key'; target = 'Escape' }
        @{ op = 'type'; text = 'A😀B' }
        @{ op = 'select'; offset = 2; length = 0 }
        @{ op = 'type'; text = 'must not run' }
    ) -FailureAt 2
    Assert-HubCondition ($stopped.markdown -ceq 'A😀B') 'A rejected UTF-16 selection did not stop the batch.'
    foreach ($action in @(
        @{ op = 'key'; target = 'Ctrl+V' }
        @{ op = 'key'; target = 'Shift+Delete' }
        @{ op = 'range'; target = 'A0' }
        @{ op = 'sheet'; index = 999 }
        @{ op = 'imeCommit'; text = 'orphaned' }
        @{ op = 'unknown' }
    )) {
        $rejected = Invoke-HubFixtureActions $Session @($action) -FailureAt 0
        Assert-HubCondition ($rejected.markdown -ceq $stopped.markdown) 'A rejected action changed the fixture.'
    }
}

# A Markdown editor must preserve the fence, source and editing controls independently of the optional renderer.
Invoke-HubFixture 'Mermaid slash insertion, source editing and save' 'blank' {
    param($Session, $Before)
    $inserted = Invoke-HubFixtureActions $Session @(@{ op = 'slash'; index = 0; target = '/mermaid' })
    Assert-HubCondition (-not $inserted.slashOpen -and $inserted.markdown.Contains('```mermaid') -and
        -not $inserted.markdown.Contains('/mermaid')) 'Mermaid insertion left a slash command or lost the language.'
    $source = "flowchart LR`n    A[入力] --> B[出力]"
    $edited = Invoke-HubFixtureActions $Session @(@{ op = 'code'; index = 0; text = $source })
    Assert-HubCondition ($edited.editing -and $edited.markdown.Contains('A[入力] --> B[出力]')) 'Editing a diagram requires an installed renderer.'
    $saved = Invoke-HubFixtureActions $Session @(@{ op = 'save' })
    Assert-HubCondition (-not $saved.editing -and $saved.markdown -ceq $edited.markdown) 'The saved diagram changed or stayed in editing mode.'
    $reopened = Invoke-HubFixtureActions $Session @(@{ op = 'edit' })
    Assert-HubCondition ($reopened.editing -and $reopened.markdown -ceq $saved.markdown) 'Opening a saved diagram changed the source.'
    $mermaid.source = 'passed'
}

if ($Visible) {
    Invoke-HubFixture 'Mermaid preview availability' 'mermaid' -Show {
        param($Session, $Before)
        $good = Wait-HubDiagram $Session 'ready' -Probe
        if ($good.status -cin @('unavailable', 'installing')) {
            $mermaid.reason = $good.status
            # Verify that the fallback stays editable after the extension availability check completes.
            $fallback = Invoke-HubFixtureActions $Session @(
                @{ op = 'code'; index = 0; text = "graph LR`n    A --> B" }
                @{ op = 'save' }
            )
            Assert-HubCondition (-not $fallback.editing -and $fallback.markdown.Contains('A --> B')) 'The fallback could not save diagram source.'
            if ($RequireMermaid) { throw "Mermaid rendering required but the renderer is $($good.status)." }
            Write-Verbose "Mermaid rendering skipped because the renderer is $($good.status). Source editing passed."
            return
        }
        $broken = Invoke-HubFixtureActions $Session @(@{ op = 'code'; index = 0; text = "flowchart TD`n A[broken" })
        Assert-HubCondition ($broken.markdown.Contains('A[broken')) 'The diagram editor rejected the invalid source before preview.'
        $failure = Wait-HubDiagram $Session 'error' $good.requested
        Assert-HubCondition ($failure.rendered -eq $good.rendered -and $failure.message.Length -gt 0) 'A syntax error discarded the previous rendering or gave no diagnostic.'
        $fixed = Invoke-HubFixtureActions $Session @(
            @{ op = 'code'; index = 0; text = "sequenceDiagram`n    Alice->>Bob: Ready?`n    Bob-->>Alice: Yes" }
        )
        $ready = Wait-HubDiagram $Session 'ready' $failure.requested
        Assert-HubCondition ($ready.message.Length -eq 0 -and $fixed.markdown.Contains('sequenceDiagram')) 'Valid code did not clear the syntax diagnostic.'
        $theme = Invoke-HubFixtureActions $Session @(@{ op = 'theme'; index = 0 })
        $changed = Wait-HubDiagram $Session 'ready' $ready.requested
        Assert-HubCondition ($changed.dark -ne $ready.dark -and $theme.markdown -ceq $fixed.markdown) 'Changing the preview theme changed the source or failed to repaint.'
        $refresh = Invoke-HubFixtureActions $Session @(@{ op = 'refresh'; index = 0 })
        $repainted = Wait-HubDiagram $Session 'ready' $changed.requested
        Assert-HubCondition ($repainted.dark -eq $changed.dark -and $refresh.markdown -ceq $fixed.markdown) 'Refreshing changed the theme or source.'

        # Reading mode exposes the same theme and refresh controls, while the source remains protected.
        $saved = Invoke-HubFixtureActions $Session @(@{ op = 'save' })
        $readDiagram = Wait-HubDiagram $Session 'ready'
        $reading = Invoke-HubFixtureActions $Session @(@{ op = 'theme'; index = 0 })
        $restyled = Wait-HubDiagram $Session 'ready' $readDiagram.requested
        Assert-HubCondition (-not $reading.editing -and $restyled.dark -ne $readDiagram.dark -and $reading.markdown -ceq $saved.markdown) 'Reading mode could not restyle a published diagram.'
        $null = Invoke-HubFixtureActions $Session @(@{ op = 'code'; index = 0; text = 'invalid' }) -FailureAt 0
        $redraw = Invoke-HubFixtureActions $Session @(@{ op = 'refresh'; index = 0 })
        $rendered = Wait-HubDiagram $Session 'ready' $restyled.requested
        Assert-HubCondition ($rendered.dark -eq $restyled.dark -and $redraw.markdown -ceq $saved.markdown) 'The preview exposed or changed the source in reading mode.'
        $mermaid.rendering = 'passed'
        $mermaid.reason = ''
    }
}

$minimum = @{ Full = 21; Quick = $quickChecks.Count; Editing = 10; Tables = 10; Mermaid = 1 }[$Suite]
if ($checks.Count -lt $minimum) { throw "Incomplete $Suite verification. Only $($checks.Count) fixtures ran." }
[pscustomobject]@{
    passed = $true
    suite = $Suite
    connectMs = $connectMs
    # Keep direct check counts comparable across runs. The owner reports pacing calls separately.
    requests = $client.Id - $firstRequest - $(if ($CheckPacing) { $CheckPacing.Requests } else { 0 })
    timings = $timings.ToArray()
    diagramWaitMs = [long]$statistics.diagramWaitMs
    fixtures = $checks.Count
    checks = $checks.ToArray()
    assertions = $statistics.assertions
    rejectedBatches = $statistics.rejectedBatches
    actions = $statistics.actions
    successfulBatchesMs = [Math]::Round($statistics.performMs, 2)
    inspectionMs = [Math]::Round($statistics.inspectMs, 2)
    slowestOperation = $statistics.peakOp
    slowestMs = [Math]::Round($statistics.peakMs, 2)
    slowTaskWaits = $client.SlowTaskWaits - $priorWaits
    language = $Language
    visible = [bool]$Visible
    mermaid = [pscustomobject]$mermaid
    seconds = [Math]::Round($clock.Elapsed.TotalSeconds, 2)
}
