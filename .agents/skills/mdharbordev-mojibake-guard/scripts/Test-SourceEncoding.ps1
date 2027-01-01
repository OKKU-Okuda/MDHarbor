#Requires -Version 5.1
<#
 @file Test-SourceEncoding.ps1
.SYNOPSIS
    Validate selected project text files as strict UTF-8 without printing source content.
.DESCRIPTION
    Accept literal files only. Reject redirected paths and binaries. A leading BOM is allowed.
    A diagnostic identifies its file and line without disclosing source text.
.EXAMPLE
    ./Test-SourceEncoding.ps1 -Path 'AGENTS.md','Plugins/MDHarbor/MDHarbor.uplugin'
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory, ValueFromPipeline, ValueFromPipelineByPropertyName)]
    [Alias('FullName')] [string[]] $Path,
    [switch] $WarningsAsErrors
)
begin {
    Set-StrictMode -Version Latest
    $ErrorActionPreference = 'Stop'
    $utf8 = [Text.UTF8Encoding]::new($false, $true)
    $root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../..')).TrimEnd('\', '/')
    $seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    $requests = [Collections.Generic.List[string]]::new()
    $failures = 0
    $warnings = 0
}
process {
    $requests.AddRange($Path)
}
end {
    # Windows PowerShell -File can skip process when stdin is redirected and empty.
    if (!$requests.Count -and $PSBoundParameters.ContainsKey('Path')) {
        $requests.AddRange($Path)
    }
    foreach ($candidate in $requests) {
        if (!$candidate -or $candidate -match '^[\\/]{2}|^[A-Za-z0-9_]+::') { throw 'Use project-local file paths.' }
        $full = [IO.Path]::GetFullPath([IO.Path]::Combine($ExecutionContext.SessionState.Path.CurrentFileSystemLocation.Path, $candidate))
        if (!$full.StartsWith($root + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) {
            throw 'The selected file is outside the project.'
        }
        $relative = $full.Substring($root.Length + 1).Replace('\', '/')
        if ($relative -match '(?:^|/)(?:\.git|Binaries|Content|DerivedDataCache|Intermediate|Saved|node_modules)/|:' -or
            $relative -notmatch '(?:\.(?:bat|cmd|cpp|cs|csv|h|hpp|ini|inl|json|md|po|ps1|psm1|toml|tsv|txt|uplugin|uproject|xml|yaml|yml)|(?:^|/)\.git(?:ignore|attributes))$') {
            throw "Expected a text source path: $relative"
        }
        if (!$seen.Add($relative)) { continue }
        $cursor = $root
        foreach ($part in $relative.Split('/')) {
            $cursor = Join-Path $cursor $part
            $item = Get-Item -LiteralPath $cursor -Force -ErrorAction Stop
            if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Redirection in $relative." }
        }
        if ($item -isnot [IO.FileInfo] -or $item.Length -gt 8MB) { throw "Choose a source file up to 8 MiB: $relative" }
        try {
            $source = $utf8.GetString([IO.File]::ReadAllBytes($full))
        } catch [Text.DecoderFallbackException] {
            [pscustomobject]@{File=$relative; Line=$null; Column=$null; Issue='Invalid UTF-8'; Severity='Error'}
            $failures++
            continue
        }
        if ($source.Length -and $source[0] -eq [char]0xfeff) { $source = $source.Substring(1) }
        $lineNumber = 0
        foreach ($line in $source.Split([char]10)) {
            $lineNumber++
            $bad = [regex]::Match($line, '[\x00\uFEFF\uFFFD]')
            if ($bad.Success) {
                $code = 'U+{0:X4}' -f [int][char]$bad.Value
                [pscustomobject]@{File=$relative; Line=$lineNumber; Column=$bad.Index + 1; Issue=$code; Severity='Error'}
                $failures++
            }
            # These patterns merit review. They are insufficient grounds for an automatic repair.
            $suspicious = [regex]::Match($line, '[\u3040-\u30ff\u3400-\u9fff]\?{2,}|[\u7E3A\u7E67\u7E5D\u8B41][\uFF61-\uFF9F]')
            if ($suspicious.Success) {
                [pscustomobject]@{File=$relative; Line=$lineNumber; Column=$suspicious.Index + 1; Issue='Check Japanese text'; Severity='Warning'}
                $warnings++
            }
        }
    }
    if (!$seen.Count) { throw 'No source files were checked.' }
    [pscustomobject]@{Files=$seen.Count; Errors=$failures; Warnings=$warnings}
    if ($failures -or ($WarningsAsErrors -and $warnings)) { throw 'Review the reported file locations.' }
}
