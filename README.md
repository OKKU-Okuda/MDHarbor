# MDHarbor

<img align="right" src="Plugins/MDHarbor/Resources/Icon128.png" width="88" height="88" alt="MDHarbor">

[日本語](README_ja.md) · **[Releases](https://github.com/OKKU-Okuda/MDHarbor/releases)** · [Installation](Plugins/MDHarbor/README.md) · [Editor guide](Plugins/MDHarbor/Docs/en/Guide.md) · [Changelog](Plugins/MDHarbor/CHANGELOG.md)

**MDHarbor is a Markdown editor plugin for Unreal Engine 5.9.** Follow a link from a design note to a Blueprint function or C++ property. From the Content Browser, right-click an asset to return to the exact line that mentions it.

Edit text and tables in place, resize images by dragging, or switch to Markdown source with **Ctrl+E**. Your files stay readable outside Unreal. With Git or Perforce connected, MDHarbor checks for updates when you open a sheet.

**23-second GIF loop** · [Download the full demo](https://github.com/OKKU-Okuda/MDHarbor/raw/refs/heads/main/Docs/Showcase/MDHarbor.en.mp4) (70s, silent, 1080p MP4, 21 MB) · [Chapters](Docs/Showcase/README.md)

[![Link a property and a function, add an image and a Mermaid diagram, save, then open the sheet from an asset and inspect the links and Git status.](Docs/Showcase/MDHarbor.en.gif)](https://github.com/OKKU-Okuda/MDHarbor/raw/refs/heads/main/Docs/Showcase/MDHarbor.en.mp4)

## Install MDHarbor

Before downloading, check `BuildId` in your UE 5.9 installation's `Engine/Binaries/Win64/UnrealEditor.modules`. If it is `61469031`, the prebuilt Win64 plugin needs no local build.

| Use case | ZIP |
| --- | --- |
| Prebuilt plugin for build ID `61469031` | [`MDHarbor-0.7.1-UE5.9-Win64.zip`](https://github.com/OKKU-Okuda/MDHarbor/releases/download/v0.7.1/MDHarbor-0.7.1-UE5.9-Win64.zip) |
| Build from source for a different [build ID](Docs/Distribution.md) or a C++ project | [`MDHarbor-0.7.1-source.zip`](https://github.com/OKKU-Okuda/MDHarbor/releases/download/v0.7.1/MDHarbor-0.7.1-source.zip) |
| Try MDHarbor with example documents and assets | [`MDHarborSample-0.7.1-UE5.9-source.zip`](https://github.com/OKKU-Okuda/MDHarbor/releases/download/v0.7.1/MDHarborSample-0.7.1-UE5.9-source.zip) |

The [v0.7.1 release table](https://github.com/OKKU-Okuda/MDHarbor/releases/tag/v0.7.1) links to each ZIP's SHA-256 checksum. The source plugin and [sample project](#open-the-project) require C++ build tools. Extract the sample to a separate folder. It already includes the plugin.

For an existing project, close Unreal Editor and move any previous plugin copy aside. Extract the plugin ZIP into `Plugins/` so the descriptor is at `Plugins/MDHarbor/MDHarbor.uplugin`. Enable **MDHarbor**, build **Development Editor** if using source, then restart and open **Window → MDHarbor**.

1. Use **+** above the left tree to create a document and choose **Edit**. Drag a Blueprint or other asset from the Content Browser into the text.
2. Press **Ctrl+S** to save, then click the link to open the asset.
3. In the Content Browser, right-click the same asset and choose **MDHarbor → Open related document**. Select the original sheet and line to return to the link.

## Documentation

Markdown rendering, editing, import and export run locally in Unreal Engine C++. Slate draws text and tables. Only [Mermaid diagram previews](Plugins/MDHarbor/Docs/en/ThirdParty.md) use an optional JavaScript library. Editing works offline without an AI account or MCP client.

[Supported Markdown](Plugins/MDHarbor/Docs/en/Markdown.md) · [Extensions](Plugins/MDHarbor/Docs/en/Extending.md) · [AI skills](Plugins/MDHarbor/Docs/en/Skills.md) · [Verification and MCP](Docs/Verification.md) · [Troubleshooting (Japanese)](Docs/Troubleshooting-ja.md)

The plugin and sample were generated with OpenAI Codex. [MIT license](LICENSE) · [Third-party notices](THIRD_PARTY_NOTICES.md)

<a name="open-the-project"></a>

## Try the sample project

The optional **Skyloom Relay** sample includes MDHarbor. Extract the entire sample ZIP to a short, writable path. With UE 5.9, C++ build tools and the Windows SDK installed, run this command in PowerShell beside `MDHarborSample.uproject` to open the editor in English.

```powershell
.\.agents\skills\mdharbordev-workflow\scripts\Start-Skyloom.ps1 -Mode Editor -Culture en
```

For a custom engine location, set `UE_5_9_ROOT` to the installation folder. In the Content Browser, right-click **Skyloom / Blueprints / BP_Courier** and choose **MDHarbor** to open a related sheet. You can also read the [design](MDHarborDocs/Skyloom/Sheets/Play.en.md), [Blueprint notes](MDHarborDocs/SkyloomEngineering/Sheets/Graphs.en.md) and [editing exercises](MDHarborDocs/Workshop/Sheets/Workshop.en.md) offline.
