#Requires -Version 5.1
<#
 @file Remove-MDHarborReviewArtifacts.ps1
.SYNOPSIS
    List expired disposable MDHarbor review work copies and optionally remove them.
.PARAMETER Apply
    Remove eligible copies from this checkout. The default reports candidates.
.PARAMETER OlderThanDays
    Minimum age since recorded completion, in days. The default is seven days.
.PARAMETER IncludeLegacy
    Identify older editor captures by fixture and successful automation evidence.
    Older copies lack a completion inventory and are reported for manual review.
#>
[CmdletBinding(SupportsShouldProcess)]
param(
    [switch] $Apply,
    [ValidateRange(0, 36500)] [int] $OlderThanDays = 7,
    [switch] $IncludeLegacy
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../..')).TrimEnd('\')
. (Join-Path $PSScriptRoot 'ReviewArtifactStorage.ps1')
$before = [datetime]::UtcNow.AddDays(-$OlderThanDays)
$shouldRemove = {
    param([string] $Path)
    $PSCmdlet.ShouldProcess($Path, 'Remove expired review copy')
}
foreach ($run in Get-ReviewArtifactDirectories $root) {
    if ($run.Attributes -band [IO.FileAttributes]::ReparsePoint) {
        [pscustomobject]@{
            FixtureId = $run.Name.Substring(7); RunDirectory = $run.FullName; State = 'Unknown';
            Action = 'Skipped'; Reason = 'Redirected review directory'; CompletedUtc = $null
        }
        continue
    }
    $hasLock = Test-Path -LiteralPath (Join-Path $run.FullName '.mdharbor-review.lock')
    $hasManifest = Test-Path -LiteralPath (Join-Path $run.FullName '.mdharbor-review-artifacts.json')
    if ($hasLock -or $hasManifest) {
        Invoke-ReviewArtifactCleanup $root $run.FullName -BeforeUtc $before -Apply:$Apply -ShouldRemove $shouldRemove
    } elseif ($IncludeLegacy) {
        Get-LegacyReviewArtifact $root $run.FullName
    }
}
