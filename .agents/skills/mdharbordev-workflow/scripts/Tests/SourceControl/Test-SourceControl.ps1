#Requires -Version 5.1
<#
 @file Test-SourceControl.ps1
.SYNOPSIS
    Exercise lossless metadata migration in a disposable library. The editor tests cover ignore rules.
.DESCRIPTION
    No running editor, repository server, version control CLI or project files are needed.
#>
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$tools = Join-Path $PSScriptRoot '../../../../mdharbor-references/scripts'
$format = Join-Path $tools 'Format-MDHarborJson.ps1'
Import-Module (Join-Path $tools 'MDHarbor.SourceControl.psm1') -Force

$utf8 = [Text.UTF8Encoding]::new($false, $true)
$temp = [IO.DirectoryInfo]::new([IO.Path]::GetTempPath())
$name = 'MDHarbor-SCM-' + [guid]::NewGuid().ToString('N')
$run = [IO.DirectoryInfo]::new([IO.Path]::Combine($temp.FullName, $name))
if ($run.Exists) { throw 'A fresh test folder is required.' }
$library = [IO.Path]::Combine($run.FullName, 'Sample (one)', 'MDHarborDocs')
$stats = @{ count = 0 }

<#
 @brief Fail at the exact regression and count each check once.
#>
function Assert-HubCheck([bool] $Result, [string] $Message) {
    if (!$Result) { throw $Message }
    ++$stats.count
}

<#
 @brief Test a specific rejection without masking unrelated runtime errors.
#>
function Assert-HubFailure([scriptblock] $Action, [string] $Pattern) {
    $reason = ''
    try { $null = & $Action } catch { $reason = $_.Exception.Message }
    Assert-HubCheck ($reason -match $Pattern) "Expected rejection matching $Pattern."
}

<#
 @brief Create only explicitly named fixture paths in this run.
#>
function Write-HubFixture([string] $Relative, [string] $Body, [switch] $Bom) {
    $path = [IO.Path]::GetFullPath([IO.Path]::Combine($library, $Relative))
    if (!$path.StartsWith($library + [IO.Path]::DirectorySeparatorChar, [StringComparison]::Ordinal)) {
        throw 'Fixture path escaped the library.'
    }
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path))
    [IO.File]::WriteAllText($path, $Body, [Text.UTF8Encoding]::new($Bom.IsPresent, $true))
}

