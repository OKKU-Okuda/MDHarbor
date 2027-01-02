# Install and distribute MDHarbor

[日本語](Distribution-ja.md) · [Home](../README.md) · [Verification](Verification.md)

## Choose a package

See the [download table](../README.md#install-mdharbor) for the editor build ID and exact ZIP filenames.

| Goal | Archive | Entry point |
| --- | --- | --- |
| Use a matching Win64 editor build | Prebuilt plugin for Win64 | `MDHarbor/MDHarbor.uplugin` |
| Install in an existing UE 5.9 C++ project | Plugin source | `MDHarbor/MDHarbor.uplugin` |
| Explore the editor with a playable game | Sample source with plugin | Follow the [English launch steps](../README.md#open-the-project) in `MDHarborSample/README.md`. |
| Study how the art, level and documents were made | The sample archive | `Source/`, `MDHarborDocs/` and `.agents/skills/mdharbordev-workflow/scripts/` |

The source packages require UE 5.9 and a C++ toolchain. The sample already includes the plugin. For an existing project, close the editor and extract the plugin so the descriptor is at `Plugins/MDHarbor/MDHarbor.uplugin`.

For the prebuilt version, compare `BuildId` in the project's `Plugins/MDHarbor/Binaries/Win64/UnrealEditor.modules` with the value in your UE installation's `Engine/Binaries/Win64/UnrealEditor.modules`. If they differ, move the prebuilt plugin folder aside and extract the source version. For the source version, build the project's Editor target.

## Package contents

- Keep the complete editor plugin under [Plugins/MDHarbor](../Plugins/MDHarbor). Keep development-only generation commands in the sample editor module.
- [Skyloom](../MDHarborDocs/Skyloom) documents the game. [Skyloom Engineering](../MDHarborDocs/SkyloomEngineering) links the design to its implementation. [Workshop](../MDHarborDocs/Workshop) is a separate editing exercise. The sample carries no production project history, playable maps or private documents from another project.
- Build the standalone plugin first. Verify its archive against the plugin tree and import the exact payload into the sample ZIP. Only selected, committed sample files can enter the archive.
- The plugin ships four [project skills](../Plugins/MDHarbor/Docs/en/Skills.md) named `mdharbor-*`. The repository mirrors them at the root. Development skills named `mdharbordev-*` stay at the root. The sample ZIP includes only the scripts it needs from the development tools.
- Keep user settings, connection data, drafts, build products, logs and local MCP auto-start settings out of the archives.
- The SVG geometry stays white for UE tinting. A browser style gives each symbol a visible color. The [Edge contact sheet](Images/EdgeIcons.png) shows all 95 symbols, including the anchor. The plugin browser uses the [128 px icon](../Plugins/MDHarbor/Resources/Icon128.png).

The repository and sample ZIP include a [walkthrough with chapters](Showcase/README.md) in `Docs/Showcase`. The two standalone plugin archives omit the game and videos. If Windows restricts downloaded scripts, [verify the ZIP](Verification.md) and inspect its contents first. A manual editor build also works without changing execution policy.

## Build local archives

The [reviewed payload list](../.agents/skills/mdharbordev-workflow/scripts/Distribution/SamplePayload.txt) selects the game assets, sheets, attachments and files under `Docs`. The release check rejects committed files under `Docs/`, `MDHarborDocs/` or `Content/Skyloom/` that are missing from this list, except for approved library settings, templates and the development guide `Docs/CodingStandards.md`. The guide links to development skills and stays in Git only. Keep working images and private notes under `.local/`. Review each file and its provenance before adding a new entry. The Windows launcher uses CRLF in the archive.

Use PowerShell at the root of the clean, committed sample repository. A downloaded ZIP has no Git history. Before tagging a release, review `git ls-tree -r --name-only HEAD` as well. The tag exposes the whole commit, including files omitted from the ZIPs.

To bump a release in the repository, edit `VersionName` and the integer `Version` in `Plugins/MDHarbor/MDHarbor.uplugin`. Run `Sync-ReleaseVersion.ps1` below with `-Apply` to update project settings, the changelog title and both pairs of English and Japanese READMEs. If the target editor changes, pass its verified `BuildId` via `-EditorBuild`. Write the changelog entry, review and commit the changes, then run these checks.

```powershell
& .\.agents\skills\mdharbordev-workflow\scripts\Development\Test-Workspace.ps1
& .\.agents\skills\mdharbordev-workflow\scripts\Distribution\Sync-ReleaseVersion.ps1
& .\.agents\skills\mdharbordev-workflow\scripts\Tests\Distribution\Test-ReadmeLinks.ps1
& .\.agents\skills\mdharbordev-workflow\scripts\Tests\Distribution\Test-ReleaseArchives.ps1 -TreeOnly
$plugin = & .\.agents\skills\mdharbordev-workflow\scripts\Distribution\New-SourceArchive.ps1 -OutputDirectory .\Packages
$sample = & .\.agents\skills\mdharbordev-workflow\scripts\Distribution\New-SampleArchive.ps1 -ArchivePath $plugin.archive -OutputDirectory .\Packages
$sample | Select-Object version, files, pluginFiles, assets, verified
& .\.agents\skills\mdharbordev-workflow\scripts\Tests\Distribution\Test-ReadmeLinks.ps1 -SampleArchivePath $sample.archive
$release = './.agents/skills/mdharbordev-workflow/scripts/Distribution'
$binary = & "$release/New-BinaryArchive.ps1" -BuildRoot D:\MDHarborBuild -ArchivePath $plugin.archive -OutputDirectory ./Packages
& "$release/Sync-ReleaseVersion.ps1" -EditorBuild $binary.editorBuild
& "$release/New-ReleaseDraft.ps1" -Directory ./Packages
```

Existing ZIPs and checksum files are protected. Use another directory within `Packages` to repeat the process. Every ZIP has a matching `.sha256` file. Checks include decompression, content hashes, UE asset and localization headers, attachment declarations and common patterns for credentials and private paths.

## Before a public release

1. Open the sample from a new extraction and run the [verification steps](Verification.md).
2. Review the document text, images, binary provenance, authorship and notices. Automated checks are aids to review and cannot establish ownership or guarantee that all private data was detected.
3. Use the standalone ZIP when the agreed scope covers only the plugin. Publishing the sample or a repository with history is a separate decision.

The scripts create local files. They do not add remotes, create tags, push a branch or publish a release.

## GitHub Releases

Use `MDHarborBuild` at the root of a writable fixed drive for `-BuildRoot`. Replace `D:` with your drive. This keeps private checkout paths out of the binaries. Each run leaves an isolated directory for inspection.

`New-BinaryArchive.ps1` extracts the verified plugin ZIP into a fresh folder and runs UE 5.9 `RunUAT BuildPlugin` for the Win64 editor. It compares the build ID with the installed engine, checks each support file, then packages the source, modules, localization, documentation and skills. Symbols, intermediate products and the optional Mermaid runtime stay local.

`New-ReleaseDraft.ps1` checks all three archives and their SHA-256 receipts offline by default. It compares the sample and Win64 plugin payloads with the source archive and checks the inputs and file list against one Git commit. Only after authorization and an existing `vX.Y.Z` tag on GitHub at the reviewed commit, use `-Upload` to attach the six files to a new draft via GitHub CLI. Publish separately on GitHub. The read-only [MDHarbor release audit](https://github.com/OKKU-Okuda/MDHarbor/actions/workflows/verify-release.yml) workflow checks the downloaded hashes and layouts on publication or manual dispatch. The local UE machine needs no GitHub runner.

When rechecking an older release manually, use a trusted workflow revision from that release and enter the matching tag. The expected image and icon hashes can change between releases.
