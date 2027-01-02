#Requires -Version 5.1
<#
 @file SkillCopies.ps1
 @brief Validate the packaged skill catalog and read its reviewed UTF-8 payloads.
#>
<#
 @brief Normalize CRLF only. A leading BOM remains part of the digest.
#>
function Read-ReviewedPayload([string] $Base, [string] $Relative) {
    $utf8 = [Text.UTF8Encoding]::new($false, $true)
    $cursor = $Base
    foreach ($part in $Relative.Split('/')) {
        $cursor = Join-Path $cursor $part
        $item = Get-Item -LiteralPath $cursor -Force -ErrorAction SilentlyContinue
        if (!$item) { throw "Missing skill file: $Relative" }
        if ($item.Name -cne $part -or $item.LinkType -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Redirected or miscapitalized skill path: $Relative"
        }
    }
    if ($item -isnot [IO.FileInfo] -or !$item.Length -or $item.Length -gt 262144) {
        throw "Expected a nonempty skill file up to 256 KiB: $Relative"
    }
    $content = $utf8.GetString([IO.File]::ReadAllBytes($cursor))
    if ($content.Contains([char]0)) { throw "Unexpected embedded null: $Relative" }
    if ($Relative -cmatch '/skills/([^/]+)/(SKILL\.md|agents/openai\.yaml)$') {
        $id = [regex]::Escape($Matches[1])
        $pattern = if ($Matches[2] -ceq 'SKILL.md') {
            '\A(?:\uFEFF)?---\r?\nname: ' + $id + '\r?\n'
        } else {
            '(?m)^\s*default_prompt:\s*"[^"$\r\n]*\$' + $id + '(?:\s|")'
        }
        if ($content -cnotmatch $pattern) { throw "Skill ID or prompt differs from its folder: $Relative" }
    }

    $stream = [IO.MemoryStream]::new($utf8.GetBytes($content.Replace([string][char]13 + [char]10, [string][char]10)), $false)
    try { $hash = (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash }
    finally { $stream.Dispose() }

    return [pscustomobject]@{ Hash=$hash; Text=$content; ReadOnly=$item.IsReadOnly }
}

<# @brief Reject unexpected files in either distributed client tree. #>
function Get-ReviewedSkillPaths([string] $Plugin) {
    $pending = [Collections.Generic.Stack[string]]::new()
    foreach ($family in '.agents', '.claude') {
        $base = Get-Item -LiteralPath (Join-Path $Plugin $family) -Force
        if ($base.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Redirected folder: $family" }
        $pending.Push($family + '/skills')
    }
    $paths = [Collections.Generic.List[string]]::new()
    while ($pending.Count) {
        $folder = $pending.Pop()
        $directory = Get-Item -LiteralPath (Join-Path $Plugin $folder) -Force
        if ($directory.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Redirected folder: $folder" }
        foreach ($child in Get-ChildItem -LiteralPath $directory.FullName -Force) {
            $relative = $folder + '/' + $child.Name
            if ($child.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Redirected path: $relative" }
            if ($child.PSIsContainer) { $pending.Push($relative); continue }
            if ($relative -cnotmatch '^\.(?:agents|claude)/skills/mdharbor-[a-z0-9-]+/(?:SKILL\.md|agents/openai\.yaml|scripts/[A-Za-z0-9.-]+\.(?:ps1|psm1))$') {
                throw "Unexpected packaged file: $relative"
            }
            $paths.Add($relative)
        }
    }
    $required = @(
        '.agents/skills/mdharbor-mcp/scripts/Import-MDHarborMarkdown.ps1',
        '.agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1',
        '.agents/skills/mdharbor-references/scripts/Format-MDHarborJson.ps1',
        '.agents/skills/mdharbor-references/scripts/MDHarbor.SourceControl.psm1'
    )
    foreach ($id in 'mdharbor-import','mdharbor-export','mdharbor-mcp','mdharbor-references') {
        $required += ".agents/skills/$id/SKILL.md", ".agents/skills/$id/agents/openai.yaml", ".claude/skills/$id/SKILL.md"
    }
    if ($paths.Count -ne $required.Count -or (Compare-Object $required $paths.ToArray() -CaseSensitive)) {
        throw 'The distributed client skills or helper scripts do not match the reviewed catalog.'
    }

    return $paths | Sort-Object
}
