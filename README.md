# MDHarbor · Skyloom Relay

<img align="right" src="Plugins/MDHarbor/Resources/Icon128.png" width="88" height="88" alt="MDHarbor">

[日本語](README_ja.md) · [Plugin](Plugins/MDHarbor/README.md) · [Try the editor](Plugins/MDHarbor/Docs/en/Guide.md) · [Run the checks](Docs/Verification.md) · [Distribution](Docs/Distribution.md)

**MDHarbor** is a Markdown editor for Unreal Engine 5.9. Follow links from a document into Blueprint or C++, or open the line that mentions an asset from the Content Browser. Each sheet checks for updates when opened with Git or Perforce connected.

**Unreal Engine C++ powers Markdown rendering, editing, import and export.** Slate renders text and tables directly, so you can edit them in place. Only [Mermaid diagram previews](Plugins/MDHarbor/Docs/en/ThirdParty.md) use an optional JavaScript library.

[![Link a property and a function, add an image and a Mermaid diagram, save, then open the sheet from an asset and inspect the links and Git status.](Docs/Showcase/MDHarbor.en.gif)](Docs/Showcase/MDHarbor.en.mp4)

**[Watch the 70-second demo](Docs/Showcase/MDHarbor.en.mp4)** · [日本語版](Docs/Showcase/MDHarbor.ja.mp4) · [Chapters and recording notes](Docs/Showcase/README.md)

