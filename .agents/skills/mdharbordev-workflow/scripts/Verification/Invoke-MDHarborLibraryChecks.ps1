#requires -Version 5.1
<#
 @file Invoke-MDHarborLibraryChecks.ps1
.SYNOPSIS
Check library and reference tools in an isolated MDHarbor session without driving desktop input.
.DESCRIPTION
Supply optional portable targets from the active project to include real Blueprint and data asset metadata.
No project document is created, selected or saved. The original image and text are written to a private test folder.
#>
[CmdletBinding()]
param(
    [int] $ExpectedProcessId = 0,
    [string[]] $AdditionalTargets = @(),
    [Parameter(DontShow)] [hashtable] $SharedClient
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$clock = [Diagnostics.Stopwatch]::StartNew()
Import-Module (Join-Path $PSScriptRoot '../../../mdharbor-mcp/scripts/MDHarbor.Mcp.psm1') -Force:($null -eq $SharedClient) -ErrorAction Stop
# The inbox Windows shell has no Markdown renderer. Keep independent source checks in both hosts.
$hasRenderer = $PSVersionTable.PSEdition -eq 'Core' -and
    [bool](Get-Command -Name ConvertFrom-Markdown -CommandType Cmdlet -ErrorAction SilentlyContinue)
$importer = Join-Path $PSScriptRoot '../../../mdharbor-mcp/scripts/Import-MDHarborMarkdown.ps1'
$client = & (Join-Path $PSScriptRoot 'Connect-MDHarborCheck.ps1') -ExpectedProcessId $ExpectedProcessId -SharedClient $SharedClient
$priorWaits = $client.SlowTaskWaits
$firstRequest = $client.Id
$connectMs = $clock.ElapsedMilliseconds
$stats = @{ assertions = 0; checks = 0 }

<#
@brief Fail immediately and leave the session cleanup to the owning try block.
#>
function Assert-LibraryCheck {
    param([bool] $Condition, [string] $Failure)
    if (-not $Condition) { throw $Failure }
    $stats.assertions++
}

<#
@brief Keep assertions on ordinary tool failures separate from transport or server errors.
#>
function Invoke-CheckedTool {
    param(
        [string] $Name,
        [hashtable] $Arguments,
        [string] $Toolset = 'Library',
        [switch] $ExpectFailure
    )
    $reply = Invoke-MDHarborTool -Client $client -Name $Name -Toolset $Toolset -Arguments $Arguments
    if ($ExpectFailure -and $reply.ok) { throw "$Name unexpectedly succeeded." }
    if (-not $ExpectFailure -and -not $reply.ok) {
        # Report just the failing operation, leaving document text and session tokens out of diagnostics.
        if ($Name -eq 'Perform' -and $reply.PSObject.Properties['failedAt'] -and
            $reply.failedAt -ge 0 -and $reply.failedAt -lt $Arguments.actions.Count) {
            $op = $Arguments.actions[$reply.failedAt].op
            throw "$Name failed on action $($reply.failedAt) ($op). $($reply.error)"
        }
        throw "$Name failed. $($reply.error)"
    }
    $stats.checks++
    return $reply
}

# This scratch editor owns every library mutation, including tests of stale or invalid tokens.
$workspace = Invoke-CheckedTool BeginSession @{ fixture = 'blank'; bShowWindow = $false } Verification
$token = $workspace.session
$root = Join-Path ([IO.Path]::GetTempPath()) ('MDHarborCheck-' + [guid]::NewGuid().ToString('N'))
$attachmentDir = Join-Path $root 'Attachments'
$path = Join-Path $root 'Portable Example.md'
$imagePath = Join-Path $attachmentDir 'Test Image.png'
$extraPath = Join-Path $root 'More.md'
$extraImagePath = Join-Path $attachmentDir '図 #1.png'
$owned = $false
try {
    $info = Invoke-CheckedTool DescribeLibrary @{ session = $token }
    Assert-LibraryCheck ($info.scope -ceq 'verification') 'An isolated service was expected.'
    # Inspect the same menu snapshot as the editor. Listing commands must not run a factory or edit a sheet.
    $diagrams = @($info.extensions | Where-Object id -eq 'MDHarbor.Mermaid')
    Assert-LibraryCheck ($diagrams.Count -eq 1 -and $diagrams[0].languages -ccontains 'mmd') 'Mermaid preference not discoverable.'
    $catalog = Invoke-CheckedTool ListEditorCommands @{ session = $token; surface = 'document'; query = ''; limit = 2 }
    Assert-LibraryCheck ($catalog.items.Count -eq 2 -and $catalog.nextOffset -eq 2) 'Unexpected command page.'
    $match = Invoke-CheckedTool ListEditorCommands @{ session = $token; surface = 'document'; query = '/info' }
    Assert-LibraryCheck ($match.items[0].command -ceq '/note' -and $match.items[0].aliases -ccontains '/info' -and
        $match.items[0].owner -eq 'MDHarbor') 'Command alias search failed.'
    $inline = Invoke-CheckedTool ListEditorCommands @{ session = $token; surface = 'inline'; query = '/rule' }
    Assert-LibraryCheck ($inline.items[0].command -ceq '/hr') 'Missing inline command.'
    $cells = Invoke-CheckedTool ListEditorCommands @{ session = $token; surface = 'cell'; query = '' ; limit = 100 }
    Assert-LibraryCheck ($cells.total -gt 0 -and !@($cells.items | Where-Object command -eq '/table').Count) 'A cell offered a nested table.'
    $null = Invoke-CheckedTool ListEditorCommands @{ session = $token; surface = 'unknown'; query = '' } -ExpectFailure
    $null = Invoke-CheckedTool ListEditorCommands @{ session = $token + '-expired'; surface = 'cell'; query = '' } -ExpectFailure
    $null = Invoke-CheckedTool DescribeLibrary @{ session = $token + '-expired' } -ExpectFailure
    $null = Invoke-CheckedTool GetDocument @{ session = $token; documentId = '../other' } -ExpectFailure
    $null = Invoke-CheckedTool OpenDocument @{ session = $token; documentId = 'x' } -ExpectFailure
    $null = Invoke-CheckedTool OpenSheet @{ session = $token; documentId = 'x'; sheetId = 'y' } -ExpectFailure
    $initial = Invoke-CheckedTool ListDocuments @{ session = $token; query = '' }
    Assert-LibraryCheck ($initial.total -eq 1) 'The fixture must start with a single temporary document.'

    # Resolve a known native property from the runtime registry, without assuming translated display names.
    $owners = Invoke-CheckedTool FindOwners @{ query = '/Script/Engine.Actor'; bNative = $true; bAssets = $false; limit = 1 } References
    Assert-LibraryCheck ($owners.items.Count -eq 1 -and $owners.items[0].owner -ceq '/Script/Engine.Actor') 'Native owner lookup failed.'
    $members = Invoke-CheckedTool ListMembers @{ owner = $owners.items[0].owner; kind = 'property'; query = ''; limit = 4 } References
    Assert-LibraryCheck ($members.items.Count -ge 1 -and $members.items[0].kind -eq 'property') 'Expected a visible Actor property.'
    $dispatcher = Invoke-CheckedTool ResolveReference @{ target = 'ueasset:/Script/Engine.Actor#property/OnActorBeginOverlap' } References
    Assert-LibraryCheck ($dispatcher.event -and $dispatcher.kind -ceq 'property') 'The exposed Actor dispatcher is not linked as a property.'
    $null = Invoke-CheckedTool ResolveReference @{ target = 'ueasset:/Script/Engine.Actor#function/OnActorBeginOverlap' } References -ExpectFailure
    # Include an owner and two distinct members in every run, including empty projects.
    $targets = @($members.items[0].target, $owners.items[0].target, 'ueasset:/Script/Engine.Actor#function/K2_GetActorLocation')
    foreach ($candidate in $AdditionalTargets) {
        if ($candidate -cnotin $targets) { $targets += $candidate }
    }
    $links = @(foreach ($target in $targets) {
        $reference = Invoke-CheckedTool ResolveReference @{ target = $target } References
        Assert-LibraryCheck ($reference.markdown.Contains('](ueasset:') -and $reference.target -ceq $target) 'Reference round trip changed its target.'
        $reference.markdown
    })
    $null = Invoke-CheckedTool ResolveReference @{ target = '/Script/Engine.Actor#property/NoSuchVisibleField' } References -ExpectFailure

    # A temporary file is the actual import source, not a preloaded library fixture.
    if (Test-Path -LiteralPath $root) { throw 'The temporary path exists.' }
    $null = [IO.Directory]::CreateDirectory($attachmentDir)
    $owned = $true
    $image = [Convert]::FromBase64String('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk+A8AAQUBAScY42YAAAAASUVORK5CYII=')
    [IO.File]::WriteAllBytes($imagePath, $image)
    $newline = [char]10
    $sourceText = @('# 日本語の設計メモ', '', 'Visible reference — café 🚧', ($links -join ' '), '',
        '![Test](Attachments/Test%20Image.png)', '', '~~~md', $links[0], '~~~', '') -join $newline
    [IO.File]::WriteAllText($path, $sourceText, [Text.UTF8Encoding]::new($true))
    $opts = @{ Path = $path; Session = $token; Folder = 'Examples/External'; ExpectedProcessId = $client.EditorProcessId }
    $preview = & $importer @opts
    Assert-LibraryCheck (-not $preview.applied -and $preview.attachments.Count -eq 1) 'Preview must recognize the linked image without writing.'
    # These paths must fail as logical identifiers or portable links before touching local files.
    foreach ($blocked in @('[file](file:///temp/a.txt)', '<img src="../../other.png">', '[escape](mdharbor-spec:../Outside)',
        '![bad](%3C/example.png%3E)', '[![bad](%3C../outside.png%3E "help")](guide.md)',
        '[![bad](<file:///private.png> "help")](guide.md)', '[hidden](%2e%2e/other)', '[network](//example.invalid/file)', '![video](Attachments/Unsupported.mp4)',
        '![bad](Attachments/%2e%2e%2Fbad.png)', '![bad](Attachments/%252e%252e%252Fbad.png)',
        '![bad](Attachments/%C0%AFbad.png)', '![bad](Attachments/%00bad.png)')) {
        $null = Invoke-CheckedTool ImportMarkdown @{ session = $token; submission = @{ title = 'Check'; markdown = $blocked } } -ExpectFailure
    }
    $null = Invoke-CheckedTool ImportMarkdown @{ session = $token; submission = @{
        title = 'Safe examples'; markdown = (@('[outside](https://example.invalid/a?q=1)', '~~~md', '[file](file:///example.txt)', '~~~') -join $newline)
    } }
    $nested = Invoke-CheckedTool ImportMarkdown @{ session = $token; submission = @{
        title = 'Linked image'; markdown = '[![map](<Attachments/one two.png> "help")](guide.md)'
    } }
    Assert-LibraryCheck ($nested.attachments.Count -eq 1 -and $nested.attachments[0] -ceq 'Attachments/one two.png') 'A linked image was missed.'
    foreach ($name in @('Attachments', '.private', 'Sheets')) {
        $null = Invoke-CheckedTool ImportMarkdown @{ session = $token; submission = @{ title = $name; markdown = 'sample' } } -ExpectFailure
    }
    $afterPreview = Invoke-CheckedTool ListDocuments @{ session = $token; query = '' }
    Assert-LibraryCheck ($afterPreview.total -eq $initial.total) 'Preview changed the library.'
    $opts.ExpectedDocumentId = $preview.documentId
    $opts.ExpectedProject = $preview.project
    $stale = @{ title = 'Portable Example'; folder = 'Examples/External'; markdown = 'Changed'; expectedId = $preview.documentId; revision = $preview.revision; bApply = $true }
    $null = Invoke-CheckedTool ImportMarkdown @{ session = $token; submission = $stale } -ExpectFailure
    $published = & $importer @opts -Apply -Plan $preview -IncludeAttachments
    Assert-LibraryCheck ($published.applied -and -not $published.opened -and $published.documentId -ceq $preview.documentId) 'Unexpected import destination.'
    $id = $published.documentId
    $null = Invoke-CheckedTool ImportMarkdown @{ session = $token; submission = @{ title = 'Child'; folder = $id; markdown = 'Nested' } } -ExpectFailure
    $document = Invoke-CheckedTool GetDocument @{ session = $token; documentId = $id }
    Assert-LibraryCheck ($document.sheets.Count -eq 1 -and $document.attachments.Count -eq 1 -and -not $document.editing) 'Wrong imported structure.'
    $sheet = @{ session = $token; documentId = $id; sheetId = $document.sheets[0].sheetId }
    # The active fixture cannot be changed by the library writer, even with the right revision.
    $busy = Invoke-CheckedTool GetDocument @{ session = $token; documentId = $initial.items[0].documentId }
    $busyPage = @{ session = $token; documentId = $busy.documentId; sheetId = $busy.sheets[0].sheetId }
    $busyText = Invoke-CheckedTool ReadSheet $busyPage
    Assert-LibraryCheck $busy.editing 'The active editor was not recognized.'
    $refused = Invoke-CheckedTool PatchSheet ($busyPage + @{ revision = $busyText.revision; before = 'x'; after = 'Unwanted'; bApply = $true }) -ExpectFailure
    Assert-LibraryCheck ($refused.error -like '*edit or draft*') 'A busy sheet must be rejected before resolving a patch anchor.'
    $null = Invoke-CheckedTool UpdateSheet ($busyPage + @{ revision = $busyText.revision; markdown = 'Unwanted'; bApply = $true }) -ExpectFailure
    $current = Invoke-CheckedTool ReadSheet $sheet
    $expected = $sourceText.Replace('](Attachments/', '](../Attachments/')
    Assert-LibraryCheck ($current.complete -and $current.markdown -ceq $expected) 'UTF-8, code examples or attachment paths changed unexpectedly.'
    $part = Invoke-CheckedTool ReadSheet ($sheet + @{ limit = 6 })
    Assert-LibraryCheck (-not $part.complete -and $part.nextOffset -eq 6 -and -not $part.PSObject.Properties['revision']) 'Partial reads must not authorize an update.'
    $boundary = $current.markdown.IndexOf('🚧', [StringComparison]::Ordinal)
    $unicodePage = Invoke-CheckedTool ReadSheet ($sheet + @{ limit = $boundary + 1 })
    Assert-LibraryCheck ($unicodePage.nextOffset -eq $boundary) 'A page split a surrogate pair.'
    $next = Invoke-CheckedTool ReadSheet ($sheet + @{ offset = $unicodePage.nextOffset })
    Assert-LibraryCheck (($unicodePage.markdown + $next.markdown) -ceq $current.markdown) 'Incomplete text reconstruction.'
    $null = Invoke-CheckedTool ReadSheet ($sheet + @{ offset = $boundary + 1 }) -ExpectFailure
    $inspected = Invoke-CheckedTool InspectMarkdown @{ markdown = $current.markdown; bResolve = $true } References
    Assert-LibraryCheck ($inspected.total -eq $targets.Count) 'A code example was indexed or a real link was omitted.'
    # Anchor a destination edit without rebuilding a translated caption, optional title or surrounding HTML.
    $escapedLabel = 'Slot \[A\]'
    $quoted = '[' + $escapedLabel + '](<' + $targets[0] + '> "retain title")'
    $html = '<a href="' + $targets[0] + '">他の名前</a>'
    $inputLinks = '🚧 ' + $quoted + $newline + $html
    $ranges = Invoke-CheckedTool InspectMarkdown @{ markdown = $inputLinks } References
    Assert-LibraryCheck ($ranges.total -eq 2 -and $ranges.items[0].caption -ceq 'Slot [A]' -and $ranges.items[1].caption -ceq '他の名前') 'The visible reference captions are incorrect.'
    Assert-LibraryCheck ($quoted -cmatch '^\[Slot \\\[A\\\]\]\(<ueasset:[^>]+> "retain title"\)$') 'Bracket escaping or the title changed.'
    if ($hasRenderer) {
        $ordinary = (ConvertFrom-Markdown -InputObject $quoted).Html
        Assert-LibraryCheck ($ordinary.Contains('>Slot [A]</a>') -and $ordinary.Contains('title="retain title"')) 'An ordinary Markdown renderer lost a bracketed caption or title.'
    }
    foreach ($row in $ranges.items) {
        $isHtml = $row.syntax -ceq 'html'
        $exactLink = if ($isHtml) { $html } else { $quoted }
        $exactLabel = if ($isHtml) { '他の名前' } else { $escapedLabel }
        Assert-LibraryCheck ($inputLinks.Substring($row.start, $row.end - $row.start) -ceq $exactLink) 'Incorrect link bounds.'
        Assert-LibraryCheck ($inputLinks.Substring($row.labelStart, $row.labelEnd - $row.labelStart) -ceq $exactLabel) 'Incorrect caption bounds.'
        Assert-LibraryCheck ($inputLinks.Substring($row.targetStart, $row.targetEnd - $row.targetStart) -ceq $targets[0]) 'The target range includes delimiters or a title.'
        Assert-LibraryCheck ($row.owner -ceq '/Script/Engine.Actor' -and $row.kind -ceq 'property' -and $row.member -ceq $members.items[0].member -and
            $row.PSObject.Properties.Name -notcontains 'resolution') 'A syntax-only inspection should return identity without loading an owner.'
    }
    # Count all matches, resolve only returned rows and keep code examples out of the reference index.
    $outgoing = @{ session = $token; documentId = $id; limit = 1 }
    $first = Invoke-CheckedTool ListReferences ($outgoing + @{ bResolve = $true }) References
    Assert-LibraryCheck ($first.total -eq $targets.Count -and $first.items.Count -eq 1) 'The outgoing reference page size is wrong.'
    Assert-LibraryCheck ($first.items[0].resolution.ok -and $first.items[0].line -eq 4 -and $first.items[0].target -ceq $targets[0]) 'The first reference has the wrong link or line.'
    $last = Invoke-CheckedTool ListReferences ($outgoing + @{ offset = ($targets.Count - 1) }) References
    Assert-LibraryCheck ($last.items[0].target -ceq $targets[-1] -and $last.nextOffset -eq -1 -and $last.items[0].PSObject.Properties.Name -notcontains 'resolution') 'The last reference page or resolution default is wrong.'
    $beyond = Invoke-CheckedTool ListReferences ($outgoing + @{ offset = [int]::MaxValue }) References
    Assert-LibraryCheck ($beyond.total -eq $targets.Count -and $beyond.items.Count -eq 0 -and $beyond.nextOffset -eq -1) 'A large offset returned an invalid page.'
    $null = Invoke-CheckedTool ListReferences @{ session = $token; documentId = '' } References -ExpectFailure
    foreach ($row in $inspected.items) {
        Assert-LibraryCheck ($row.resolution.ok -and $row.target -cin $targets) 'Editor resolution disagrees with the inserted link.'
        $backlinks = Invoke-CheckedTool FindBacklinks @{ session = $token; target = $row.target; documentId = '' } References
        # A query for the owner covers its members. A member can only match that exact property or function.
        $expectedTargets = @($inspected.items | Where-Object {
            $_.target -ceq $row.target -or ($row.resolution.kind -eq 'object' -and $_.owner -ceq $row.owner)
        } | ForEach-Object { $_.target })
        Assert-LibraryCheck ($backlinks.total -eq $expectedTargets.Count -and $backlinks.items.Count -eq $expectedTargets.Count) 'The reverse lookup returned the wrong number of owner or member links.'
        foreach ($target in $expectedTargets) {
            $exact = @($backlinks.items | Where-Object { $_.target -ceq $target })
            Assert-LibraryCheck ($exact.Count -eq 1 -and $exact[0].documentId -ceq $id -and $exact[0].line -eq 4 -and
                !$exact[0].manual -and !$exact[0].draft) 'A live reference did not navigate back to its source on line four.'
        }
    }
    $matchesInText = Invoke-CheckedTool SearchText @{ session = $token; documentId = ''; query = '日本語の設計メモ' }
    Assert-LibraryCheck ($matchesInText.total -eq 1 -and $matchesInText.items[0].line -eq 1) 'Published source search failed.'
    # Raw source search intentionally includes code examples. It must keep one-based line numbers across blank lines.
    $search = @{ session = $token; documentId = $id; query = 'ueasset:'; limit = 1 }
    $pageOne = Invoke-CheckedTool SearchText $search
    $pageTwo = Invoke-CheckedTool SearchText ($search + @{ offset = $pageOne.nextOffset })
    Assert-LibraryCheck ($pageOne.total -eq 2 -and $pageOne.items[0].line -eq 4 -and $pageOne.nextOffset -eq 1) 'The first text page is incomplete.'
    Assert-LibraryCheck ($pageTwo.total -eq 2 -and $pageTwo.items[0].line -eq 9 -and $pageTwo.nextOffset -eq -1) 'Search lost a match after blank lines.'
    $issues = Invoke-CheckedTool ValidateLinks @{ session = $token; documentId = $id }
    Assert-LibraryCheck ($issues.total -eq 0) 'The imported test document contains broken links.'
    $export = Invoke-CheckedTool ExportMarkdown @{ session = $token; documentId = $id }
    Assert-LibraryCheck ($export.markdown.Contains($sourceText) -and $export.attachments.Count -eq 1) 'Markdown export lost a target or an attachment.'

    # Inspect the known fixture without counting the example fenced in tildes as a live link.
    $prose = [regex]::Replace($export.markdown, '(?ms)^~~~[^\r\n]*\r?\n.*?^~~~[ \t]*\r?$', '')
    $portable = [regex]::Matches($prose, '\[((?:\\.|[^\]\\\r\n])+)\]\((ueasset:[^()\s]+)\)')
    Assert-LibraryCheck ($portable.Count -eq $targets.Count) 'A link was lost or a code example became an active link.'
    foreach ($target in $targets) {
        Assert-LibraryCheck (@($portable | Where-Object { $_.Groups[2].Value -ceq $target }).Count -eq 1) 'A destination changed.'
    }
    $humanLabels = @()
    if ($hasRenderer) {
        # Parse the exported file with PowerShell's independent Markdown renderer. No browser or URL is opened.
        $htmlExport = (ConvertFrom-Markdown -InputObject $export.markdown).Html
        $humanLabels = @([regex]::Matches($htmlExport, '<a href="ueasset:[^"]+"[^>]*>(.*?)</a>') | ForEach-Object {
            [Net.WebUtility]::HtmlDecode([regex]::Replace($_.Groups[1].Value, '<[^>]*>', ''))
        })
        Assert-LibraryCheck ($humanLabels.Count -eq $targets.Count) 'A real link disappeared or a fenced example became active in standard Markdown.'
        foreach ($ref in $inspected.items) {
            Assert-LibraryCheck ($ref.caption -cin $humanLabels) 'An exported member caption is not readable outside Unreal.'
        }
    }

    # Preview must be a no-op. A second writer using the original revision must subsequently fail.
    $update = $sheet + @{ revision = $current.revision; markdown = ($expected + $newline + 'Updated safely') }
    $plan = Invoke-CheckedTool UpdateSheet $update
    Assert-LibraryCheck ($plan.changed -and -not $plan.applied) 'Update preview was not a dry run.'
    $before = Invoke-CheckedTool ReadSheet $sheet
    Assert-LibraryCheck ($before.revision -ceq $current.revision) 'Update preview changed the sheet.'
    $bad = $sheet + @{ revision = $current.revision; markdown = '[bad](ueasset:/Script/Engine.Actor#function/MissingFunction)'; bApply = $true }
    $null = Invoke-CheckedTool UpdateSheet $bad -ExpectFailure
    $saved = Invoke-CheckedTool UpdateSheet ($update + @{ bApply = $true })
    Assert-LibraryCheck $saved.applied 'An authorized update did not publish.'
    $null = Invoke-CheckedTool UpdateSheet ($update + @{ bApply = $true }) -ExpectFailure
    $latest = Invoke-CheckedTool ReadSheet $sheet
    Assert-LibraryCheck ($latest.markdown -ceq $update.markdown -and $latest.revision -cne $current.revision) 'A stale edit changed the published text.'
    $null = Invoke-CheckedTool ImportMarkdown @{ session = $token; submission = @{ title = 'Invalid'; folder = '../elsewhere'; markdown = 'test' } } -ExpectFailure
    $null = Invoke-CheckedTool ImportMarkdown @{ session = $token; submission = @{ title = 'Portable Example'; folder = 'Examples/External'; expectedId = $id; markdown = 'replay'; bApply = $true } } -ExpectFailure

    # A small, exact edit must leave the full surrounding source intact.
    $originalPhrase = 'Visible reference — café 🚧'
    $replacement = '操作 — café 🚧'
    $literal = $sheet + @{ revision = $latest.revision; before = $originalPhrase; after = $replacement }
    $patchPlan = Invoke-CheckedTool PatchSheet $literal
    Assert-LibraryCheck ($patchPlan.line -eq 3 -and $patchPlan.offset -eq $latest.markdown.IndexOf($originalPhrase, [StringComparison]::Ordinal)) 'The edit points to the wrong source location.'
    Assert-LibraryCheck ($patchPlan.changed -and -not $patchPlan.applied) 'A literal preview wrote to the sheet.'
    foreach ($needle in @('', 'visible reference', '~~~', 'not in the sheet')) {
        $null = Invoke-CheckedTool PatchSheet ($sheet + @{ revision = $latest.revision; before = $needle; after = 'Wrong'; bApply = $true }) -ExpectFailure
    }
    $null = Invoke-CheckedTool PatchSheet ($sheet + @{ revision = $latest.revision; before = $originalPhrase; after = $bad.markdown; bApply = $true }) -ExpectFailure
    $kept = Invoke-CheckedTool ReadSheet $sheet
    Assert-LibraryCheck ($kept.revision -ceq $latest.revision) 'A rejected edit changed the stored revision.'
    $patched = Invoke-CheckedTool PatchSheet ($literal + @{ bApply = $true })
    Assert-LibraryCheck ($patched.applied -and $patched.line -eq $patchPlan.line) 'The reviewed edit was not applied.'
    $null = Invoke-CheckedTool PatchSheet ($literal + @{ bApply = $true }) -ExpectFailure
    $latest = Invoke-CheckedTool ReadSheet $sheet
    Assert-LibraryCheck ($latest.markdown -ceq $kept.markdown.Replace($originalPhrase, $replacement)) 'Surrounding links, code or text changed.'
    $identical = Invoke-CheckedTool PatchSheet ($sheet + @{ revision = $latest.revision; before = $replacement; after = $replacement; bApply = $true })
    Assert-LibraryCheck (-not $identical.changed -and -not $identical.applied) 'An identical replacement should not cause a file write.'

    # A separate source exercises the same external file importer against an existing document.
    $appendOptions = @{ Path = $extraPath; Session = $token; AppendTo = $id; ExpectedProcessId = $client.EditorProcessId }
    $extraText = @('# Sheet from outside', '', $links[0], '![図](<Attachments/%E5%9B%B3%20%231.png?rev=2#crop> "Sheet caption")') -join $newline
    [IO.File]::WriteAllText($extraPath, $extraText, [Text.UTF8Encoding]::new($false))
    $proposal = & $importer @appendOptions
    Assert-LibraryCheck ($proposal.documentId -ceq $id -and $proposal.sheetId -ceq 'More' -and $proposal.attachments.Count -eq 1) 'Sheet preview selected the wrong destination.'
    Assert-LibraryCheck ($proposal.attachments[0] -ceq 'Attachments/図 #1.png') 'The encoded image was not mapped to its actual local name.'
    $unchanged = Invoke-CheckedTool GetDocument @{ session = $token; documentId = $id }
    Assert-LibraryCheck ($unchanged.sheets.Count -eq 1) 'Preview added a sheet.'

    # The test intentionally provides no image yet. A new dependency must cause rejection before any file lookup.
    [IO.File]::AppendAllText($extraPath, $newline + '![More](Attachments/Unreviewed.png)')
    $rejected = $false
    try { $null = & $importer @appendOptions -Apply -Plan $proposal -IncludeAttachments }
    catch { $rejected = $_.Exception.Message -like '*Markdown source or destination changed*' }
    Assert-LibraryCheck $rejected 'A changed Markdown file was accepted or an unreviewed image was read.'
    [IO.File]::WriteAllText($extraPath, $extraText, [Text.UTF8Encoding]::new($false))
    [IO.File]::WriteAllBytes($extraImagePath, $image)
    $appended = & $importer @appendOptions -Apply -Plan $proposal -IncludeAttachments
    Assert-LibraryCheck ($appended.applied -and $appended.documentId -ceq $id -and $appended.sheetId -ceq $proposal.sheetId) 'The reviewed new sheet was not added.'
    $newSheet = @{ session = $token; documentId = $id; sheetId = $appended.sheetId }
    $afterAppend = Invoke-CheckedTool GetDocument @{ session = $token; documentId = $id }
    $readAppend = Invoke-CheckedTool ReadSheet $newSheet
    $readOriginal = Invoke-CheckedTool ReadSheet $sheet
    Assert-LibraryCheck ($afterAppend.sheets.Count -eq 2 -and $afterAppend.attachments.Count -eq 2 -and $afterAppend.sheets[1].sheetId -ceq $appended.sheetId) 'A sheet or attachment was replaced.'
    Assert-LibraryCheck ($readOriginal.markdown -ceq $latest.markdown -and $readAppend.markdown -ceq $extraText.Replace('](<Attachments/', '](<../Attachments/')) 'A published sheet changed unexpectedly.'
    $validation = Invoke-CheckedTool ValidateLinks @{ session = $token; documentId = $id }
    Assert-LibraryCheck ($validation.total -eq 0) 'Additional sheet has invalid links.'
    $reverse = Invoke-CheckedTool FindBacklinks @{ session = $token; target = $targets[0]; documentId = $id; offset = 1; limit = 1 } References
    Assert-LibraryCheck ($reverse.total -eq 2 -and $reverse.items[0].sheetId -ceq $appended.sheetId -and $reverse.items[0].line -eq 3) 'Pagination dropped a backlink in another sheet.'
    $combined = Invoke-CheckedTool ExportMarkdown @{ session = $token; documentId = $id }
    Assert-LibraryCheck ($combined.markdown.Contains($extraText) -and $combined.attachments.Count -eq 2) 'Bundle export lost appended text or images.'

    # A replay must neither allocate a suffixed sheet nor overwrite the first image.
    $replay = @{ title = 'More'; expectedId = $appended.sheetId; markdown = $extraText; revision = $proposal.revision; bApply = $true }
    $null = Invoke-CheckedTool ImportSheet @{ session = $token; documentId = $id; submission = $replay } -ExpectFailure
    $null = Invoke-CheckedTool ImportSheet @{ session = $token; documentId = $busy.documentId; submission = @{ title = 'Safe'; markdown = 'Test' } } -ExpectFailure
    $null = Invoke-CheckedTool ImportSheet @{ session = $token; documentId = $id; submission = @{ title = 'Sheet'; markdown = '![Old](Attachments/%E5%9B%B3%20%231.png)' } } -ExpectFailure
    $stampText = '2026-03-14T06:42:30.1234567+09:00'
    $stamp = @{ title = 'Timestamp'; markdown = $stampText }
    $datePlan = Invoke-CheckedTool ImportSheet @{ session = $token; documentId = $id; submission = $stamp }
    $stamp.expectedId = $datePlan.sheetId
    $stamp.revision = $datePlan.revision
    $stamp.bApply = $true
    $null = Invoke-CheckedTool ImportSheet @{ session = $token; documentId = $id; submission = $stamp }
    $readStamp = Invoke-CheckedTool ReadSheet @{ session = $token; documentId = $id; sheetId = $datePlan.sheetId }
    Assert-LibraryCheck ($readStamp.markdown -is [string] -and $readStamp.markdown -ceq $stampText) 'A timestamp-like body changed type or precision.'
    # Drive picker completion in the real visual editor. No picker window or desktop input is required.
    $open = @{ op = 'openSheet'; target = $id; text = $appended.sheetId }
    $null = Invoke-CheckedTool Perform @{ session = $token; actions = @($open) } Verification -ExpectFailure
    $null = Invoke-CheckedTool Perform @{ session = $token; actions = @(
        @{ op = 'reference'; target = 'card'; text = '/Script/Engine.Actor#property/MissingField' }
    ) } Verification -ExpectFailure
    $card = Invoke-CheckedTool Perform @{ session = $token; actions = @(
        @{ op = 'reference'; target = 'card'; text = $targets[0] },
        @{ op = 'expect'; target = 'contains'; text = $targets[0] }
    ) } Verification
    Assert-LibraryCheck (-not $card.slashOpen -and $card.canUndo -and $card.markdown.Trim() -ceq $links[0]) 'The card left a slash query or lost its caption.'
    $null = Invoke-CheckedTool Perform @{ session = $token; actions = @(
        @{ op = 'undo' }, @{ op = 'expect'; target = 'exact'; text = '' },
        @{ op = 'redo' }, @{ op = 'expect'; target = 'contains'; text = $targets[0] },
        @{ op = 'save' }, @{ op = 'expect'; target = 'editing'; text = 'false' }
    ) } Verification
    $null = Invoke-CheckedTool Perform @{ session = $token; actions = @(
        @{ op = 'openSheet'; target = '../project'; text = 'Outside' }
    ) } Verification -ExpectFailure

    # Keep selected prose as the visible label, including on a heading, and verify the exact published identity.
    $selected = Invoke-CheckedTool Perform @{ session = $token; actions = @(
        $open, @{ op = 'expect'; target = 'documentId'; text = $id },
        @{ op = 'expect'; target = 'sheetId'; text = $appended.sheetId },
        @{ op = 'edit' },
        @{ op = 'reference'; target = 'inline'; text = $targets[-1]; index = 0; offset = 0; length = 5 }
    ) } Verification
    $linkedText = '[Sheet](' + $targets[-1] + ') from outside'
    Assert-LibraryCheck ($selected.editing -and $selected.markdown.Contains($linkedText)) 'The selected text was replaced with an auto-generated member name.'
    $savedFromCanvas = Invoke-CheckedTool Perform @{ session = $token; actions = @(
        @{ op = 'undo' }, @{ op = 'expect'; target = 'contains'; text = '# Sheet from outside' },
        @{ op = 'redo' }, @{ op = 'expect'; target = 'contains'; text = $linkedText },
        @{ op = 'save' }
    ) } Verification
    $final = Invoke-CheckedTool ReadSheet $newSheet
    Assert-LibraryCheck (-not $savedFromCanvas.editing -and $final.markdown.Contains($linkedText) -and -not $final.hasDraft) 'Visual editing failed to publish the linked heading.'
    $finalHits = Invoke-CheckedTool FindBacklinks @{ session = $token; documentId = $id; target = $targets[-1] } References
    $headingHits = @($finalHits.items | Where-Object { $_.sheetId -ceq $appended.sheetId -and $_.line -eq 1 })
    Assert-LibraryCheck ($headingHits.Count -eq 1 -and $headingHits[0].label -ceq 'Sheet') 'The heading link cannot be found by member and line.'

    # Link one table cell through the same callback as the inline link dialog.
    $tableText = @('| 項目 | 参照先 |', '| --- | --- |', '| 設備 | 対象 |', '| 位置 |  |') -join $newline
    $tableRequest = @{ title = 'Links'; markdown = $tableText }
    $tableArgs = @{ session = $token; documentId = $id; submission = $tableRequest }
    $tablePlan = Invoke-CheckedTool ImportSheet $tableArgs
    $tableRequest.expectedId = $tablePlan.sheetId
    $tableRequest.revision = $tablePlan.revision
    $tableRequest.bApply = $true
    $tableDoc = Invoke-CheckedTool ImportSheet $tableArgs
    $tableKey = @{ session = $token; documentId = $id; sheetId = $tableDoc.sheetId }
    $cellAction = @{ op = 'reference'; target = 'cell'; text = $targets[-1] }
    $null = Invoke-CheckedTool Perform @{ session = $token; actions = @(
        @{ op = 'openSheet'; target = $id; text = $tableDoc.sheetId },
        @{ op = 'edit' }, @{ op = 'range'; index = 0; target = 'A2:B2' }
    ) } Verification
    $null = Invoke-CheckedTool Perform @{ session = $token; actions = @($cellAction) } Verification -ExpectFailure
    $cellText = '[対象](' + $targets[-1] + ')'
    $tableResult = Invoke-CheckedTool Perform @{ session = $token; actions = @(
        @{ op = 'expect'; target = 'excludes'; text = $targets[-1] },
        @{ op = 'range'; index = 0; target = 'B2' }, $cellAction,
        @{ op = 'expect'; target = 'contains'; text = $cellText },
        @{ op = 'undo' }, @{ op = 'expect'; target = 'excludes'; text = $targets[-1] },
        @{ op = 'redo' }, @{ op = 'expect'; target = 'contains'; text = $cellText },
        @{ op = 'range'; index = 0; target = 'B3' },
        @{ op = 'reference'; target = 'cell'; text = $targets[0] },
        @{ op = 'expect'; target = 'contains'; text = $links[0] },
        @{ op = 'save' }
    ) } Verification
    $publishedGrid = Invoke-CheckedTool ReadSheet $tableKey
    Assert-LibraryCheck (-not $tableResult.editing -and $publishedGrid.markdown.Contains($cellText) -and $publishedGrid.markdown.Contains($links[0])) 'A table caption or auto-generated label was lost.'
    $grid = @($publishedGrid.markdown.Trim() -split '\r?\n')
    Assert-LibraryCheck ($grid.Count -eq 4 -and $grid[1] -match '^\s*\|\s*:?-+:?\s*\|\s*:?-+:?\s*\|\s*$' -and
        $grid[2].Contains($cellText) -and $grid[3].Contains($links[0])) 'The saved table lost its separator or a linked cell.'
    if ($hasRenderer) {
        $renderedGrid = (ConvertFrom-Markdown -InputObject $publishedGrid.markdown).Html
        Assert-LibraryCheck ($renderedGrid.Contains('<table>') -and $renderedGrid.Contains('>対象</a>')) 'The exported table should display its custom caption in standard Markdown.'
    }
    $tableBacklinks = Invoke-CheckedTool FindBacklinks @{ session = $token; documentId = $id; target = $targets[-1] } References
    $matchingCells = @($tableBacklinks.items | Where-Object { $_.sheetId -ceq $tableDoc.sheetId -and $_.line -eq 3 })
    Assert-LibraryCheck ($matchingCells.Count -eq 1 -and $matchingCells[0].label -ceq '対象') 'A persisted table member cannot be found by label and line.'
    Assert-LibraryCheck ([IO.File]::ReadAllText($path) -ceq $sourceText) 'The original file was modified.'
}
finally {
    # Clean up exact files created above. Never recursively delete a path discovered in a document.
    try {
        if ($owned) {
            [IO.File]::Delete($imagePath)
            [IO.File]::Delete($extraImagePath)
            [IO.File]::Delete($extraPath)
            [IO.File]::Delete($path)
            [IO.Directory]::Delete($attachmentDir, $false)
            [IO.Directory]::Delete($root, $false)
        }
    }
    finally {
        $null = Invoke-CheckedTool EndSession @{ session = $token } Verification
    }
}
$null = Invoke-CheckedTool ListDocuments @{ session = $token; query = '' } -ExpectFailure
[pscustomobject]@{
    passed = $true; requests = $client.Id - $firstRequest; checks = $stats.checks; assertions = $stats.assertions; references = $targets.Count
    portable = $portable.Count; renderer = $hasRenderer; rendered = $humanLabels.Count; released = $true
    connectMs = $connectMs; slowTaskWaits = $client.SlowTaskWaits - $priorWaits; seconds = [Math]::Round($clock.Elapsed.TotalSeconds, 2)
}
