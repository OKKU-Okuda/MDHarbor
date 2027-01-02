#requires -Version 5.1
<#
.SYNOPSIS
    Check Skyloom change selection in a temporary Git repository without running UE.
#>
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$timer = [Diagnostics.Stopwatch]::StartNew()
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../../../../..'))
$scripts = '.agents/skills/mdharbordev-workflow/scripts'
$temp = [IO.DirectoryInfo]::new([IO.Path]::GetTempPath())
$name = 'MDHarbor-SkyloomImpact-' + [guid]::NewGuid().ToString('N')
$run = Join-Path $temp.FullName $name
$fixture = Join-Path $run 'Skyloom fixture'
$runner = Join-Path $fixture "$scripts/Test-Skyloom.ps1"
$git = (Get-Command git -CommandType Application | Select-Object -First 1).Source
$utf8 = [Text.UTF8Encoding]::new($false, $true)
$savedGitVariables = @{}
$stats = @{ count = 0 }

function Assert-ImpactCheck([bool] $Condition, [string] $Message) {
    if (!$Condition) { throw $Message }
    ++$stats.count
}

function Assert-ImpactRejection([hashtable] $Options, [string] $Diagnostic) {
    try {
        $null = & $runner -PlanOnly @Options
    } catch {
        if ($_.Exception.Message -match $Diagnostic) {
            ++$stats.count
            return
        }
        throw
    }
    throw "Expected an error matching '$Diagnostic'."
}

function Invoke-ImpactFixtureGit([string[]] $Arguments) {
    $result = & $git -C $fixture @Arguments
    if ($LASTEXITCODE -ne 0) { throw "Could not prepare the fixture with git $($Arguments[0])." }
    $result
}

function Write-ImpactFixture([string] $RelativePath, [string] $Text) {
    $path = Join-Path $fixture $RelativePath
    $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path))
    [IO.File]::WriteAllText($path, $Text, $utf8)
}