[Releases](https://github.com/OKKU-Okuda/MDHarbor/releases) · [Game design](MDHarborDocs/Skyloom/spec.json) · [Engineering knowledge base](MDHarborDocs/SkyloomEngineering/spec.json) · [Editing exercises](MDHarborDocs/Workshop/spec.json)

In the included **Skyloom Relay** game, sentries anticipate your path. Time your pulse during a wind-up to counter the attack and recharge your dash. Compare hits, counters, rank and personal best on the results screen, then try the other garden first.

## Choose a starting point

| Goal | What to open |
| --- | --- |
| Play the sample and follow its design | [Open the project](#open-the-project) in English or Japanese. |
| Read the design outside Unreal | Start with [the route](MDHarborDocs/Skyloom/Sheets/Play.en.md), [sentry behavior](MDHarborDocs/Skyloom/Sheets/Encounters.en.md), [the Blueprint graph](MDHarborDocs/SkyloomEngineering/Sheets/Graphs.en.md) or [HUD feedback](MDHarborDocs/Skyloom/Sheets/Hud.en.md). |
| Install only the editor plugin | Choose the prebuilt Win64 or source ZIP in [the plugin guide](Plugins/MDHarbor/README.md). |

## Open the project

Use Windows x64, Unreal Engine **5.9** and the C++ build tools and Windows SDK supported by that installation. This is a source sample. The first build and shader compilation can take several minutes. Extract the whole folder to a short, writable local path before starting.

To build and open `MDHarborSample.uproject` in English, run this command in PowerShell from the folder containing the project file.

```powershell
.\.agents\skills\mdharbordev-workflow\scripts\Start-Skyloom.ps1 -Mode Editor -Culture en
```

For Japanese, double-click [Start-Skyloom.bat](.agents/skills/mdharbordev-workflow/scripts/Start-Skyloom.bat). The script finds UE and builds the same editor target.

1. In **MDHarbor**, select **Skyloom Relay → 01 Game brief**. Reopen it with **Window → MDHarbor** or the editor console command `MDHarbor.Open Skyloom`.
2. Return to the level window and press **Play**. The map is `/Game/Skyloom/Maps/L_SkyloomRelay`. Press **Esc** to leave Play In Editor.

If UE is installed in a custom location, set `UE_5_9_ROOT` to the installation directory or pass `-EngineRoot` to [Start-Skyloom.ps1](.agents/skills/mdharbordev-workflow/scripts/Start-Skyloom.ps1). To open the game directly after a successful build, run this from the project root.

```powershell
.\.agents\skills\mdharbordev-workflow\scripts\Start-Skyloom.ps1 -Mode Game -SkipBuild -Culture en
```

## Cross the gardens

Take the bridge to the central compass. Visit the two side gardens in either order and light the third beacon beyond the stepping stones. A pulse lights a nearby beacon **and** stuns sentries. Jump over a patrol or dash past it, then climb to the Sun Gate.

| Move | Jump | Dash | Pulse | Retry |
| --- | --- | --- | --- | --- |
| WASD / arrows | Space | Shift | E / left click | R |
| Left stick | Bottom face button | Right face button | Left face button | Top face button |

![A third-person view of the course with the in-game HUD](Docs/Images/Play-en.png)

## Read and edit the library

The library contains 12 design topics, 12 engineering topics and two exercises in English and Japanese, for 52 sheets in total. MDHarbor opens the version that matches the editor language when available. Choose **JA / EN** below the document to switch languages. Each translation has its own Markdown, draft and undo history. Use the menu beside **+** in edit mode to add a new pair.

Watch the [three-second counter clip](MDHarborDocs/Skyloom/Attachments/Counter.en.mp4). Follow the same moment through the [design](MDHarborDocs/Skyloom/Sheets/Encounters.en.md), [interception AI](MDHarborDocs/SkyloomEngineering/Sheets/Brain.en.md) and [triage exercise](MDHarborDocs/Workshop/Sheets/Trace.en.md).

## Follow one pulse through the project

1. Open **Skyloom Engineering → 07 Blueprint graphs** and click **BP_Beacon**. In its Event Graph, follow **On Signal Changed → Branch → Set Orbit Speed**. The ring turns at 168°/s while lit and 70°/s after reset.
2. Find **BP_Courier** in the Content Browser under **Skyloom / Blueprints**. Right-click it and open a related specification through **MDHarbor**. Both the English and Japanese notes point to this asset.
3. Open **DA_RelayTuning** in **Skyloom / Data**. Record the default `PulseRadius` of 400 cm, try 550 cm and compare where a beacon first responds. Restore 400 when done.
4. Open **WBP_RelayHUD** in **Skyloom / UI** and inspect the life strip in the UMG Designer. Check the struct input in [HUD implementation](MDHarborDocs/SkyloomEngineering/Sheets/Screen.en.md) and compare the triggers in [Sound cues](MDHarborDocs/Skyloom/Sheets/Audio.en.md).

![The engineering workspace with an Unreal reference card, inline targets and the language switcher](Docs/Images/Sheet-en.png)

### Try editing

Open [Workshop](MDHarborDocs/Workshop/Sheets/Workshop.en.md) in the Hub. Press **Ctrl+Shift+E**, change an image to fill the page, nest a list with **Tab** and try merging a range of cells. **Ctrl+S** saves the document and returns to reading. The files under `MDHarborDocs` are ordinary Markdown and JSON. Other Markdown readers show link labels. Unreal resolves the `ueasset:`, `mdharbor-spec:` and `mdharbor-sheet:` destinations.

## Explore further

- [Supported Markdown](Plugins/MDHarbor/Docs/en/Markdown.md) and [extension points](Plugins/MDHarbor/Docs/en/Extending.md)
- [Sample gameplay](Source/MDHarborSample) and [original asset construction](Source/MDHarborSampleEditor/Private/Authoring)
- [Verification and local Unreal MCP](Docs/Verification.md) · [Troubleshooting by symptom (Japanese)](Docs/Troubleshooting-ja.md)
- [Optional Codex and Claude Code skills](Plugins/MDHarbor/Docs/en/Skills.md) installed through **Preferences → AI skills**
- [Distribution notes](Docs/Distribution.md), [MIT license](LICENSE) and [notices](THIRD_PARTY_NOTICES.md)

The sample works locally without an AI account, an MCP client or the optional Mermaid renderer.

The MDHarbor plugin and the entire Skyloom Relay sample project were generated with OpenAI Codex. See [third-party notices](THIRD_PARTY_NOTICES.md) for dependencies and attribution.
