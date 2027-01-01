# Translating MDHarbor

[MDHarbor](../../README.md) · [Editor guide](Guide.md) · [Extensions](Extending.md) · [Tests](Testing.md)

> Development scripts live at the root of the MDHarbor repository. Run their examples from `Plugins/MDHarbor` in a full checkout. [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

The editor loads the plugin’s `MDHarbor` localization target. English is the source and fallback language. The catalog ships these cultures.

`en` · `ja` · `zh-Hans` · `ko` · `fr` · `de` · `es` · `pt-BR`

## Change a translation

1. Find the **namespace and key** in [MDHarbor.tsv](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Localization/MDHarbor.tsv). Check where the message appears. For example, `MDHarborReferences/Owner` identifies the type or asset that declares a member. `SMDHarborWindow/OwnerHint` refers to the person responsible for a document.
2. Edit the target language column in UTF-8. Keep one physical line per entry, the exact tab separators and the column order. Fill all language fields.
3. From the plugin directory, run [the offline compiler](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1) in Windows PowerShell 5.1 or PowerShell 7. You can leave Unreal Editor closed.

Before running downloaded scripts, check the source, any signature and the blocked status in file properties. `RemoteSigned` applies only to the child process. Keep the system policy unchanged.

```powershell
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1 -Check
```

The first command regenerates changed files under `Content/Localization/MDHarbor/`. The second checks source keys, English text, translations, placeholders and the exact resource bytes without writing. You can run `-Check` alone in a clean checkout. Commit the TSV, changed C++ sources and regenerated `MDHarbor.locmeta` and `<culture>/MDHarbor.locres` files together.

## Add an English message

Use one stable key per meaning. Keep the message as `FText`. Pass filenames, counts or user input as arguments so each language can reorder the values.

```cpp
#define LOCTEXT_NAMESPACE "MDHarborReferences"

const FText Hint = FText::Format(
    LOCTEXT("ResultLimit", "First {0} results. Refine your search."),
    FText::AsNumber(Limit));

#undef LOCTEXT_NAMESPACE
```

The compiler scans `.cpp`, `.h` and `.inl` files under `Source/MDHarbor/`, `Source/Mermaid/MDHarborMermaid/`, `Source/MDHarborMcp/`. Set `LOCTEXT_NAMESPACE` for `LOCTEXT` or supply an explicit namespace with `NSLOCTEXT`. Each argument must be a single quoted string literal. The scanner reads source text directly, so avoid macro wrappers and example calls in C++ comments.

Copy the exact contents of the English literal into `en`. Unreal checks the English source hash when loading a translation. If the wording changes, keep the key and review every translation. All uses of the same key within a namespace must share one source text and one catalog row. Delete the row when the last use disappears.

## Preserve formatting

| Catalog text | Rule |
| --- | --- |
| `{0}`, `{Name}` | Preserve case, spelling and occurrence count. Reorder when needed. |
| `\n` / `\r` / `\t` | Encode a line break, carriage return or tab inside a field. |
| `\"` / `\\` | Encode a double quote or literal backslash. |
| `\x20` | Preserve an intentional trailing space in a translation. |

Keep identifiers, Markdown, link targets, slash command tokens, MCP fields and author content intact. Translate the surrounding interface. For a new culture, add a unique header code and a translation in each row, then regenerate the resources. Update the corresponding guides and distribution checks.

## Verify in the editor

Launch the editor in the target language after rebuilding any changed C++. Check the gear menu, table tools, reference search, conflict warnings and messages with real values. Narrow the panels to catch cropped labels, missing glyphs and unreadable shortcuts.

With Unreal MCP running, [the interaction checks](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1) accept `-Language en` and `-Language ja`. This option selects test text only. Change the editor language separately.
