#requires -Version 5.1

<#
 @brief Read Git's output without PowerShell 5.1's console decoding or line splitting.
#>
function Invoke-SkyloomImpactGit {
    param([string] $Root, [string[]] $GitArguments)

    $info = [Diagnostics.ProcessStartInfo]::new()
    $info.FileName = (Get-Command git -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
    $info.WorkingDirectory = $Root
    # Quote arguments using the Windows native argv rules, including quotes and trailing backslashes.
    $arguments = foreach ($argument in @('--no-optional-locks', '-c', 'core.fsmonitor=false') + $GitArguments) {
        '"' + (($argument -replace '(\\*)"', '$1$1\"') -replace '(\\+)$', '$1$1') + '"'
    }
    $info.Arguments = $arguments -join ' '
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $info.StandardOutputEncoding = [Text.UTF8Encoding]::new($false, $true)
    $info.StandardErrorEncoding = [Text.Encoding]::UTF8
    $info.EnvironmentVariables['GIT_TERMINAL_PROMPT'] = '0'
    $info.EnvironmentVariables['GIT_NO_LAZY_FETCH'] = '1'
    $process = [Diagnostics.Process]::Start($info)
    try {
        $output = $process.StandardOutput.ReadToEndAsync()
        $errors = $process.StandardError.ReadToEndAsync()
        if (!$process.WaitForExit(30000)) {
            throw "Git timed out while collecting Skyloom changes ($($GitArguments[0]))."
        }
        if ($process.ExitCode -ne 0) {
            throw "Git could not collect Skyloom changes ($($GitArguments[0])): $($errors.GetAwaiter().GetResult().Trim())"
        }
        return $output.GetAwaiter().GetResult()
    } finally {
        $process.Dispose()
    }
}

<#
 @brief Collect each changed path from all local layers and, optionally, a base tree.
#>
function Get-SkyloomGitChangedPaths {
    param([string] $Root, [string] $BaseRef)

    $gitRoot = (Invoke-SkyloomImpactGit $Root @('rev-parse', '--show-toplevel')).TrimEnd([char[]]@(13, 10))
    if ([IO.Path]::GetFullPath($gitRoot) -ine $Root) {
        throw '-Changed requires the project checkout at the repository root. Use -ChangedPaths to supply paths directly.'
    }
    # A rename is treated as a deletion and an addition, so both paths inform the plan.
    $diff = @('diff', '--name-only', '-z', '--no-renames', '--no-ext-diff', '--no-textconv', '--ignore-submodules=none')
    $parts = @(
        Invoke-SkyloomImpactGit $Root ($diff + @('--cached', '--'))
        Invoke-SkyloomImpactGit $Root ($diff + @('--'))
        Invoke-SkyloomImpactGit $Root @('ls-files', '--others', '--exclude-standard', '-z', '--')
        if ($BaseRef) {
            $tree = (Invoke-SkyloomImpactGit $Root @('rev-parse', '--verify', '--end-of-options', "$BaseRef^{tree}")).Trim()
            if ($tree -cnotmatch '\A(?:[a-f0-9]{40}|[a-f0-9]{64})\z') {
                throw "Git returned an invalid tree identifier for -BaseRef."
            }
            Invoke-SkyloomImpactGit $Root ($diff + @($tree, 'HEAD', '--'))
        }
    )
    # .NET Framework has no Split(char, options) overload. Pin char[] so the final NUL is not an empty path.
    return ($parts -join '').Split([char[]]@([char]0), [StringSplitOptions]::RemoveEmptyEntries)
}

<#
 @brief Find an ordinary file or directory without following reparse points inside the checkout.
#>
function Get-SkyloomImpactItem([string] $Root, [string] $Path) {
    $node = Get-Item -LiteralPath $Root -Force
    foreach ($part in $Path.Split('/')) {
        if ($node.Attributes -band [IO.FileAttributes]::ReparsePoint -or $node -isnot [IO.DirectoryInfo]) {
            return
        }
        try {
            $node = Get-Item -LiteralPath (Join-Path $node.FullName $part) -Force
        } catch [Management.Automation.ItemNotFoundException] {
            return
        }
    }
    if ($node.Attributes -band [IO.FileAttributes]::ReparsePoint) { return }
    return $node
}

<#
 @brief Read registrations from an ordinary source file or test directory inside this checkout.
#>
function Get-SkyloomImpactTestNames {
    param([string] $Root, [string] $Path, [switch] $Directory)

    $node = Get-SkyloomImpactItem $Root $Path
    if ($Directory -and $node -is [IO.DirectoryInfo]) {
        foreach ($file in Get-ChildItem -LiteralPath $node.FullName -File -Filter '*.cpp') {
            if (!($file.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
                Get-SkyloomRegisteredNames $file.FullName
            }
        }
    } elseif (!$Directory -and $node -is [IO.FileInfo]) {
        Get-SkyloomRegisteredNames $node.FullName
    }
}

<#
 @brief Identify ZIP inputs independently from the UE test rules.
#>
function Get-SkyloomArchiveRule {
    param([string] $Path, [string] $PayloadPath, [string] $ReviewedRoots, $SamplePayload)

    $archives = @('PluginSource', 'PluginWin64', 'SampleSource')
    $sample = @('SampleSource')
    # Match the explicit project inputs in New-SampleArchive alongside its reviewed payload list.
    $projectSource = '^Source/(?:MDHarborSample(?:Editor)?\.Target\.cs|(?<module>MDHarborSample(?:Editor|Tests)?)/\k<module>\.Build\.cs|MDHarborSample(?:Editor|Tests)?/(?:[a-zA-Z0-9_-]+/)*[a-zA-Z0-9_-]+\.(?:h|cpp))$'
    $sampleLocalization = '^Content/Localization/SkyloomRelay/(?:(?:de|en|es|fr|ja|ko|pt-BR|zh-Hans)/SkyloomRelay\.locres|SkyloomRelay\.locmeta)$'
    $librarySettings = '^MDHarborDocs/(?:\.gitignore|p4ignore\.txt|\.mdharbor_templates/(?:Specs/GameFeature|Sheets/ImplementationNotes)\.json)$'
    $workflowScripts = '^\.agents/skills/mdharbordev-workflow/scripts/(?:Start-Skyloom\.bat|Test-Skyloom(?:Links)?\.ps1|Get-SkyloomImpact\.ps1|' +
        'Verification/MDHarborCheckPacing\.ps1|Tests/Distribution/(?:Resolve-MDHarborReleasePath|Test-SourceArchive)\.ps1|Distribution/(?:New-SampleArchive\.ps1|SamplePayload\.txt))$'

    switch -CaseSensitive -Regex ($Path) {
        '^Plugins/MDHarbor/(?:\.github/|Resources/ThirdParty/mermaid/|(?:Binaries|Intermediate|Saved|DerivedDataCache)/)' {
            return @{ archives = @(); reason = 'The plugin archive attributes exclude this path.' }
        }
        '^Plugins/MDHarbor/\.gitignore$' {
            return @{ archives = @('PluginSource', 'SampleSource'); reason = 'The sample embeds the source ZIP, and Win64 omits this Git file.' }
        }
        '^Plugins/MDHarbor/|^\.agents/skills/mdharbordev-workflow/scripts/Distribution/New-SourceArchive\.ps1$' {
            return @{ archives = $archives; reason = 'The plugin source ZIP supplies the plugin payload for Win64 and the sample.' }
        }
        '^\.agents/skills/mdharbordev-workflow/scripts/Distribution/New-BinaryArchive\.ps1$' {
            return @{ archives = @('PluginWin64'); reason = 'This script builds the Win64 ZIP from the source ZIP.' }
        }
        '^\.agents/skills/mdharbordev-workflow/scripts/Start-Skyloom\.ps1$' {
            return @{ archives = @('PluginWin64', 'SampleSource'); reason = 'The sample includes this launcher, and the Win64 build uses it to locate UE.' }
        }
        '^(?:README(?:_ja)?\.md|PROJECT_OVERVIEW\.md|LICENSE|THIRD_PARTY_NOTICES\.md|\.git(?:ignore|attributes)|MDHarborSample\.(?:uproject|png)|Config/Default(?:Engine|Game|Input|Editor)\.ini)$' {
            return @{ archives = $sample; reason = 'This file is a required input to the sample ZIP.' }
        }
        ($projectSource + '|' + $sampleLocalization) {
            return @{ archives = $sample; reason = 'The sample ZIP includes this project source or localization resource.' }
        }
        ($librarySettings + '|' + $workflowScripts) {
            return @{ archives = $sample; reason = 'The sample ZIP includes this reviewed setting, packaging input or workflow script.' }
        }
        $ReviewedRoots {
            if ($null -eq $SamplePayload) {
                return @{ archives = $sample; reason = "Verify sample ZIP membership because $PayloadPath is missing or invalid."; checkTree = $true }
            }
            if ($SamplePayload.Contains($Path)) {
                return @{ archives = $sample; reason = "This sample ZIP member is listed in $PayloadPath." }
            }
            return @{ archives = @(); reason = "This path is outside $PayloadPath. Review the committed tree before changing the sample ZIP."; checkTree = $true }
        }
        '^\.agents/skills/mdharbordev-workflow/scripts/Distribution/(?:New-ReleaseDraft|Sync-ReleaseVersion)\.ps1$' {
            return @{ archives = @(); reason = 'This tool verifies or prepares a release without writing the ZIPs.' }
        }
        '^\.agents/skills/mdharbordev-workflow/scripts/Distribution/' {
            return @{ archives = $archives; reason = 'Review the ZIP inputs for this unclassified packaging tool.'; checkTree = $true }
        }
        '^\.(?:agents|claude|codex|github)/|^(?:AGENTS|CLAUDE)\.md$' {
            return @{ archives = @(); reason = 'This repository file is outside the curated ZIP inputs.' }
        }
        default {
            return @{ archives = $archives; reason = 'Archive membership could not be classified. Review all ZIP inputs.'; checkTree = $true }
        }
    }
}

<#
 @brief Define the narrow checks supported by the current project layout.
#>
function Get-SkyloomPathRule {
    param([string] $Root, [string] $Path)

    $scripts = '.agents/skills/mdharbordev-workflow/scripts'
    $runnerCheck = "$scripts/Tests/Workflows/Test-SkyloomRunner.ps1"
    $linksCheck = "$scripts/Test-SkyloomLinks.ps1 (with the sample editor running and MCP verified)"
    $p4Check = '.agents/skills/mdharbordev-perforce/scripts/Test-MDHarborPerforce.ps1 -Suite Quick'
    $p4Full = '.agents/skills/mdharbordev-perforce/scripts/Test-MDHarborPerforce.ps1 -Suite Full'
    $review = "$scripts/Verification/Test-MDHarborReviewWorkflow.ps1"
    $showcase = @("$review -Culture ja -Showcase -VerifyOnly", "$review -Culture en -Showcase -VerifyOnly")
    $localeCheck = "$scripts/Localization/Compile-Localization.ps1 -Check"
    $rendererCheck = "$scripts/Test-Skyloom.ps1 -Tests MDHarbor.Renderer.Mermaid. (requires a verified local renderer)"
    $releaseCheck = "$scripts/Tests/Distribution/Test-ReleasePaths.ps1",
        "$scripts/Tests/Distribution/Test-ReleaseArchives.ps1 -TreeOnly",
        "$scripts/Tests/Distribution/Test-ReleaseArchives.ps1 -Directory <verified package directory>"
    $readmeLinks = "$scripts/Tests/Distribution/Test-ReadmeLinks.ps1"
    $releaseVersion = "$scripts/Distribution/Sync-ReleaseVersion.ps1"
    $githubWorkflow = '.agents/skills/mdharbordev-github/scripts/Test-GitHubWorkflow.ps1'
    $pieCheck = "$scripts/Test-Skyloom.ps1 -Tests MDHarbor.Slate.EditorLanguage -RealPIE"
    $publishedCheck = "$scripts/Test-Skyloom.ps1 -Tests MDHarbor.Slate.PublishedSheets"
    $liveCheck = "$scripts/Verification/Invoke-MDHarborLiveChecks.ps1 -Suite"
    $skillCheck = '.agents/skills/mdharbordev-release-review/scripts/Get-SkillFingerprints.ps1'
    $check = $null
    $reason = ''
    $tests = @()
    $play = $false
    $capture = $false
    $fallback = $false

    switch -Regex ($Path) {
        '^(?:Plugins/MDHarbor/)?\.github/|^\.agents/skills/mdharbordev-github/' {
            $reason = 'Repository and GitHub automation checks run outside UE.'
            $check = $githubWorkflow
            break
        }
        '^\.agents/skills/mdharbordev-(?:github-visual-qa|first-visit)/' {
            $reason = 'GitHub presentation and first-visit checks run outside UE.'
            $check = $readmeLinks
            break
        }
        '^\.agents/skills/mdharbordev-workflow/scripts/(?:Distribution/Sync-ReleaseVersion\.ps1|Tests/(?:Distribution/Test-ReleaseVersion\.ps1|Fixtures/ReleaseVersion/))' {
            $reason = 'Release version and filename synchronization checks.'
            $check = $releaseVersion, "$scripts/Tests/Distribution/Test-ReleaseVersion.ps1"
            break
        }
        '^\.agents/skills/mdharbordev-workflow/scripts/Tests/(?:Distribution/Test-ReadmeLink(?:s|Checks)\.ps1|Fixtures/ReadmeLinks/)' {
            $reason = 'README link validation and fixture checks.'
            $check = $readmeLinks, "$scripts/Tests/Distribution/Test-ReadmeLinkChecks.ps1"
            break
        }
        '^(?:Plugins/MDHarbor/Resources/Icon128|MDHarborSample)\.png$' {
            $reason = 'Project or plugin artwork linked from the documentation.'
            break
        }
        '^Plugins/MDHarbor/Source/MDHarborTests/Private/Support/MDHarborShowcase(?:Capture|Hover|Links)\.(cpp|h)$' {
            $reason = 'These steps require an isolated Showcase run with the verified local Mermaid renderer.'
            $check = $showcase
            break
        }
        '^Plugins/MDHarbor/Source/MDHarborTests/Private/Workspace/MDHarborWorkflowTests\.cpp$' {
            $reason = 'Review has ordinary and Showcase branches. Both use isolated Git history.'
            $check = @("$review -Culture ja", "$review -Culture en") + $showcase
            break
        }
        '^Plugins/MDHarbor/Source/MDHarborTests/Private/Workspace/MDHarborPerforceOpenSheetTests\.cpp$' {
            $reason = 'Dedicated live Perforce provider fixture.'
            $check = $p4Full
            break
        }
        '^(Source/(MDHarborSampleTests|MDHarborSampleEditor)/Private|Plugins/MDHarbor/Source/(MDHarborTests/Private|MDHarborMcp/Private/Tests))/.+Tests?\.cpp$' {
            $registered = @(Get-SkyloomImpactTestNames $Root $Path)
            if (!$registered.Count) {
                $reason = 'Test source is missing, redirected or has no recognized registrations.'
                $fallback = $true
                break
            }
            $reason = 'Automation tests registered in the changed source file.'
            $checksForTests = @{
                'MDHarbor.Slate.EditorLanguage' = $pieCheck
                'MDHarbor.Slate.ReviewWorkflow' = "$scripts/Verification/Test-MDHarborReviewWorkflow.ps1"
            }
            $check = foreach ($name in $registered) {
                if ($checksForTests.ContainsKey($name)) { $checksForTests[$name] }
            }
            $tests = @($registered | Where-Object { $_ -cne 'MDHarbor.Slate.ReviewWorkflow' })
            break
        }
        '^Source/MDHarborSampleTests/Private/Tests/RelayCourseProof\.(cpp|h)$' {
            $reason = 'Run the standalone route through its final seven camera checks.'
            $play = $true
            $capture = $true
            break
        }
        '^Source/MDHarborSample/Private/(Gameplay|Run|Scenery)/[^/]+\.cpp$' {
            $reason = 'Runtime gameplay, the HUD, the authored scene and the standalone route.'
            $tests = 'MDHarborSample.'
            $play = $true
            break
        }
        '^Source/MDHarborSample/Private/UI/[^/]+\.cpp$|^Source/MDHarborSampleEditor/Private/UI/[^/]+\.cpp$' {
            $reason = 'Sample HUD and captions.'
            $tests = 'MDHarborSample.UI.'
            break
        }
        '^Content/Skyloom/|^Source/MDHarborSampleEditor/Private/(Art|Authoring)/[^/]+\.cpp$' {
            $reason = 'Sample assets, scene authoring and the standalone route.'
            $tests = 'MDHarborSample.'
            $check = $linksCheck
            $play = $true
            break
        }
        '^Plugins/MDHarbor/Source/MDHarbor/Private/Storage/SourceControl/.+\.cpp$' {
            $reason = 'Source control adapters, commit conflict handling and workspace updates.'
            $tests = 'MDHarbor.Storage.SourceControl.', 'MDHarbor.Storage.CommitAndConflict', 'MDHarbor.Workspace.Updates.'
            break
        }
        '^Plugins/MDHarbor/Source/MDHarbor/Private/Storage/Loading/.+\.cpp$' {
            $reason = 'Sheet loading, outstanding reads, previews and workspace updates.'
            $tests = 'MDHarbor.Storage.Loading.', 'MDHarbor.Workspace.Loading.', 'MDHarbor.Workspace.Updates.', 'MDHarbor.Slate.IndependentPreviews'
            if ($Path.EndsWith('/MDHarborTextReader.cpp', [StringComparison]::OrdinalIgnoreCase)) {
                # Public and draft conflict guards, manifests and ignore files all share this reader.
                $tests += 'MDHarbor.Storage.', 'MDHarbor.Workspace.FileImport.', 'MDHarbor.Extensions.ImportPreflight'
            }
            break
        }
        '^Plugins/MDHarbor/Source/MDHarbor/Private/Storage/(Analysis|Documents|Drafts|Library|Links|Revision|Serialization|Sheets|Templates|Transactions|Transfer)/.+\.cpp$' {
            $reason = 'Storage, saving and related document and editor flows.'
            $tests = 'MDHarbor.Storage.', 'MDHarbor.Document.History', 'MDHarbor.Extensions.ImportAndExport',
                'MDHarbor.Workspace.Loading.', 'MDHarbor.Workspace.Updates.', 'MDHarbor.Slate.Session',
                'MDHarbor.Slate.AttachmentHistory', 'MDHarbor.Slate.SheetCreation',
                'MDHarbor.Slate.SheetLanguages', 'MDHarbor.Slate.SpecSearch'
            if ($Path -match '/(Analysis|Library|Links)/') { $tests += 'MDHarbor.References.' }
            if ($Path -match '/Transfer/') { $tests += 'MDHarbor.Markdown.', 'MDHarbor.Extensions.' }
            break
        }
        '^Plugins/MDHarbor/Source/MDHarbor/Private/Tables/MDHarborTableTsv\.cpp$' {
            $reason = 'TSV conversion and table clipboard exchange.'
            $tests = 'MDHarbor.Tables.', 'MDHarbor.Slate.TableClipboard', 'MDHarbor.Slate.TableExchange'
            break
        }
        '^Plugins/MDHarbor/Source/MDHarbor/Private/(?:(?:UI/)?Tables/.+|(?:Markdown/Elements|UI/Editor)/.*Table[^/]*)\.cpp$' {
            $reason = 'Table layout, Markdown round trips and editor table operations.'
            $tests = @(Get-SkyloomImpactTestNames $Root 'Plugins/MDHarbor/Source/MDHarborTests/Private/Tables' -Directory)
            if (!$tests.Count) {
                $reason = 'Table test sources are missing, redirected or have no recognized registrations.'
                $fallback = $true
                break
            }
            $tests += 'MDHarbor.Slate.Input.CellKeyboard', 'MDHarbor.Slate.StagedTableImage'
            $check = "$liveCheck Tables"
            break
        }
        '^Plugins/MDHarbor/Source/MDHarbor/Private/UI/Editor/Media/.+\.cpp$' {
            $reason = 'Image decoding, placement, drops, attachment history and staged table images.'
            $tests = 'MDHarbor.Slate.ImageCache', 'MDHarbor.Slate.ImageInsertion', 'MDHarbor.Slate.ImageLimits',
                'MDHarbor.Slate.ImagePlacement', 'MDHarbor.Slate.ImageSettings', 'MDHarbor.Slate.StagedTableImage',
                'MDHarbor.Slate.DropMedia', 'MDHarbor.Slate.TableDrop', 'MDHarbor.Slate.ShellDrop',
                'MDHarbor.Slate.AttachmentHistory', 'MDHarbor.Markdown.ImageMetadata', 'MDHarbor.Markdown.TableImages',
                'MDHarbor.Markdown.MediaSyntax', 'MDHarbor.Slate.OffscreenEditing'
            break
        }
        '^Plugins/MDHarbor/Source/MDHarbor/Private/UI/(?:Window/)?Preview/.+\.cpp$' {
            $reason = 'Independent previews, history, navigation, live extensions and layout.'
            $tests = 'MDHarbor.Slate.IndependentPreviews', 'MDHarbor.Slate.PreviewHistory',
                'MDHarbor.Slate.PreviewPosition', 'MDHarbor.Slate.PreviewReferenceNavigation',
                'MDHarbor.Slate.OffscreenWorkspace', 'MDHarbor.Slate.ResponsiveLayout', 'MDHarbor.Extensions.'
            break
        }
        '^Plugins/MDHarbor/Source/MDHarbor/Private/UI/Workspace/Find/.+\.cpp$' {
            $reason = 'Find, replace, selection and navigation through rendered search results.'
            $tests = 'MDHarbor.Document.', 'MDHarbor.Slate.FindInSheet', 'MDHarbor.Slate.RenderedSearch',
                'MDHarbor.Slate.SpecSearch', 'MDHarbor.Slate.ReplaceInPlace', 'MDHarbor.Slate.InlineSelection'
            break
        }
        '^Plugins/MDHarbor/Source/MDHarbor/Private/(?:Settings/Skills/|UI/Preferences/.*Skill).+\.cpp$' {
            $reason = 'Skill installation, project copies, conflict handling and preferences.'
            $tests = 'MDHarbor.Workspace.Skills.', 'MDHarbor.Workspace.Preferences.'
            $check = $skillCheck
            break
        }
        '^Plugins/MDHarbor/Source/MDHarbor/Private/UI/Window/(?:Assets|References)/.+\.cpp$' {
            $reason = 'Reference dialogs, pickers, insertion and navigation.'
            $tests = 'MDHarbor.Assets.', 'MDHarbor.References.', 'MDHarbor.Slate.Pickers', 'MDHarbor.Slate.Links.',
                'MDHarbor.Slate.PreviewReferenceNavigation', 'MDHarbor.Slate.AssetCell', 'MDHarbor.Slate.TablePicker',
                'MDHarbor.Slate.ProseLinks', 'MDHarbor.Slate.PopupSurfaces'
            $check = $linksCheck
            break
        }
        '^Plugins/MDHarbor/Source/MDHarbor/Private/(UI/|Settings/|Extensions/).+\.cpp$' {
            $reason = 'Shared plugin UI and commands, including editor, workspace and extension interactions.'
            $tests = 'MDHarbor.Slate.', 'MDHarbor.Workspace.', 'MDHarbor.Document.', 'MDHarbor.Extensions.',
                'MDHarbor.Tables.', 'MDHarbor.Assets.', 'MDHarbor.References.'
            if ($Path -match '/(Settings|Preferences)/') { $check = $pieCheck }
            if ($Path -match '/Diagrams/') { $check = $rendererCheck }
            break
        }
        '^Plugins/MDHarbor/Source/MDHarbor/Private/(Documents|Markdown)/.+\.cpp$' {
            $reason = 'Document editing, Markdown and table round trips.'
            $tests = 'MDHarbor.Document.', 'MDHarbor.Markdown.', 'MDHarbor.Tables.',
                'MDHarbor.Storage.', 'MDHarbor.Extensions.', 'MDHarbor.Slate.'
            break
        }
        '^Plugins/MDHarbor/Source/MDHarbor/Private/(?:Integrations/References/.+|Storage/MDHarborServiceAssets)\.cpp$' {
            $reason = 'Asset and member references, including editor entry points.'
            $tests = 'MDHarbor.Assets.', 'MDHarbor.References.', 'MDHarbor.Storage.', 'MDHarbor.Slate.'
            $check = $linksCheck
            break
        }
        '^Plugins/MDHarbor/Source/MDHarborMcp/Private/.+\.cpp$' {
            $reason = 'MCP dispatch and live document tooling.'
            $tests = 'MDHarbor.Mcp.'
            $check = @("$scripts/Tests/Workflows/Test-McpDispatch.ps1")
            if ($Path -match '/(Structure|Library)/') {
                $check += "$liveCheck $($Matches[1])"
            } elseif ($Path -match '/Driver/MDHarborTables\.cpp$') {
                $check += "$liveCheck Tables"
            } elseif ($Path -match '/Driver/MDHarborDiagrams\.cpp$') {
                $check += "$liveCheck Mermaid"
            } elseif ($Path -match '/References/') {
                $check += $linksCheck, "$liveCheck Library"
            } else {
                $check += "$liveCheck Editor", $linksCheck
            }
            break
        }
        '^Plugins/MDHarbor/Source/Mermaid/.*\.cpp$' {
            $reason = 'Mermaid integration and core fallback; the renderer requires a separate local run.'
            $tests = 'MDHarbor.Markdown.Mermaid', 'MDHarbor.Slate.Mermaid'
            $check = $rendererCheck
            break
        }
        '^Plugins/MDHarbor/Content/Localization/.+\.(locres|locmeta)$' {
            $reason = 'Cooked localization resources and their editor consumers.'
            $tests = 'MDHarbor.Slate.EditorLanguage', 'MDHarbor.Slate.SheetLanguages', 'MDHarborSample.UI.Captions'
            $check = @($localeCheck, $pieCheck)
            break
        }
        '^(?!\.agents/skills/mdharbordev-[^/]+/).*\.(cpp|cc|cxx|c|h|hpp|inl|cs|ini|uproject|uplugin|uasset|umap)$|^(Config|Plugins/MDHarbor/Config)/|^\.gitmodules$' {
            $reason = 'Shared or unclassified code, assets or engine configuration.'
            $fallback = $true
            break
        }
        '^MDHarborDocs/(Skyloom|SkyloomEngineering|Workshop)/' {
            $reason = 'Public sample library; review edited sheets and verify their real references.'
            $check = @($linksCheck, "$publishedCheck (for published page rendering)",
                "$scripts/Test-Skyloom.ps1 -Tests MDHarborSample.Content.BilingualLibrary")
            break
        }
        '^(?:Plugins/MDHarbor/)?\.(?:agents|claude)/skills/mdharbor-[^/]+/' {
            $reason = 'Bundled client skill, matching project copy and installer safeguards.'
            $tests = 'MDHarbor.Workspace.Skills.'
            $check = @($skillCheck)
            if ($Path -match '/scripts/') {
                $check += "$scripts/Tests/Workflows/Test-McpDispatch.ps1", $linksCheck
            }
            if ($Path -match '/MDHarbor\.Mcp\.psm1$') {
                $check += $runnerCheck, "$liveCheck Full"
            }
            break
        }
        '^\.agents/skills/mdharbordev-perforce/scripts/.*\.ps1$' {
            $reason = 'The live depot and its log checks require an isolated provider run.'
            $check = $p4Full, $runnerCheck
            break
        }
        '^MDHarborDocs/p4ignore\.txt$|(^|/)\.git(attributes|ignore)$' {
            $reason = 'Source control tooling or file selection rules.'
            $check = @("$scripts/Tests/SourceControl/Test-SourceControl.ps1", $p4Check)
            break
        }
        '^\.agents/skills/mdharbordev-workflow/scripts/Localization/' {
            $reason = 'Localization catalog or compiler.'
            $check = $localeCheck
            break
        }
        '^\.agents/skills/mdharbordev-workflow/scripts/(Distribution/|Tests/Distribution/)' {
            $reason = 'Distribution scripts or payload.'
            $check = $releaseCheck
            break
        }
        '/Verification/[^/]*Review[^/]*\.ps1$|/Tests/Fixtures/Review/' {
            $reason = 'Review preparation, isolated editor checks and release of the test copy.'
            $check = "$scripts/Tests/Workflows/Test-ReviewCleanup.ps1", "$review -PrepareOnly", "$review -Culture ja", "$review -Culture en"
            if ($Path -match '/(ReviewArtifactStorage|Test-MDHarborReviewWorkflow)\.ps1$') { $check += $p4Full }
            if ($Path -match '/Test-MDHarborReviewWorkflow\.ps1$|/Tests/Fixtures/Review/') { $check += $showcase }
            break
        }
        '/Tests/Workflows/Test-ReviewCleanup\.ps1$' {
            $reason = 'Review lifecycle regression cases.'
            $check = "$scripts/Tests/Workflows/Test-ReviewCleanup.ps1"
            break
        }
        '^\.agents/skills/mdharbordev-profiling/' {
            $reason = 'CPU measurement and reporting workflow.'
            $check = @('.agents/skills/mdharbordev-profiling/scripts/Measure-MDHarborCpu.ps1 -PlanOnly',
                '.agents/skills/mdharbordev-profiling/scripts/Test-MDHarborCpu.ps1')
            break
        }
        '^\.agents/skills/mdharbordev-workflow/scripts/(?:Test-Skyloom\.ps1|Get-SkyloomImpact\.ps1|Start-Skyloom\.[^/]+|Tests/Workflows/Test-Skyloom[^/]+\.ps1)$' {
            $reason = 'Skyloom runner or launch workflow.'
            $check = $runnerCheck, "$scripts/Tests/Workflows/Test-SkyloomImpact.ps1",
                "$scripts/Tests/Workflows/Test-SkyloomCleanup.ps1"
            break
        }
        '/Verification/Connect-MDHarborCheck\.ps1$' {
            $reason = 'Each live stage checks the editor owner before reusing a connection.'
            $check = $runnerCheck, "$scripts/Tests/Workflows/Test-McpDispatch.ps1", "$liveCheck Full"
            break
        }
        '/(Verification/MDHarborCheckPacing|Tests/Workflows/Test-McpPacing)\.ps1$' {
            $reason = 'Editor, one-shot structure and published link checks request responsive ticks.'
            $check = "$scripts/Tests/Workflows/Test-McpPacing.ps1", "$scripts/Tests/Workflows/Test-McpDispatch.ps1",
                "$liveCheck Editor", "$liveCheck Structure", $linksCheck, "$scripts/Tests/Distribution/Test-ReleasePaths.ps1"
            break
        }
        '/Verification/Invoke-MDHarbor(?<part>Library|Structure|Live)?Checks\.ps1$' {
            $reason = 'Live verification script and its targeted editor checks.'
            $part = switch ([string]$Matches['part']) {
                'Library' { 'Library' }
                'Structure' { 'Structure' }
                'Live' { 'Full' }
                default { 'Editor' }
            }
            $check = "$scripts/Tests/Workflows/Test-McpDispatch.ps1", "$liveCheck $part"
            if ($part -in 'Full','Editor','Structure') { $check += "$scripts/Tests/Workflows/Test-McpPacing.ps1" }
            break
        }
        '^\.agents/skills/mdharbordev-[^/]+/(?:SKILL\.md|agents/openai\.yaml)$' {
            $reason = 'Development skill metadata.'
            $check = $skillCheck
            break
        }
        '(^|/)(Test-SkyloomLinks|.*Mcp[^/]*)\.(ps1|psm1)$' {
            $reason = 'Scripted live verification or MCP dispatch.'
            $check = @("$scripts/Tests/Workflows/Test-McpDispatch.ps1", $linksCheck)
            if ($Path -match '/Test-SkyloomLinks\.ps1$') { $check += "$scripts/Tests/Workflows/Test-McpPacing.ps1" }
            break
        }
        '^Plugins/MDHarbor/(Tools/Mermaid/|Resources/ThirdParty/Mermaid/|Install-Mermaid\.bat$)|Tests/Installation/' {
            $reason = 'Mermaid installer or installation tests.'
            $check = "$scripts/Tests/Installation/Test-Installers.ps1"
            break
        }
        '^\.agents/skills/mdharbordev-(?:release-review/scripts/(?:Sync-SkillCopies|SkillCopies|Get-SkillFingerprints)|workflow/scripts/Tests/Workflows/Test-SkillCopies)\.ps1$' {
            $reason = 'Skill copy synchronization and fingerprint checks.'
            $check = "$scripts/Tests/Workflows/Test-SkillCopies.ps1", $skillCheck
            break
        }
        '^\.agents/skills/mdharbordev-[^/]+/' {
            $reason = 'Development skill files run outside the ordinary UE automation workers.'
            $check = 'Review the changed skill and run its focused checks with the supported tools.'
            break
        }
        '\.(md|rst|txt)$|^(Docs|Plugins/MDHarbor/Docs)/.*\.(png|jpg|jpeg|webp|gif|svg|mp4|webm|pdf)$|^(LICENSE|Plugins/MDHarbor/LICENSE)$' {
            $reason = 'Documentation; review the changed content and links.'
            break
        }
        '\.(ps1|psm1|psd1|bat|cmd|sh|py)$|^\.codex/.*\.toml$|(^|/)\.(agents|claude)/skills/[^/]+/agents/.*\.ya?ml$' {
            $reason = 'Tooling outside UE automation.'
            $check = 'Run the changed tool or its focused checks with its supported interpreter.'
            break
        }
        default {
            $reason = 'The changed path has no narrow verification rule.'
            $fallback = $true
        }
    }
    if ($fallback) {
        $tests = 'MDHarbor.', 'MDHarborSample.'
        $play = $true
    }

    # Keep normal UI/storage coverage and the shared-header fallback alongside the isolated provider checks.
    if ($Path -match '^Plugins/MDHarbor/Source/MDHarbor/Private/(?:(?:Storage|UI/Window)/Revision|Storage/SourceControl)/.+\.(cpp|h)$') {
        if ($Path -match '/Revision/(?:SMDHarborWindow(?:Sync|UpdateActions|CheckOnOpen)|MDHarbor(?:SheetSync|PerforceSync|ProviderStatus|ServiceRevision|FileReservation))\.(cpp|h)$') {
            $check = @($check) + $p4Full
            $reason += ' Verify single-file fetches in both isolated Perforce depots.'
        } else {
            $check = @($check) + $p4Check
        }
    }

    $troubleshooting = $Path -match '^Docs/Troubleshooting(?:-ja|/[^/]+)\.md$'
    if ($troubleshooting -or $Path -match '^(?:AGENTS|CLAUDE|Docs/CodingStandards|Docs/Verification-ja)\.md$|^\.codex/(?:agents/|config\.example\.toml$)' -or
        $Path -match '^\.agents/skills/mdharbordev-[^/]+/(?:SKILL\.md|agents/openai\.yaml|references/.+\.md|scripts/Tests/Workflows/Test-DevelopmentRules\.ps1)$') {
        $check = @($check) + "$scripts/Tests/Workflows/Test-DevelopmentRules.ps1"
    }

    if ($troubleshooting -or $Path -match '^(?:Plugins/MDHarbor/)?README(?:_ja)?\.md$|^Docs/(?:Distribution(?:-ja)?\.md$|Images/|Showcase/)|^Plugins/MDHarbor/(?:Docs/Images/|Resources/Icon128\.png$)|^MDHarborSample\.png$') {
        $check = @($check) + $readmeLinks
    }
    if ($Path -match '^(?:(?:Plugins/MDHarbor/)?README(?:_ja)?\.md|Plugins/MDHarbor/(?:MDHarbor\.uplugin|CHANGELOG\.md)|Config/DefaultGame\.ini)$') {
        $check = @($check) + $releaseVersion
    }
    return @{ reason = $reason; selectors = @($tests); checks = @($check | Where-Object { $_ }); play = $play; capture = $capture; fallback = $fallback }
}

<#
 @brief Combine path rules into the smallest known safe UE selection and separate follow-up checks.
#>
function Get-SkyloomImpact {
    param([string] $Root, [string] $BaseRef, [string[]] $ChangedPaths, [switch] $IncludePlugin)

    $paths = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    if ($PSBoundParameters.ContainsKey('ChangedPaths')) {
        foreach ($path in $ChangedPaths) {
            $relative = $path.Replace('\', '/') -replace '^(?:\./)+', ''
            if ($relative -match '(^/|//|/$|:|\x00|(?:^|/)\.{1,2}(?:/|$))' -or [string]::IsNullOrWhiteSpace($relative)) {
                throw "-ChangedPaths requires repository-relative file paths."
            }
            [void]$paths.Add($relative)
        }
        $source = 'Explicit paths'
    } else {
        foreach ($path in Get-SkyloomGitChangedPaths $Root $BaseRef) { [void]$paths.Add($path) }
        $source = if ($BaseRef) { "$BaseRef to HEAD and local changes" } else { 'Staged, unstaged and untracked changes' }
    }
    [string[]]$orderedPaths = @($paths)
    [Array]::Sort($orderedPaths, [StringComparer]::Ordinal)

    # The checked-in manifest remains available in an extracted sample without Git.
    $payloadPath = '.agents/skills/mdharbordev-workflow/scripts/Distribution/SamplePayload.txt'
    $reviewedRoots = '^(?:Docs|MDHarborDocs|Content/Skyloom)/'
    $samplePayload = $null
    if ($orderedPaths -cmatch $reviewedRoots) {
        try {
            $file = Get-SkyloomImpactItem $Root $payloadPath
            if ($file -is [IO.FileInfo]) {
                $reviewed = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
                foreach ($member in [IO.File]::ReadAllLines($file.FullName, [Text.UTF8Encoding]::new($false, $true))) {
                    if ($member -cnotmatch $reviewedRoots -or !$reviewed.Add($member)) {
                        throw 'Invalid sample payload list.'
                    }
                }
                if ($reviewed.Count) { $samplePayload = $reviewed }
            }
        } catch {
            # The path rules select the sample and a tree check when membership is uncertain.
        }
    }

    $reasons = [Collections.Generic.List[object]]::new()
    $selectors = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    $checks = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    $archives = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    $play = $false
    $capture = $false
    $fallback = $false
    foreach ($path in $orderedPaths) {
        $rule = Get-SkyloomPathRule $Root $path
        $archiveRule = Get-SkyloomArchiveRule $path $payloadPath $reviewedRoots $samplePayload
        foreach ($selector in $rule.selectors) { [void]$selectors.Add($selector) }
        foreach ($check in $rule.checks) { [void]$checks.Add($check) }
        foreach ($archive in $archiveRule.archives) { [void]$archives.Add($archive) }
        if ($archiveRule['checkTree']) {
            [void]$checks.Add('.agents/skills/mdharbordev-workflow/scripts/Tests/Distribution/Test-ReleaseArchives.ps1 -TreeOnly')
        }
        $reasons.Add([pscustomobject]@{
            path = $path; reason = $rule.reason; selectors = $rule.selectors; play = $rule.play; capture = $rule.capture
            archives = $archiveRule.archives; archiveReason = $archiveRule.reason
        })
        $play = $play -or $rule.play
        $capture = $capture -or $rule.capture
        $fallback = $fallback -or $rule.fallback
    }
    if ($IncludePlugin) { [void]$selectors.Add('MDHarbor.') }
    # The full isolated run already includes all offline checks.
    $p4 = '.agents/skills/mdharbordev-perforce/scripts/Test-MDHarborPerforce.ps1 -Suite'
    if ($checks.Contains("$p4 Full")) { [void]$checks.Remove("$p4 Quick") }
    $live = '.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLiveChecks.ps1 -Suite'
    if ($checks.Contains("$live Full")) {
        foreach ($part in 'Editor', 'Library', 'Structure', 'Tables', 'Mermaid') { [void]$checks.Remove("$live $part") }
    } elseif ($checks.Contains("$live Editor")) {
        foreach ($part in 'Tables', 'Mermaid') { [void]$checks.Remove("$live $part") }
    }

    # Keep the fixture even if another changed path also requested a broader Slate prefix.
    $runner = '.agents/skills/mdharbordev-workflow/scripts/Test-Skyloom.ps1'
    $renderSheets = $selectors.Contains('MDHarbor.Slate.PublishedSheets')
    if ($renderSheets) {
        [void]$checks.Remove("$runner -Tests MDHarbor.Slate.PublishedSheets (for published page rendering)")
    }
    if ($selectors.Contains('MDHarborSample.') -or $selectors.Contains('MDHarborSample.Content.') -or
        $selectors.Contains('MDHarborSample.Content.BilingualLibrary')) {
        [void]$checks.Remove("$runner -Tests MDHarborSample.Content.BilingualLibrary")
    }

    # Source ZIPs only include the public runner subset. Identify developer-only follow-ups in the plan.
    $followUps = foreach ($check in $checks) {
        $script = $check.Split(' ')[0]
        if ($script.EndsWith('.ps1') -and !(Test-Path -LiteralPath (Join-Path $Root $script) -PathType Leaf)) {
            "$check (requires the development checkout)"
        } else {
            $check
        }
    }
    $prefixes = @($selectors | Where-Object { $_.EndsWith('.') })
    $distinct = foreach ($selector in $selectors) {
        $covered = $false
        foreach ($prefix in $prefixes) {
            if ($selector.Length -gt $prefix.Length -and $selector.StartsWith($prefix, [StringComparison]::Ordinal)) {
                $covered = $true
                break
            }
        }
        if (!$covered) { $selector }
    }
    [pscustomobject]@{
        source = $source; baseRef = $BaseRef; paths = $orderedPaths; reasons = $reasons.ToArray()
        selectors = @($distinct | Sort-Object); checks = @($followUps | Sort-Object)
        archives = @('PluginSource', 'PluginWin64', 'SampleSource' | Where-Object { $archives.Contains($_) })
        play = $play; capture = $capture; captureSheets = $renderSheets; fallback = $fallback
    }
}
