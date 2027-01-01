# MDHarbor documentation

**English** · [日本語](../ja/Index.md) · [简体中文](../zh-Hans/Index.md) · [한국어](../ko/Index.md) · [Français](../fr/Index.md) · [Deutsch](../de/Index.md) · [Español](../es/Index.md) · [Português (Brasil)](../pt-BR/Index.md) · [Release notes](../../CHANGELOG.md)

Write Markdown specifications beside your Unreal assets. One document can hold several sheets. Each sheet is a text file you can also open outside the editor.

## Get started

1. Put the plugin in `Plugins/MDHarbor/` in an Unreal Engine 5.9 C++ project. Enable it and build **Development Editor**. Open **Window → MDHarbor** or run `MDHarbor.Open`.
2. Use **+** to create a document. In **Edit**, type `/table` on an empty line and confirm the command. Click `B2` to type. Choose **Select cell**, then open **Row**, **Column** or **Cell** beside its address. `Ctrl+S` saves and returns to reading. Find the sheet with `Ctrl+P` and reload it with `F5`.
3. The gear opens personal preferences. You can enable Mermaid there and install the verified renderer. Editing and exporting the source remain available without it.

## What would you like to do?

- [Write and organize sheets, nest lists, merge cells and use the fill handle](Guide.md)
- [Check supported Markdown, HTML, media, alignment and reference links](Markdown.md)
- [Track JSON and Markdown, configure ignore rules and update a sheet safely](SourceControl.md)
- [Install the Codex and Claude Code project skills](Skills.md)
- [Import files, inspect references and replay editor input with Unreal MCP](UnrealMcp.md)
- [Build an editor extension with commands, previews and settings](Extending.md)
- [Edit translations and rebuild localization resources](Localization.md)
- [Run editor automation and offline checks](Testing.md)
- [Review the runtime files and third-party notices](ThirdParty.md)

[MDHarbor](../../README.md) · [Original materials (MIT)](../../LICENSE)
