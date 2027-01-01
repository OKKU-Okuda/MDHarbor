# MDHarbor and Skyloom Relay

**MDHarbor** is a UE 5.9 editor plugin for writing Markdown specifications and following them to Unreal assets, reflected classes and members. **Skyloom Relay** is its playable example and integration test. The project root contains [MDHarborSample.uproject](MDHarborSample.uproject). Open this directory to build the plugin and sample together.

## Try one round trip

1. Open the [English guide](README.md) or [日本語の案内](README_ja.md) to build and start the editor.
2. In MDHarbor, open the [Skyloom specification](MDHarborDocs/Skyloom/spec.json). Follow the link to `BP_Courier` and its `Pulse` function. Use the asset's related-document action to find the matching English and Japanese sheets.
3. Compare the [sentry design](MDHarborDocs/Skyloom/Sheets/Encounters.en.md) and [AI implementation](MDHarborDocs/SkyloomEngineering/Sheets/Brain.en.md). Open [Workshop](MDHarborDocs/Workshop/spec.json) to try text, images, lists and tables. Check the resulting Markdown in source mode before saving.
4. Play the map. Light three signal flowers, intercept a charging sentry to refill your dash, then cross the Sun Gate. Visit either side garden first. The gate, windmills and ramps help you navigate. A practiced run takes less than a minute.

## Names and compatibility

The project and targets use `MDHarborSample` so the plugin can own the `MDHarbor` module name. The playable game is called Skyloom Relay. Its Blueprint parents, member links and map resolve to `/Script/MDHarborSample` without package redirects.

Keep the library format stable across product renames. Existing documents use `mdharbor-spec:` and `mdharbor-sheet:` links, `mdharbor-` comments, `data-mdharbor-` attributes and `.mdharbor_` storage names. Treat these as file format identifiers. A bulk rename can break external links, draft recovery and source control exclusions.

## Where changes belong

| Area | Responsibility |
| --- | --- |
| [Plugins/MDHarbor](Plugins/MDHarbor) | Reusable editor, document storage, extension API, optional Mermaid renderer, Unreal MCP tools and regression tests. Keep dependencies on game types out of this directory. |
| [Source/MDHarborSample](Source/MDHarborSample) | Runtime movement, encounters, tuning, and HUD. The game can run independently of the editor plugin. |
| [Source/MDHarborSampleEditor](Source/MDHarborSampleEditor) | Authoring tools and asset tests. The [generator](Source/MDHarborSampleEditor/Private/Authoring) records how the original assets were built and refuses to replace existing content. |
| [Sample tests](Source/MDHarborSampleTests) | Gameplay tests and an opt-in input driver for unattended play. |
| [MDHarborDocs](MDHarborDocs) and `/Game/Skyloom` | Bilingual examples, attachments and their real targets. Keep the links valid when renaming a class, asset or member. |
| [Development scripts](.agents/skills/mdharbordev-workflow/scripts) | Build, start, test, verify references and prepare source and prebuilt archives. |
| [Perforce checks](Docs/Verification.md#verify-perforce-in-a-disposable-workspace) | Use `mdharbordev-perforce` in the development checkout for offline tests and two-client CRLF and LF checks. |

See [the plugin guide](Plugins/MDHarbor/Docs/en/Guide.md), [supported Markdown](Plugins/MDHarbor/Docs/en/Markdown.md), [extension API](Plugins/MDHarbor/Docs/en/Extending.md), [verification](Docs/Verification.md) and [distribution](Docs/Distribution.md). The plugin-only archive stays independent of sample maps, assets, documentation libraries and game modules.
