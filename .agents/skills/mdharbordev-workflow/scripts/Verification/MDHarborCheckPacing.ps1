#Requires -Version 5.1
<#
 @file MDHarborCheckPacing.ps1
 Support short runs of verification calls between isolated workspaces on a background editor.
 No timer thread, project access or editor preference changes. Dot-source from a verified client.
#>

<#
 @brief Create an independent run ID. A run is never a document or workspace session.
#>
function New-MDHarborCheckPacing {
    param([Parameter(Mandatory)] [hashtable] $Client, [switch] $StandardPacing)

    return @{
        Client = $Client
        RunId = [guid]::NewGuid().ToString('N')
        Timer = [Diagnostics.Stopwatch]::new()
        Available = !$StandardPacing
        Requested = $false
        Calls = 0
        Requests = 0
        Confirmed = 0
    }
}

<#
 @brief Request two seconds of responsive editor ticks, renewing only at an active check boundary.
 The editor can refuse this optional write, for example on a read-only connection.
 Never retry an ambiguous operation, or send the contents of its diagnostic to the console.
#>
function Update-MDHarborCheckPacing {
    param([hashtable] $Pacing)

    if (!$Pacing -or !$Pacing.Available -or ($Pacing.Requested -and $Pacing.Timer.ElapsedMilliseconds -lt 1000)) {
        return
    }

    # Measure from dispatch so transport delays do not extend the editor's deadline.
    $Pacing.Timer.Restart()
    $before = $Pacing.Client.Id
    $renewal = $Pacing.Requested
    $Pacing.Requested = $true
    $Pacing.Calls++
    try {
        $reply = Invoke-MDHarborTool -Client $Pacing.Client -Toolset Verification -Name SetVerificationPacing -Arguments @{
            runId = $Pacing.RunId; bEnable = $true
        }
        if ($reply.ok -isnot [bool]) { throw 'Unexpected pacing result.' }
        if (!$reply.ok) {
            # A different owner may have taken over after a pause.
            $Pacing.Requested = $false
            throw 'Pacing refused.'
        }
        if ($reply.enabled -isnot [bool] -or !$reply.enabled) { throw 'Pacing was not enabled.' }
        $Pacing.Confirmed++
    }
    catch {
        $Pacing.Available = $false
        if ($Pacing.Client.Id -eq $before -and !$renewal) { $Pacing.Requested = $false }
        Write-Warning 'Responsive ticks are unavailable. Continuing all checks at standard editor speed.' -WarningAction Continue
    }
    finally {
        # An unavailable tool can fail before dispatch. A slow-task refusal can add another RPC.
        $Pacing.Requests += $Pacing.Client.Id - $before
    }
}

<#
 @brief Release only this run, including after a lost acknowledgement. Preserve any original test failure.
 A client that disconnects or stalls cannot keep background throttling disabled beyond two seconds.
#>
function Stop-MDHarborCheckPacing {
    param([hashtable] $Pacing)

    if (!$Pacing) { return }
    $Pacing.Available = $false
    if (!$Pacing.Requested) { return }

    $Pacing.Requested = $false
    $before = $Pacing.Client.Id
    $Pacing.Calls++
    try {
        $reply = Invoke-MDHarborTool -Client $Pacing.Client -Toolset Verification -Name SetVerificationPacing -Arguments @{
            runId = $Pacing.RunId; bEnable = $false
        }
        # A late release is still rejected. Only the explicit no-owner reply confirms safe expiry.
        if ($reply.ok -is [bool] -and !$reply.ok -and $reply.inactive -is [bool] -and $reply.inactive -and
            $reply.error -is [string] -and ![string]::IsNullOrWhiteSpace($reply.error)) {
            return
        }
        if ($reply.ok -isnot [bool] -or !$reply.ok -or $reply.enabled -isnot [bool] -or $reply.enabled) {
            throw 'Pacing release was not confirmed.'
        }
    }
    catch {
        Write-Warning 'Could not confirm release of responsive ticks. The editor expires an idle request after two seconds.' -WarningAction Continue
    }
    finally {
        $Pacing.Requests += $Pacing.Client.Id - $before
    }
}
