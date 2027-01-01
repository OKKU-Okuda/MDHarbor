#Requires -Version 5.1
<#
 @file Resolve-MDHarborReleasePath.ps1
 @brief Inspect each local path component before probing anything beneath it.
#>
function Resolve-MDHarborReleasePath {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)] [ValidateNotNullOrEmpty()] [string] $Path,
        [ValidateSet('File','Directory')] [string] $Kind = 'Directory',
        [switch] $AllowNewDirectory
    )

    $location = Get-Location
    if ($location.Provider.Name -ne 'FileSystem' -or $Path -match '^[\\/]{2}|^[a-z]+://|[\x00-\x1f]|::') {
        throw 'Use a local release path.'
    }
    $separator = [IO.Path]::DirectorySeparatorChar
    if ($Path -match '^~[\\/]') {
        $Path = [IO.Path]::Combine($HOME, $Path.Substring(2))
    }
    if ($separator -eq [char]92) {
        if ($Path -match '^[a-z]:(?![\\/])|^[\\/]{2}') { throw 'Use an unambiguous local path.' }
        if ($Path -match '^[\\/]') {
            $Path = [IO.Path]::Combine([IO.Path]::GetPathRoot($location.ProviderPath), $Path.Substring(1))
        }
    }
    $full = [IO.Path]::GetFullPath([IO.Path]::Combine($location.ProviderPath, $Path))
    $cursor = [IO.Path]::GetPathRoot($full)
    if ($separator -eq [char]92 -and ($full -notmatch '^[a-z]:[\\/]' -or $full.Substring(2).Contains(':') -or
        [IO.DriveInfo]::new($cursor).DriveType -notin 'Fixed','Removable','Ram','CDRom')) {
        throw 'Use a local drive without alternate streams.'
    }
    $full = $full.TrimEnd($separator)
    if ($full.Length -le $cursor.Length) { throw 'Choose a path below the drive root.' }
    # A link to a share may already contact the share if the leaf is inspected first.
    foreach ($part in $full.Substring($cursor.Length).Split($separator)) {
        $cursor = [IO.Path]::Combine($cursor, $part)
        try {
            $attributes = [IO.File]::GetAttributes($cursor)
        } catch [IO.FileNotFoundException], [IO.DirectoryNotFoundException] {
            if ($AllowNewDirectory -and $Kind -eq 'Directory') { return $full }
            throw
        }
        if ($attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Do not use a link or junction in a release path.' }
        $directory = [bool]($attributes -band [IO.FileAttributes]::Directory)
        if ($directory -ne ($Kind -eq 'Directory' -or $cursor -cne $full)) { throw 'Unexpected release path type.' }
    }
    return $full
}