if (Test-Path -LiteralPath $run) { throw 'A fresh impact test directory is required.' }
$null = [IO.Directory]::CreateDirectory($fixture)
try {
    # Pin the repository and Git configuration so setup cannot use another index, hooks, or filters.
    foreach ($variable in Get-ChildItem Env:GIT_*) {
        $savedGitVariables[$variable.Name] = $variable.Value
        [Environment]::SetEnvironmentVariable($variable.Name, $null, 'Process')
    }
    $env:GIT_CONFIG_NOSYSTEM = '1'
    $env:GIT_CONFIG_GLOBAL = Join-Path $run 'empty.gitconfig'

    # Use the real registration sources and a guard in place of the build/launch script.
    foreach ($file in 'Test-Skyloom.ps1', 'Get-SkyloomImpact.ps1') {
        $target = Join-Path $fixture "$scripts/$file"
        $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
        Copy-Item -LiteralPath (Join-Path $root "$scripts/$file") -Destination $target
    }
    Write-ImpactFixture "$scripts/Start-Skyloom.ps1" "throw 'The impact fixture attempted to build or launch UE.'"
    foreach ($directory in @('Source/MDHarborSampleTests/Private', 'Source/MDHarborSampleEditor/Private',
        'Plugins/MDHarbor/Source/MDHarborTests/Private', 'Plugins/MDHarbor/Source/MDHarborMcp/Private/Tests',
        'Plugins/MDHarbor/Source/Mermaid/MDHarborMermaidTests/Private')) {
        $target = Join-Path $fixture $directory
        $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
        Copy-Item -LiteralPath (Join-Path $root $directory) -Destination $target -Recurse
    }

    $gameplayPath = 'Source/MDHarborSample/Private/Gameplay/RelayRunner.cpp'
    $gameplayTestPath = 'Source/MDHarborSampleTests/Private/Tests/RelayGameplayTests.cpp'
    $storagePath = 'Plugins/MDHarbor/Source/MDHarbor/Private/Storage/Sheets/MDHarborServiceSheets.cpp'
    $mermaidPath = 'Plugins/MDHarbor/Source/Mermaid/MDHarborMermaid/Private/Preview/SMDHarborMermaidPreview.cpp'
    $depotPath = '.agents/skills/mdharbordev-perforce/scripts/Test-MDHarborPerforce.ps1'
    $sheetPath = 'MDHarborDocs/Skyloom/Sheets/Encounters.en.md'

    # Explicit inputs work before the fixture has a Git repository or Unreal configuration.
    $gameTests = & $runner -Changed -PlanOnly -ChangedPaths $gameplayTestPath
    Assert-ImpactCheck ($gameTests.nullRhi -and !$gameTests.play -and
        'MDHarborSample.Gameplay.Counter' -cin $gameTests.expected) 'An edit to gameplay tests lost the headless gameplay plan.'
    $game = & $runner -Changed -PlanOnly -ChangedPaths @($gameplayPath, $gameplayPath.Replace('/', '\'))
    Assert-ImpactCheck ($game.suite -ceq 'Changed' -and $game.impact.paths.Count -eq 1 -and
        $game.impact.paths[0] -ceq $gameplayPath -and $game.impact.reasons[0].path -ceq $gameplayPath -and
        $game.impact.reasons[0].reason -and
        'MDHarborSample.Gameplay.Counter' -cin $game.expected -and
        'MDHarborSample.Content.SceneBlueprints' -cin $game.expected -and $game.play -and
        !@($game.expected -clike 'MDHarbor.*').Count -and !$game.impact.fallback) `
        'A gameplay source edit lost its targeted plan or triggered plugin-wide verification.'

    $storage = & $runner -Changed -PlanOnly -ChangedPaths $storagePath
    Assert-ImpactCheck ('MDHarbor.Storage.CommitAndConflict' -cin $storage.expected -and
        !@($storage.expected -clike 'MDHarborSample.*').Count -and !$storage.impact.fallback) `
        'A plugin storage edit lost its targeted plan or selected unrelated sample tests.'

    $pluginTestRoot = 'Plugins/MDHarbor/Source/MDHarborTests/Private'
    $tsvTests = & $runner -Changed -PlanOnly -ChangedPaths "$pluginTestRoot/Tables/MDHarborTableTsvTests.cpp"
    Assert-ImpactCheck (($tsvTests.expected -join ',') -ceq 'MDHarbor.Tables.Tsv' -and !$tsvTests.impact.fallback) `
        'An existing test source file selected tests registered in other files.'
    $editorLanguage = & $runner -Changed -PlanOnly -ChangedPaths "$pluginTestRoot/Workspace/MDHarborEditorLanguageTests.cpp"
    Assert-ImpactCheck (($editorLanguage.expected -join ',') -ceq 'MDHarbor.Slate.EditorLanguage' -and
        !$editorLanguage.realPIE -and ($editorLanguage.impact.checks -join ' ') -match '-RealPIE') `
        'An editor language test source edit omitted the separate PIE check or made it automatic.'
    $missingTest = & $runner -Changed -PlanOnly -ChangedPaths "$pluginTestRoot/Tables/RemovedTest.cpp"
    Assert-ImpactCheck ($missingTest.impact.fallback -and 'MDHarbor.Tables.Tsv' -cin $missingTest.expected) `
        'A removed test source file lost its broader coverage.'

    $tsvSource = 'Plugins/MDHarbor/Source/MDHarbor/Private/Tables/MDHarborTableTsv.cpp'
    $tsv = & $runner -Changed -PlanOnly -ChangedPaths $tsvSource
    Assert-ImpactCheck ('MDHarbor.Tables.Tsv' -cin $tsv.expected -and 'MDHarbor.Slate.TableClipboard' -cin $tsv.expected -and
        'MDHarbor.Slate.TableExchange' -cin $tsv.expected -and 'MDHarbor.Document.History' -cnotin $tsv.expected -and
        !@($tsv.expected -clike 'MDHarborSample.*').Count -and !$tsv.play -and !$tsv.impact.fallback) `
        'A TSV implementation edit lost its table coverage or expanded into unrelated document automation.'

    $private = 'Plugins/MDHarbor/Source/MDHarbor/Private'
    $reader = & $runner -Changed -PlanOnly -ChangedPaths "$private/Storage/Loading/MDHarborTextReader.cpp"
    Assert-ImpactCheck ($reader.processes -eq 1 -and 'MDHarbor.Storage.CommitAndConflict' -cin $reader.expected -and
        'MDHarbor.Storage.Loading.Utf8Boundaries' -cin $reader.expected -and 'MDHarbor.Storage.SourceControl.Mercurial' -cin $reader.expected -and
        'MDHarbor.Workspace.FileImport.WindowLifetime' -cin $reader.expected -and !$reader.impact.fallback) `
        'The common text reader also guards conflicts and existing ignore files.'

    $media = & $runner -Changed -PlanOnly -ChangedPaths "$private/UI/Editor/Media/MDHarborImageCache.cpp","$private/UI/Preview/SMDHarborQuickPreview.cpp"
    Assert-ImpactCheck ($media.processes -eq 1 -and !$media.nullRhi -and !$media.impact.fallback -and
        'MDHarbor.Slate.ImageCache' -cin $media.expected -and 'MDHarbor.Slate.PreviewHistory' -cin $media.expected -and
        'MDHarbor.Slate.StagedTableImage' -cin $media.expected -and 'MDHarbor.Storage.CommitAndConflict' -cnotin $media.expected) `
        'Image and preview edits need one rendering process with their related checks.'

    $skill = & $runner -Changed -PlanOnly -ChangedPaths 'Plugins/MDHarbor/.agents/skills/mdharbor-mcp/SKILL.md'
    Assert-ImpactCheck ('MDHarbor.Workspace.Skills.Protection' -cin $skill.expected -and
        ($skill.impact.checks -join ' ') -match 'Get-SkillFingerprints') 'Client skill changes must check both copies and installer protection.'

    $mcp = 'Plugins/MDHarbor/Source/MDHarborMcp/Private'
    $pacing = & $runner -Changed -PlanOnly -ChangedPaths "$scripts/Verification/MDHarborCheckPacing.ps1"
    $pacingChecks = $pacing.impact.checks -join ' '
    Assert-ImpactCheck (!$pacing.processes -and $pacingChecks -match 'Test-McpPacing' -and
        $pacingChecks -match 'Test-ReleasePaths' -and $pacingChecks -match '-Suite Editor' -and
        $pacingChecks -match '-Suite Structure' -and $pacingChecks -match 'Test-SkyloomLinks') `
        'Pacing changes must cover all callers and sample packaging without launching another editor.'

    $pinned = & $runner -Changed -PlanOnly -ChangedPaths "$scripts/Verification/Connect-MDHarborCheck.ps1",
        "$scripts/Verification/MDHarborCheckPacing.ps1",'.agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1'
    $liveChecks = @($pinned.impact.checks | Where-Object { $_ -match 'Invoke-MDHarborLiveChecks\.ps1' })
    # The minimal fixture does not ship the live runner. Preserve the development-only suffix.
    Assert-ImpactCheck ($liveChecks.Count -eq 1 -and $liveChecks[0] -ceq
        "$scripts/Verification/Invoke-MDHarborLiveChecks.ps1 -Suite Full (requires the development checkout)" -and
        ($pinned.impact.checks -join ' ') -match 'Test-SkyloomRunner') 'Run all five stages only once after a shared client change.'

    $api = & $runner -Changed -PlanOnly -ChangedPaths "$mcp/Structure/MDHarborStructureToolset.cpp","$mcp/Library/MDHarborLibraryWrites.cpp"
    $live = $api.impact.checks -join ' '
    Assert-ImpactCheck ($api.processes -eq 1 -and 'MDHarbor.Mcp.VerificationPacing' -cin $api.expected -and
        $live -match '-Suite Structure' -and $live -match '-Suite Library') 'MCP structure and library edits must exercise the live APIs.'

    $tools = & $runner -Changed -PlanOnly -ChangedPaths "$scripts/Test-Skyloom.ps1","$scripts/Verification/Invoke-MDHarborChecks.ps1"
    $commands = $tools.impact.checks -join ' '
    Assert-ImpactCheck (!$tools.processes -and $commands -match 'Test-SkyloomRunner' -and $commands -match 'Test-SkyloomImpact' -and
        $commands -match 'Test-SkyloomCleanup' -and $commands -match '-Suite Editor') 'A runner edit must suggest its own regression checks.'

    $routePaths = @('Source/MDHarborSampleTests/Private/Tests/RelayCourseProof.cpp',
        'Source/MDHarborSampleTests/Private/Tests/RelayCourseProof.h')
    foreach ($path in $routePaths) {
        $proof = & $runner -Changed -PlanOnly -ChangedPaths $path 6>$null
        Assert-ImpactCheck ($proof.play -and $proof.capture -and !$proof.keepViewport -and
            !$proof.expected.Count -and $proof.processes -eq 1 -and !$proof.impact.fallback) `
            "A route driver edit did not select one full route with temporary captures: $path"
    }
    # Check the actual changed-path plan against the route log contract without starting a worker.
    & {
        $proof = . $runner -Changed -PlanOnly -ChangedPaths $routePaths[0] 6>$null
        $captureId = '0123456789ABCDEF0123456789ABCDEF'
        $steps = @(0..19 | ForEach-Object { "Skyloom: passed step $_ at V() after 1.00s" })
        foreach ($stepCount in 20,19) {
            $lines = @("Skyloom: shots $captureId") + $steps[0..($stepCount - 1)] + 'Skyloom: PASS. Route complete. Captures 7.'
            $log = [IO.StringReader]::new(($lines -join "`n"))
            try {
                $readback = Read-SkyloomLog $log $true $proof ([Diagnostics.Stopwatch]::StartNew()) 6>$null
            } catch {
                if ($stepCount -ne 19 -or $_.Exception.Message -notlike 'Incomplete Skyloom route*') { throw }
                ++$stats.count
                continue
            } finally {
                $log.Dispose()
            }
            Assert-ImpactCheck ($stepCount -eq 20 -and $readback.captureId -ceq $captureId) `
                'A temporary capture must verify every stage, including the final portrait.'
        }
    }

    $reviewScript = "$scripts/Verification/Test-MDHarborReviewWorkflow.ps1"
    $showcasePaths = @("$pluginTestRoot/Support/MDHarborShowcaseCapture.cpp", "$pluginTestRoot/Support/MDHarborShowcaseCapture.h",
        "$pluginTestRoot/Support/MDHarborShowcaseHover.cpp", "$pluginTestRoot/Support/MDHarborShowcaseLinks.cpp")
    $workflowPath = "$pluginTestRoot/Workspace/MDHarborWorkflowTests.cpp"
    foreach ($path in ($showcasePaths + $workflowPath)) {
        $review = & $runner -Changed -PlanOnly -ChangedPaths $path 6>$null
        Assert-ImpactCheck (!$review.processes -and !$review.play -and !$review.capture -and !$review.keepViewport -and
            @($review.impact.checks -clike "$reviewScript -Culture ja -Showcase -VerifyOnly*").Count -eq 1 -and
            @($review.impact.checks -clike "$reviewScript -Culture en -Showcase -VerifyOnly*").Count -eq 1) `
            "An isolated review edit omitted a verification language or scheduled ordinary UE automation: $path"
        if ($path -ceq $workflowPath) {
            $ordinaryReview = @($review.impact.checks | Where-Object {
                $_ -clike "$reviewScript*" -and $_ -cnotmatch '\s-(?:Showcase|PrepareOnly)(?:\s|$)'
            })
            Assert-ImpactCheck ($ordinaryReview.Count -gt 0) 'A workflow test edit omitted the ordinary review check.'
        }
    }

    $capturedMix = & $runner -Changed -PlanOnly -ChangedPaths $routePaths[0],$storagePath,$showcasePaths[0] 6>$null
    Assert-ImpactCheck ($capturedMix.processes -eq 2 -and $capturedMix.play -and $capturedMix.capture -and
        !$capturedMix.keepViewport -and !$capturedMix.keepSheets -and 'MDHarbor.Storage.CommitAndConflict' -cin $capturedMix.expected -and
        @($capturedMix.impact.checks -clike "$reviewScript -Culture * -Showcase -VerifyOnly*").Count -eq 2) `
        'Mixing route, automation and review edits lost coverage or retained temporary captures.'

    # One shared Slate worker must actually render the pages, even when a prefix covers the test.
    $pageTest = "$pluginTestRoot/Workspace/MDHarborPublishedSheetTests.cpp"
    $pages = & $runner -Changed -PlanOnly -ChangedPaths $pageTest,$sheetPath,'Experimental/Unclassified.cpp' 6>$null
    Assert-ImpactCheck ($pages.captureSheets -and !$pages.keepSheets -and $pages.processes -eq 2 -and
        'MDHarbor.Slate.PublishedSheets' -cin $pages.expected -and 'MDHarbor.Slate.PublishedSheets' -cnotin $pages.withoutFixture -and
        !@($pages.impact.checks -clike '*-Tests MDHarbor.Slate.PublishedSheets*').Count) `
        'A mixed selection skipped the public sheet fixture or scheduled an extra renderer.'

    $distribution = & $runner -Changed -PlanOnly -ChangedPaths "$scripts/Distribution/New-SampleArchive.ps1" 6>$null
    $archiveChecks = "$scripts/Tests/Distribution/Test-ReleaseArchives.ps1"
    Assert-ImpactCheck (!$distribution.processes -and
        ($distribution.impact.archives -join ',') -ceq 'SampleSource' -and
        @($distribution.impact.checks -clike "$scripts/Tests/Distribution/Test-ReleasePaths.ps1*").Count -eq 1 -and
        @($distribution.impact.checks -clike "$archiveChecks -TreeOnly*").Count -eq 1 -and
        @($distribution.impact.checks -clike "$archiveChecks -Directory *<verified package directory>*").Count -eq 1) `
        'A sample archive change omitted path, source tree or packaged archive verification.'

    $readmeImage = 'Docs/Images/EdgeIcons.png'
    $payloadPath = "$scripts/Distribution/SamplePayload.txt"
    $withoutPayload = & $runner -Changed -PlanOnly -ChangedPaths $readmeImage 6>$null
    Assert-ImpactCheck (($withoutPayload.impact.archives -join ',') -ceq 'SampleSource' -and
        @($withoutPayload.impact.checks -clike "$archiveChecks -TreeOnly*").Count -eq 1) `
        'Missing sample manifest did not retain sample ZIP and committed tree review.'
    Write-ImpactFixture $payloadPath ([IO.File]::ReadAllText((Join-Path $root $payloadPath), $utf8))

    $allArchives = 'PluginSource,PluginWin64,SampleSource'
    $archiveCases = @(
        @{ path = 'README.md'; archives = 'SampleSource' }
        @{ path = 'Plugins/MDHarbor/README_ja.md'; archives = $allArchives }
        @{ path = 'Docs/Distribution-ja.md'; archives = 'SampleSource' }
        @{ path = $readmeImage; archives = 'SampleSource' }
        @{ path = 'Docs/Images/Unreviewed.png'; archives = '' }
        @{ path = 'Plugins/MDHarbor/.gitignore'; archives = 'PluginSource,SampleSource' }
        @{ path = 'Plugins/MDHarbor/.gitattributes'; archives = $allArchives }
        @{ path = 'Plugins/MDHarbor/.github/ISSUE_TEMPLATE/bug_report.md'; archives = '' }
        @{ path = 'MDHarborDocs/.mdharbor_templates/Specs/GameFeature.json'; archives = 'SampleSource' }
        @{ path = "$scripts/Distribution/New-SourceArchive.ps1"; archives = $allArchives }
        @{ path = "$scripts/Distribution/New-BinaryArchive.ps1"; archives = 'PluginWin64' }
        @{ path = "$scripts/Distribution/New-ReleaseDraft.ps1"; archives = '' }
        @{ path = "$scripts/Tests/Distribution/Test-SourceArchive.ps1"; archives = 'SampleSource' }
        @{ path = $payloadPath; archives = 'SampleSource' }
        @{ path = $gameplayPath; archives = 'SampleSource' }
        @{ path = $sheetPath; archives = 'SampleSource' }
    )
    foreach ($case in $archiveCases) {
        $packagePlan = & $runner -Changed -PlanOnly -ChangedPaths $case.path 6>$null
        $reason = $packagePlan.impact.reasons[0]
        Assert-ImpactCheck (($packagePlan.impact.archives -join ',') -ceq $case.archives -and
            ($reason.archives -join ',') -ceq $case.archives -and $reason.archiveReason) `
            "Unexpected archive selection for $($case.path): $($packagePlan.impact.archives -join ',')."
    }

    $readmePlan = & $runner -Changed -PlanOnly -ChangedPaths 'README.md','Docs/Distribution-ja.md',$readmeImage 6>$null
    $readmeLinks = "$scripts/Tests/Distribution/Test-ReadmeLinks.ps1"
    $versionCheck = "$scripts/Distribution/Sync-ReleaseVersion.ps1"
    Assert-ImpactCheck (!$readmePlan.processes -and ($readmePlan.impact.archives -join ',') -ceq 'SampleSource' -and
        @($readmePlan.impact.checks -clike "$readmeLinks*").Count -eq 1 -and
        @($readmePlan.impact.checks -clike "$versionCheck*").Count -eq 1) `
        'README and download documentation lost their separate link or version checks.'
    foreach ($page in 'Docs/Troubleshooting-ja.md', 'Docs/Troubleshooting/Tables.md') {
        $topic = & $runner -Changed -PlanOnly -ChangedPaths $page 6>$null
        Assert-ImpactCheck (!$topic.processes -and @($topic.impact.checks -clike "$readmeLinks*").Count -eq 1 -and
            @($topic.impact.checks -clike "$scripts/Tests/Workflows/Test-DevelopmentRules.ps1*").Count -eq 1) `
            "Missing troubleshooting page or incoming skill link checks for $page."
    }
    $linksOnly = & $runner -Changed -PlanOnly -ChangedPaths 'Docs/Distribution-ja.md',$readmeImage 6>$null
    Assert-ImpactCheck (!$linksOnly.processes -and @($linksOnly.impact.checks -clike "$readmeLinks*").Count -eq 1 -and
        !@($linksOnly.impact.checks -clike "$versionCheck*").Count) 'Download documentation omitted link verification.'
    foreach ($path in 'Config/DefaultGame.ini', 'Plugins/MDHarbor/MDHarbor.uplugin', 'Plugins/MDHarbor/CHANGELOG.md') {
        $versionPlan = & $runner -Changed -PlanOnly -ChangedPaths $path 6>$null
        Assert-ImpactCheck (@($versionPlan.impact.checks -clike "$versionCheck*").Count -eq 1) "Release version check missing for $path."
    }
    $unreviewed = & $runner -Changed -PlanOnly -ChangedPaths 'Docs/Images/Unreviewed.png' 6>$null
    Assert-ImpactCheck (@($unreviewed.impact.checks -clike "$archiveChecks -TreeOnly*").Count -eq 1 -and
        !@($unreviewed.impact.checks -clike "$archiveChecks -Directory*").Count) `
        'An unlisted image needs a committed tree check without a packaged archive comparison.'

    $github = '.agents/skills/mdharbordev-github/scripts'
    $githubPaths = @('.github/workflows/checks.yml', '.github/workflows/verify-release.yml',
        "$github/Test-GitHubRepository.ps1", "$github/Test-GitHubChecks.ps1", "$github/Test-PublishedRelease.ps1")
    foreach ($path in $githubPaths + @('.agents/skills/mdharbordev-github-visual-qa/references/preview.png',
        '.agents/skills/mdharbordev-first-visit/references/index.json', '.agents/skills/mdharbordev-workflow/references/sample.ini')) {
        $githubPlan = & $runner -Changed -PlanOnly -ChangedPaths $path 6>$null
        Assert-ImpactCheck (!$githubPlan.processes -and !$githubPlan.impact.archives.Count -and
            !@($githubPlan.impact.checks -clike "$archiveChecks*").Count -and
            ($path -cnotin $githubPaths -or @($githubPlan.impact.checks -clike "$github/Test-GitHubWorkflow.ps1*").Count -eq 1)) `
            "A GitHub-only edit scheduled an unrelated package or UE check: $path"
    }

    $rulesCheck = "$scripts/Tests/Workflows/Test-DevelopmentRules.ps1"
    $copiesCheck = "$scripts/Tests/Workflows/Test-SkillCopies.ps1"
    $releaseScripts = '.agents/skills/mdharbordev-release-review/scripts'
    $rulePaths = @('AGENTS.md', 'CLAUDE.md', 'Docs/CodingStandards.md', 'Docs/Verification-ja.md',
        '.codex/agents/md_worker.toml', '.codex/config.example.toml', '.agents/skills/mdharbordev-workflow/references/editor.md',
        '.agents/skills/mdharbordev-github/SKILL.md', '.agents/skills/mdharbordev-perforce/SKILL.md', $rulesCheck)
    $copyPaths = @("$releaseScripts/Sync-SkillCopies.ps1", "$releaseScripts/SkillCopies.ps1",
        "$releaseScripts/Get-SkillFingerprints.ps1", $copiesCheck)

    foreach ($path in $rulePaths + $copyPaths) {
        $focused = if ($path -cin $rulePaths) { $rulesCheck } else { $copiesCheck }
        $toolPlan = & $runner -Changed -PlanOnly -ChangedPaths $path
        Assert-ImpactCheck (!$toolPlan.processes -and !$toolPlan.impact.fallback -and
            @($toolPlan.impact.checks -clike "$focused*").Count -eq 1) "Missing focused workflow check for $path."
        if ($path -cin $copyPaths) {
            Assert-ImpactCheck (@($toolPlan.impact.checks -clike "$releaseScripts/Get-SkillFingerprints.ps1*").Count -eq 1) "Missing or repeated fingerprint check for $path."
        }
    }

    $combinedTools = & $runner -Changed -PlanOnly -ChangedPaths ($rulePaths + $copyPaths)
    foreach ($focused in $rulesCheck, $copiesCheck, "$releaseScripts/Get-SkillFingerprints.ps1", "$github/Test-GitHubWorkflow.ps1") {
        Assert-ImpactCheck (@($combinedTools.impact.checks -clike "$focused*").Count -eq 1) "Missing or repeated check for $focused."
    }

    $mixed = & $runner -Changed -PlanOnly -ChangedPaths $gameplayPath,$storagePath -Repeat 2
    $union = @(($game.expected + $storage.expected) | Sort-Object -Unique)
    Assert-ImpactCheck (($mixed.expected -join "`n") -ceq ($union -join "`n") -and !$mixed.nullRhi -and
        $mixed.processes -eq (2 * ([int]$mixed.play + 1)) -and !$mixed.impact.fallback -and
        ($mixed.impact.archives -join ',') -ceq $allArchives) `
        'A mixed change did not merge distinct tests into one automation worker per repeat.'

    $all = & $runner -PlanOnly -Suite Automation -IncludePlugin
    $unknown = & $runner -Changed -PlanOnly -ChangedPaths 'Experimental/Unclassified.cpp'
    Assert-ImpactCheck ($unknown.impact.fallback -and $unknown.play -and
        ($unknown.impact.archives -join ',') -ceq $allArchives -and
        ($unknown.expected -join "`n") -ceq ($all.expected -join "`n") -and $unknown.processes -eq 2) `
        'An unknown source path omitted required automation or standalone play.'

    $docs = & $runner -Changed -PlanOnly -ChangedPaths @('Docs/Verification-ja.md', $sheetPath)
    Assert-ImpactCheck ($docs.processes -eq 0 -and !$docs.expected.Count -and !$docs.impact.fallback -and
        ($docs.impact.checks -join ' ') -match 'Test-SkyloomLinks') `
        'A document-only edit either scheduled UE or omitted the reference check.'
    $catalog = & $runner -Changed -PlanOnly -ChangedPaths "$scripts/Localization/MDHarbor.tsv"
    Assert-ImpactCheck ($catalog.processes -eq 0 -and ($catalog.impact.checks -join ' ') -match 'Compile-Localization\.ps1 -Check') `
        'A localization catalog edit omitted its compiler check or scheduled UE.'
    $empty = & $runner -Changed -PlanOnly -ChangedPaths @()
    Assert-ImpactCheck ($empty.processes -eq 0 -and !$empty.impact.paths.Count -and !$empty.impact.archives.Count) `
        'An empty explicit change list scheduled UE or ZIPs.'
    $zeroRun = & $runner -Changed -ChangedPaths 'Docs/Verification-ja.md' 6>$null
    Assert-ImpactCheck ($zeroRun.status -ceq 'NoUESelected' -and $zeroRun.tests -eq 0 -and $null -eq $zeroRun.passed) `
        'A zero-process plan did not report the absence of UE results.'

    $included = & $runner -Changed -PlanOnly -ChangedPaths 'Docs/Verification-ja.md' -IncludePlugin
    $plugin = & $runner -PlanOnly -Suite Plugin
    Assert-ImpactCheck (($included.expected -join "`n") -ceq ($plugin.expected -join "`n") -and $included.processes -eq 1) `
        'IncludePlugin failed to add plugin automation to a document-only plan.'

    $optional = & $runner -Changed -PlanOnly -ChangedPaths $mermaidPath,$depotPath,$sheetPath
    foreach ($plan in $unknown,$optional,$included) {
        Assert-ImpactCheck (!$plan.mermaid -and !$plan.realPIE -and !$plan.capture -and !$plan.captureSheets -and
            !@($plan.expected -clike 'MDHarbor.Renderer.Mermaid.*').Count -and
            !@($plan.expected -clike 'MDHarborPerforce.*').Count) `
            'Changed mode implicitly made an opt-in verification mandatory.'
    }
    $manual = $optional.impact.checks -join ' '
    Assert-ImpactCheck ($manual -match 'Mermaid' -and $manual -match 'Perforce') `
        'The changed plan omitted separate Mermaid or Perforce verification.'
    $depotTest = & $runner -Changed -PlanOnly -ChangedPaths "$pluginTestRoot/Workspace/MDHarborPerforceOpenSheetTests.cpp"
    Assert-ImpactCheck ($depotTest.processes -eq 0 -and ($depotTest.impact.checks -join ' ') -match 'Test-MDHarborPerforce\.ps1 -Suite Full') `
        'The live provider fixture edit omitted the isolated verification or scheduled ordinary UE automation.'

    $privateRoot = 'Plugins/MDHarbor/Source/MDHarbor/Private'
    $windowRevision = "$privateRoot/UI/Window/Revision"
    $storageRevision = "$privateRoot/Storage/Revision"
    $fetchPaths = @("$windowRevision/SMDHarborWindowSync.cpp", "$windowRevision/SMDHarborWindowUpdateActions.cpp",
        "$windowRevision/SMDHarborWindowCheckOnOpen.cpp", "$windowRevision/MDHarborSheetSync.h",
        "$storageRevision/MDHarborPerforceSync.h", "$storageRevision/MDHarborProviderStatus.h",
        "$storageRevision/MDHarborServiceRevision.cpp", "$storageRevision/MDHarborFileReservation.cpp",
        "$storageRevision/MDHarborFileReservation.h")
    $quickPaths = @("$privateRoot/Storage/SourceControl/MDHarborIgnoreRules.cpp",
        "$windowRevision/SMDHarborWindowProbe.cpp", 'MDHarborDocs/p4ignore.txt')

    foreach ($path in $fetchPaths + $quickPaths) {
        $suite = if ($path -cin $fetchPaths) { 'Full' } else { 'Quick' }
        $providerPlan = & $runner -Changed -PlanOnly -ChangedPaths $path
        $providerChecks = @($providerPlan.impact.checks -clike "$depotPath*")

        Assert-ImpactCheck ($providerChecks.Count -eq 1 -and $providerChecks[0] -clike "$depotPath -Suite $suite*" -and
            !@($providerPlan.expected -clike 'MDHarborPerforce.*').Count) "Incorrect isolated Perforce selection for $path."
        if ($path.EndsWith('.h')) {
            Assert-ImpactCheck ($providerPlan.impact.fallback -and $providerPlan.play -and
                ($providerPlan.expected -join ',') -ceq ($all.expected -join ',')) "Header fallback narrowed for $path."
        } elseif ($path.EndsWith('.cpp')) {
            Assert-ImpactCheck (!$providerPlan.impact.fallback -and 'MDHarbor.Workspace.Updates.SingleFilePolicy' -cin $providerPlan.expected) "Lost targeted coverage for $path."
        }
    }

    $combinedProvider = & $runner -Changed -PlanOnly -ChangedPaths ($fetchPaths + $quickPaths)
    Assert-ImpactCheck (@($combinedProvider.impact.checks -clike "$depotPath*").Count -eq 1 -and
        @($combinedProvider.impact.checks -clike "$depotPath -Suite Full*").Count -eq 1 -and
        @($combinedProvider.impact.checks -clike "$scripts/Tests/SourceControl/Test-SourceControl.ps1*").Count -eq 1) `
        'Combined fetch and ignore changes must keep the source control check and only one isolated Full suite.'

    $harness = & $runner -Changed -PlanOnly -ChangedPaths $depotPath,"$scripts/Verification/Test-MDHarborReviewWorkflow.ps1",'.gitignore'
    $followUps = $harness.impact.checks -join ' '
    Assert-ImpactCheck (!$harness.processes -and $followUps -match 'Test-MDHarborPerforce\.ps1 -Suite Full' -and
        $followUps -notmatch '-Suite Quick' -and $followUps -match 'Test-MDHarborReviewWorkflow\.ps1 -PrepareOnly' -and
        $followUps -match '-Culture ja' -and $followUps -match '-Culture en' -and $followUps -match 'requires the development checkout') `
        'An isolated fixture change missed the actual harness, duplicated Quick, or advertised an unavailable ZIP helper.'

    $full = & $runner -PlanOnly -Suite Full
    $legacy = & $runner -PlanOnly -IncludePlugin -Capture -CaptureSheets
    $selected = & $runner -PlanOnly -Tests 'MDHarborSample.Gameplay.Counter'
    Assert-ImpactCheck ($full.capture -and $full.captureSheets -and $full.play -and $full.processes -eq 2 -and
        ($full.expected -join "`n") -ceq ($legacy.expected -join "`n") -and
        ($selected.expected -join ',') -ceq 'MDHarborSample.Gameplay.Counter' -and $selected.nullRhi) `
        'Named, legacy, or exact-name selection changed outside Changed mode.'

    Assert-ImpactRejection @{ Changed = $true; Suite = 'Quick' } 'Suite'
    Assert-ImpactRejection @{ Changed = $true; Tests = @('MDHarborSample.Gameplay.Counter') } 'Tests'
    Assert-ImpactRejection @{ Changed = $true; ChangedPaths = @($gameplayPath); BaseRef = 'HEAD' } 'BaseRef|ChangedPaths'
    Assert-ImpactRejection @{ BaseRef = 'HEAD' } 'Changed'
    Assert-ImpactRejection @{ Changed = $true; ChangedPaths = @('../Outside.cpp') } 'repository-relative'

    $committed = 'Docs/Committed note.md'
    $staged = 'Docs/Restored after staging.md'
    $unstaged = 'Docs/Unstaged note.md'
    $deleted = 'Docs/Deleted note.md'
    $renamed = 'Docs/Renamed gameplay code.md'
    $new = 'Docs/Untracked ' + [char]0x65E5 + ' note.md'
    Write-ImpactFixture '.gitignore' '.local/'
    foreach ($path in $committed,$staged,$unstaged,$deleted,$gameplayPath) { Write-ImpactFixture $path "Initial $path" }
    Invoke-ImpactFixtureGit @('init', '--quiet', '--template=')
    Invoke-ImpactFixtureGit @('config', '--local', 'core.autocrlf', 'false')
    Invoke-ImpactFixtureGit @('add', '--all')
    Invoke-ImpactFixtureGit @('-c', 'user.name=Impact Fixture', '-c', 'user.email=impact@localhost',
        'commit', '--quiet', '--message', 'Fixture baseline')
    $base = Invoke-ImpactFixtureGit @('rev-parse', 'HEAD')
    Write-ImpactFixture $committed 'Edit committed after the baseline.'
    Invoke-ImpactFixtureGit @('add', '--', $committed)
    Invoke-ImpactFixtureGit @('-c', 'user.name=Impact Fixture', '-c', 'user.email=impact@localhost',
        'commit', '--quiet', '--message', 'Committed delta')

    $clean = & $runner -Changed -PlanOnly
    Assert-ImpactCheck ($clean.processes -eq 0 -and !$clean.impact.paths.Count) 'A clean HEAD scheduled verification.'
    Assert-ImpactRejection @{ Changed = $true; BaseRef = 'refs/heads/no-impact-fixture-branch' } 'ref|revision|baseline'

    Invoke-ImpactFixtureGit @('mv', '--', $gameplayPath, $renamed)
    Invoke-ImpactFixtureGit @('rm', '--quiet', '--', $deleted)
    Write-ImpactFixture $staged 'Staged contents.'
    Invoke-ImpactFixtureGit @('add', '--', $staged)
    Write-ImpactFixture $staged "Initial $staged"
    Write-ImpactFixture $unstaged 'Unstaged edit.'
    Write-ImpactFixture $new 'Untracked Unicode file.'
    Write-ImpactFixture '.local/Ignored note.md' 'Ignored untracked file.'

    $local = & $runner -Changed -PlanOnly
    $basePlan = & $runner -Changed -PlanOnly -BaseRef $base
    $localPaths = @($staged,$unstaged,$deleted,$gameplayPath,$renamed,$new)
    Assert-ImpactCheck ((($local.impact.paths | Sort-Object) -join "`n") -ceq (($localPaths | Sort-Object) -join "`n") -and
        'MDHarborSample.Gameplay.Counter' -cin $local.expected) `
        'Local collection lost a Git state or a rename side, or included an ignored path.'
    Assert-ImpactCheck ((($basePlan.impact.paths | Sort-Object) -join "`n") -ceq
        ((($localPaths + $committed) | Sort-Object) -join "`n")) 'BaseRef failed to combine committed and local paths.'

    [pscustomobject]@{ passed = $true; checks = $stats.count; elapsedMs = $timer.ElapsedMilliseconds }
} finally {
    foreach ($variable in 'GIT_CONFIG_NOSYSTEM','GIT_CONFIG_GLOBAL') {
        [Environment]::SetEnvironmentVariable($variable, $null, 'Process')
    }
    foreach ($entry in $savedGitVariables.GetEnumerator()) {
        [Environment]::SetEnvironmentVariable($entry.Key, $entry.Value, 'Process')
    }

    $item = Get-Item -LiteralPath $run -Force
    if ($item.Name -cne $name -or $item.Parent.FullName.TrimEnd('\', '/') -ine $temp.FullName.TrimEnd('\', '/') -or
        $item.Attributes -band [IO.FileAttributes]::ReparsePoint -or
        @(Get-ChildItem -LiteralPath $run -Attributes ReparsePoint -Recurse -Force).Count) {
        throw 'Unexpected temporary directory. The impact fixture has been left untouched.'
    }
    Remove-Item -LiteralPath $item.FullName -Recurse -Force
}
