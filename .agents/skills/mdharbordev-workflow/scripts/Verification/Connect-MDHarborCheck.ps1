#requires -Version 5.1
<#
.SYNOPSIS
    Connect for a standalone check or revalidate the live suite's local client before reusing it.
#>
[CmdletBinding()]
param(
    [int] $ExpectedProcessId,
    [hashtable] $SharedClient,
    [ValidateRange(0,180)] [int] $SlowTaskTimeoutSeconds = 45
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ($null -eq $SharedClient) {
    # Standalone checks must establish the same PID, absolute .uproject and library scope as the live suite.
    $project = Join-Path $PSScriptRoot '../../../../../MDHarborSample.uproject'
    return Connect-MDHarborProject -ProjectFile $project -ExpectedProcessId $ExpectedProcessId -SlowTaskTimeoutSeconds $SlowTaskTimeoutSeconds
}

# The live suite verified the full project argument and library once. Keep the PID pinned between checks.
$owners = @(Get-MDHarborListenerOwner)
if ($ExpectedProcessId -le 0 -or $owners.Count -ne 1 -or $owners[0] -ne $ExpectedProcessId -or
    $SharedClient.EditorProcessId -ne $ExpectedProcessId -or $SharedClient.ProjectName -cne 'MDHarborSample' -or
    $SharedClient.SlowTaskTimeoutSeconds -ne $SlowTaskTimeoutSeconds) {
    throw 'The verified MCP endpoint or request policy has changed.'
}
return $SharedClient
