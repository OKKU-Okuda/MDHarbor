#requires -Version 5.1
<#
.SYNOPSIS
    Verify Skyloom's saved sheets and game references via the local UE 5.9 MCP server.
.DESCRIPTION
    Checks the process, project name and toolsets before reading any document. No desktop
    input. The optional -Open selects the first English or Japanese sheet in the sample.
.PARAMETER StandardPacing
    Skip the optional tick request for a read-only connection or a timing comparison.
.EXAMPLE
    .\.agents\skills\mdharbordev-workflow\scripts\Test-SkyloomLinks.ps1 -Open ja
#>
[CmdletBinding()]
param(
    [ValidateSet('en','ja')] [string] $Open,
    [ValidateRange(0,2147483647)] [int] $ExpectedProcessId = 0,
    [switch] $StandardPacing
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$clock = [Diagnostics.Stopwatch]::StartNew()
. (Join-Path $PSScriptRoot 'Verification/MDHarborCheckPacing.ps1')
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../..'))
$project = Join-Path $root 'MDHarborSample.uproject'
$module = Join-Path $root 'Plugins\MDHarbor\.agents\skills\mdharbor-mcp\scripts\MDHarbor.Mcp.psm1'
Import-Module $module -Force

# The reusable project connector checks the full process argument, PID, toolsets and library identity.
$client = Connect-MDHarborProject -ProjectFile $project -ExpectedProcessId $ExpectedProcessId
if ($client.ProjectName -cne 'MDHarborSample') { throw 'Unexpected Unreal project.' }
$connectMs = $clock.ElapsedMilliseconds
$firstRequest = $client.Id
$pacing = New-MDHarborCheckPacing -Client $client -StandardPacing:$StandardPacing

<#
 @brief Decode the plugin return envelope. Never output the editor document or draft text.
#>
function Read-SkyloomResult([string] $Name, [hashtable] $Fields, [string] $Set = 'Library') {
    Update-MDHarborCheckPacing -Pacing $pacing
    $data = Invoke-MDHarborTool -Client $client -Toolset $Set -Name $Name -Arguments $Fields
    if (!$data.ok) { throw "The sample check could not complete $Name." }
    return $data
}

try {
    $doc = @{ session = 'project'; documentId = 'Skyloom' }
    $sheetCount = 0
    $exportCount = 0
    $attachmentCount = 0
    foreach ($document in 'Skyloom', 'SkyloomEngineering', 'Workshop') {
        $doc.documentId = $document
        $metadata = Read-SkyloomResult 'GetDocument' $doc
        $minimum = if ($document -eq 'Workshop') { 4 } else { 24 }
        $media = @{Skyloom=8; SkyloomEngineering=0; Workshop=1}
        if ($metadata.sheets.Count -lt $minimum -or $metadata.attachments.Count -lt $media[$document]) {
            throw "The sample document $document is incomplete."
        }
        # Reassemble the saved Markdown in memory only. Each sheet title must occur in the original order.
        $export = Get-MDHarborExport -Client $client -DocumentId $document -Session 'project'
        $text = $export.markdown.Replace([string][char]13, '')
        $position = 0
        foreach ($row in $metadata.sheets) {
            $heading = "---`n`n# $($row.title)`n`n"
            $index = $text.IndexOf($heading, $position, [StringComparison]::Ordinal)
            if ($index -lt 0) { throw "Missing or reordered sheet in the $document export." }
            $position = $index + $heading.Length
        }
        foreach ($file in $export.attachments) {
            if ($file -cnotin $metadata.attachments) { throw "Undeclared media in the $document export." }
        }
        if ($export.attachments.Count -lt $media[$document]) { throw "Missing media in the $document export." }
        $exportCount++
        $attachmentCount += $export.attachments.Count
        $sheetIds = @($metadata.sheets | ForEach-Object { $_.sheetId })
        $sheetCount += $sheetIds.Count
        foreach ($key in $sheetIds) {
            if ($key -cnotmatch '^(.+)-(ja|en)$') { throw "Missing document language for $key." }
            $pair = $Matches[1] + $(if ($Matches[2] -ceq 'en') { '-ja' } else { '-en' })
            if ($pair -cnotin $sheetIds) { throw "Missing language counterpart for $key." }
        }
        if ($document -eq 'Skyloom') {
            foreach ($base in 'play-en','play-ja','parts-en','parts-ja','hud-en','hud-ja') {
                if ($base -cnotin $sheetIds) { throw "Missing core sheet $base." }
            }
        }
        foreach ($id in $sheetIds) {
            $page = Read-SkyloomResult 'ReadSheet' ($doc + @{ sheetId = $id; limit = 65536 })
            if (!$page.complete -or [string]::IsNullOrWhiteSpace($page.markdown) -or $page.markdown.Contains([char]0xFFFD)) {
                throw "Missing or damaged published content in $id."
            }
        }
    }
    foreach ($id in @('Workshop','Skyloom','SkyloomEngineering')) {
        $issues = Read-SkyloomResult 'ValidateLinks' @{ session = 'project'; documentId = $id }
        if ($issues.total -ne 0) { throw "$id contains broken links." }
    }

    # Resolve every published reference in bounded pages. Count the targets and owner paths separately.
    $offset = 0
    $count = 0
    $owners = @{}
    $targets = @{}
    foreach ($document in 'Skyloom', 'SkyloomEngineering', 'Workshop') {
        $doc.documentId = $document
        $offset = 0
        $startCount = $count
        do {
            $page = Read-SkyloomResult 'ListReferences' ($doc + @{ bResolve = $true; offset = $offset; limit = 25 }) 'References'
            foreach ($row in $page.items) {
                if (!$row.resolution.ok -or $row.resolution.target -cne $row.target) { throw 'A game reference no longer resolves.' }
                $owners[$row.owner] = $true
                $targets[$row.target] = $true
                $count++
            }
            if ($page.nextOffset -ge 0 -and $page.nextOffset -le $offset) { throw 'Reference page did not advance.' }
            $offset = $page.nextOffset
        } while ($offset -ge 0)
        if (($count - $startCount) -ne $page.total) { throw "Incomplete reference scan in $document." }
    }
    $doc.documentId = 'Skyloom'
    if ($count -lt 476 -or $targets.Count -lt 142 -or $owners.Count -lt 65) { throw 'Missing sample references.' }

    # Check the actual reflected member picker against the same Blueprint used by the map.
    $courier = '/Game/Skyloom/Blueprints/BP_Courier.BP_Courier'
    $picker = Read-SkyloomResult 'FindOwners' @{ query = $courier; bAssets = $true; bNative = $false; limit = 8 } 'References'
    if ($courier -cnotin @($picker.items | ForEach-Object { $_.owner })) { throw 'Courier owner was not found.' }
    $fields = Read-SkyloomResult 'ListMembers' @{ owner = $courier; kind = 'function'; query = 'Pulse'; limit = 25 } 'References'
    if ('Pulse' -cnotin @($fields.items | ForEach-Object { $_.member })) { throw 'Courier pulse is missing.' }

    # Verify navigation from an asset, a data property, a native return pin and a Widget Blueprint pin.
    $examples = @(
        "ueasset:$courier", "ueasset:$courier#function/Pulse",
        'ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/OnSignalChanged/parameter/bActive',
        'ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/PulseRadius',
        'ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#function/UpdateRun/parameter/View',
        'ueasset:/Script/MDHarborSample.RelayRunner#function/GetRunView/parameter/ReturnValue'
    )
    foreach ($path in $examples) {
        $found = Read-SkyloomResult 'ResolveReference' @{ target = $path } 'References'
        if (!$targets.ContainsKey($found.target)) { throw 'An example disappeared from the published document.' }
        $back = Read-SkyloomResult 'FindBacklinks' ($doc + @{ target = $path; limit = 50 }) 'References'
        $languages = @($back.items | ForEach-Object { $_.sheetId })
        if (!($languages -cmatch '-ja$') -or !($languages -cmatch '-en$')) {
            throw 'An example no longer leads back to both language versions.'
        }
    }
    if ($Open) { [void](Read-SkyloomResult 'OpenSheet' ($doc + @{ sheetId = "play-$Open" })) }
}
finally {
    Stop-MDHarborCheckPacing -Pacing $pacing
}

[pscustomobject]@{
    passed = $true
    totalMs = $clock.ElapsedMilliseconds
    connectMs = $connectMs
    requests = $client.Id - $firstRequest - $pacing.Requests
    pacingCalls = $pacing.Calls
    pacingRequests = $pacing.Requests
    pacingConfirmed = $pacing.Confirmed
    slowTaskWaits = $client.SlowTaskWaits
    project = $client.ProjectName
    editorProcessId = $client.EditorProcessId
    sheets = $sheetCount
    exports = $exportCount
    exportedMedia = $attachmentCount
    references = $count
    uniqueTargets = $targets.Count
    owners = $owners.Count
    backlinkChecks = $examples.Count
    brokenLinks = 0
}