try {
    $compact = '{"id":"A/B","tags":["東京",true,{},[],null],"large":123456789012345678901,"body":"a  b\": {\\} [ ],\n\u0041","extension":1.20e-6,"extension":2}'
    $manifest = [IO.Path]::Combine($library, 'A/B/spec.json')
    $original = @'
{
  "id": "A/B",
  "tags": [
    "東京",
    true,
    {},
    [],
    null
  ],
  "large": 123456789012345678901,
  "body": "a  b\": {\\} [ ],\n\u0041",
  "extension": 1.20e-6,
  "extension": 2
}
'@
    Write-HubFixture 'A/B/spec.json' $compact -Bom
    Write-HubFixture 'A/.mdharbor_folder.json' '{"name":"A", "order":3}'
    Write-HubFixture '.mdharbor_templates/Specs/Doc.json' '{"title":"Template","sheets":[]}'
    Write-HubFixture '.mdharbor_templates/Sheets/Default.json' '{"title":"Sheet","sheets":[]}'
    $excluded = @('A/B/Sheets/spec.json', 'A/B/Attachments/spec.json', '.mdharbor_drafts/Local/spec.json',
        '.mdharbor_cache/spec.json', 'A/B/Sheets/Note.md', 'A/Other.json', '.other/spec.json')
    foreach ($path in $excluded) { Write-HubFixture $path 'Keep this exact text.' }
    $preview = @(& $format -Root $library)
    Assert-HubCheck ($preview.Count -eq 4 -and !@($preview | Where-Object Status -ne Preview).Count) 'Preview selected the wrong files.'
    Assert-HubCheck ([IO.File]::ReadAllText($manifest) -ceq $compact) 'Preview changed the manifest.'

    # Even a late failure must prevent any earlier file from being reformatted.
    Write-HubFixture 'Z/spec.json' '{"id":"Incomplete"'
    Assert-HubFailure { & $format -Root $library -Apply } 'Invalid MDHarbor JSON'
    Assert-HubCheck ([IO.File]::ReadAllText($manifest) -ceq $compact) 'An incomplete plan wrote an earlier file.'
    Write-HubFixture 'Z/spec.json' '{"id":"Z","title":"B"}'
    $result = @(& $format -Root $library -Apply)
    Assert-HubCheck (@($result | Where-Object Status -eq Formatted).Count -eq 5) 'Unexpected number of rewritten files.'
    $formatted = Read-HubLocalText $manifest
    Assert-HubCheck $formatted.Bom 'UTF-8 BOM changed.'
    Assert-HubCheck ($formatted.Text -ceq ($original.Replace("`r`n", "`n") + "`n")) 'Tokens, escapes or indentation changed.'
    Assert-HubCheck (!(Read-HubLocalText (Join-Path $library 'Z/spec.json')).Bom) 'An unnecessary BOM was added.'
    foreach ($path in $excluded) {
        Assert-HubCheck ([IO.File]::ReadAllText((Join-Path $library $path)) -ceq 'Keep this exact text.') 'An unrelated file changed.'
    }
    Assert-HubCheck (!@(& $format -Root $library -Apply | Where-Object Status -ne Unchanged).Count) 'Second reformat was not idempotent.'
    Write-HubFixture 'A/B/spec.json' '{"id":"A/B","changed":true}'
    Assert-HubFailure { Write-HubReviewedText $manifest 'stale' $formatted } 'changed during review'
    Assert-HubCheck ([IO.File]::ReadAllText($manifest) -ceq '{"id":"A/B","changed":true}') 'Lost a concurrent edit.'
    Assert-HubCheck (!@(Get-ChildItem -LiteralPath $library -Recurse -File -Force -Filter '*.writing').Count) 'Staged files remain.'

    # An invalid value or trailing token anywhere must prevent all writes, including earlier valid files.
    $invalid = @('{"id":"Z",}', '{"id":"Z"} {}', '{"id":"Z", "a":nullfalse}', '{"id":1}', '[]', '{}',
        '{"id":"Z", "n":1e}', '{"id":"Z","n":00}', '{"id":"Z","n":+0}', '{"id":"Z"[1]}', '{"id":""0}',
        '{"id":"Z","items":[1,]}', '{"id":"Z","items":[,2]}', '{"id":"Z","items":[{}]}!', '{"id":"Z"}/*bad*/',
        '{"id":"bad\escape"}', '{"id":"\u20XX"}', '{"id":"Z","n":NaN}', '{"id":"Z","a":{]}', '{"id":"Z","nested":[}',
        '{"nested":{"id":"Z"}}', '{"ID":"Z"}', '{"id":"Z","nested":[{"field":true}{"field":false}]}')
    $invalid += '{"id":"Z","n":' + ('[' * 64) + (']' * 64) + '}'
    $invalid += '{"id":"line' + [char]10 + 'break"}'
    foreach ($case in $invalid) {
        Write-HubFixture 'Z/spec.json' $case
        Assert-HubFailure { & $format -Root $library -Apply } 'Invalid MDHarbor JSON'
    }
    Assert-HubCheck ([IO.File]::ReadAllText($manifest) -ceq '{"id":"A/B","changed":true}') 'Malformed input allowed a partial write.'
    Write-HubFixture 'Z/spec.json' '{"\u0069d":"Z","nested":[[[],{}],[false,null,"\/",{"k":-1.0E+20}]]}'
    $result = @(& $format -Root $library -Apply)
    Assert-HubCheck (@($result | Where-Object Status -eq Formatted).Count -eq 2) 'Valid nesting or an escaped identifier was rejected.'
    $updated = [IO.File]::ReadAllText([IO.Path]::Combine($library, 'Z/spec.json'))
    Assert-HubCheck ($updated.Contains('"\u0069d": "Z"') -and $updated.Contains('-1.0E+20') -and $updated.Contains('"\/"')) 'Reformatted an escaped key, a number or a slash.'
    [pscustomobject]@{ passed = $true; checks = $stats.count; network = $false }
} finally {
    # Validate the exact generated path before disposing of the fixture tree.
    if ($run.Exists -or [IO.Directory]::Exists($run.FullName)) {
        $current = Get-Item -LiteralPath $run.FullName -Force
        if ($current.Name -cne $name -or $current.Parent.FullName.TrimEnd('\', '/') -cne $temp.FullName.TrimEnd('\', '/') -or
            $current.Attributes -band [IO.FileAttributes]::ReparsePoint -or
            @(Get-ChildItem -LiteralPath $current.FullName -Attributes ReparsePoint -Recurse -Force).Count) {
            throw 'Unexpected test directory. The fixture has been left untouched.'
        }
        Remove-Item -LiteralPath $current.FullName -Recurse -Force
    }
}
