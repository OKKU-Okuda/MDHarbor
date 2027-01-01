#Requires -Version 5.1
<#
 @file Test-MDHarborDepotResult.ps1
.SYNOPSIS
    Verify a complete UE recovery and the exact two sync commands from one stopped test server.
.DESCRIPTION
    Pure log checker. Accepts line sequences so the runner can exercise failure paths in memory.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [ValidatePattern('^[A-F0-9]{32}$')] [string] $FixtureId,
    [Parameter(Mandatory)] [string] $EnglishSheet,
    [Parameter(Mandatory)] [Collections.IEnumerable] $EditorLines,
    [Parameter(Mandatory)] [Collections.IEnumerable] $ServerLines
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

# A previous DLL can exercise sync without ever reaching the new failure and recovery assertions.
$stage = 0
foreach ($line in $EditorLines) {
    if ($line -match '(?:Log[A-Za-z0-9_]+|SourceControl): Error:|Fatal error:|Assertion failed:|Ensure condition failed:|Result=\{Fail') {
        throw 'UE reported an error in the Perforce fixture.'
    }
    if ($line -cmatch 'LogAutomationController:.*Test Started\.') {
        if ($stage -ne 0 -or $line -cnotmatch 'Path=\{MDHarborPerforce\.OpenSheet\}\s*$') {
            throw 'Unexpected Perforce test start.'
        }
        $stage = 1
    } elseif ($line -cmatch 'LogMDHarborTests: Display: MDHarbor Perforce recovery passed (.*)$') {
        if ($stage -ne 1 -or $Matches[1].Trim() -cne $FixtureId) {
            throw 'Unexpected Perforce recovery receipt.'
        }
        $stage = 2
    } elseif ($line -cmatch 'LogAutomationController:.*Test Completed\.') {
        if ($stage -ne 2 -or $line -cnotmatch 'Result=\{Success\}.*Path=\{MDHarborPerforce\.OpenSheet\}\s*$') {
            throw 'Missing Perforce recovery receipt or unsuccessful completion. Rebuild the editor tests.'
        }
        $stage = 3
    } elseif ($line -cmatch 'LogAutomationCommandLine:.*Automation Test Queue Empty') {
        if ($stage -ne 3 -or $line -cnotmatch 'Automation Test Queue Empty 1 tests performed\.\s*$') {
            throw 'Unexpected Perforce test queue.'
        }
        $stage = 4
    }
}
if ($stage -ne 4) { throw "Incomplete Perforce test after stage $stage." }

$identity = [regex]::Escape("mdh_$FixtureId@mdh_read_$FixtureId 127.0.0.1 ")
$initial = "\s$identity\[p4/[^\]]+\] 'user-sync //depot/fixture/\.\.\.#1'\s*$"
$argument = [regex]::Escape($EnglishSheet.Replace('\', '/') + '#2')
$update = "\s$identity\[UE/[^\]]+\] 'user-sync " + '(?:' + $argument + '|"' + $argument + '")' + "'\s*$"
$count = 0
foreach ($line in $ServerLines) {
    if ($line -notmatch "'user-(?:sync|flush|update)(?:\s|')") { continue }
    # Match the filespec exactly. Extra flags, path lists and unpinned revisions fail.
    if (($count -eq 0 -and $line -cmatch $initial) -or ($count -eq 1 -and $line -imatch $update)) {
        $count++
        continue
    }
    throw 'Unexpected Perforce sync request.'
}
if ($count -ne 2) { throw 'Could not verify both sync requests.' }
[pscustomobject]@{ RecoveryVerified = $true; SyncRequests = $count }
