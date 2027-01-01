# Extend MDHarbor

[MDHarbor](../../README.md) · [Editor guide](Guide.md) · [Markdown](Markdown.md) · [Localization](Localization.md) · [Tests](Testing.md)

Use ordinary `IModuleInterface` startup and shutdown hooks with the [public API](../../Source/MDHarbor/Public/Extensions/MDHarborExtensions.h) to register commands, syntax highlighting, previews, shortcuts, preferences buttons and transfer rules. Each feature is optional. The example adds a checklist and an editable review status. Other Markdown editors can display the tasks and the source of the named code block even when the extension is absent.

## Choose one location

- **Companion plugin** — Save the three files below under `Plugins/DocReview/`. Enable the plugin, build the editor target and reopen the editor. This layout has its own version and release cycle.
- **Project module** — Put only `Source/DocReview/` at the project root. Copy the `DocReview` module entry into the `.uproject` file's `Modules` array and enable `MDHarbor` under `Plugins`. Add `ExtraModuleNames.Add("DocReview");` to the editor target's constructor. Keep it out of the game target.
- **Same plugin** — Place the module beside the host in `Source/` and add its entry to the [plugin descriptor](../../MDHarbor.uplugin). Use the same `.Build.cs` in all three layouts. The host loads in `Default`. Choose `PostEngineInit` for normal startup. `None` requires explicit activation and still includes the module in the build.

### `DocReview.uplugin`

```json
{
  "FileVersion": 3,
  "Version": 1,
  "VersionName": "1.0",
  "FriendlyName": "Document Review",
  "Plugins": [{ "Name": "MDHarbor", "Enabled": true }],
  "Modules": [
    { "Name": "DocReview", "Type": "Editor", "LoadingPhase": "PostEngineInit" }
  ]
}
```

### `Source/DocReview/DocReview.Build.cs`

```csharp
/** @file Build a project-side editor extension against public headers only. */
using UnrealBuildTool;

/** Keep review commands and their Slate presentation in the editor. */
public class DocReview : ModuleRules
{
    /** Use the same dependencies for a project module or a companion plugin. */
    public DocReview(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "InputCore", "Slate", "SlateCore", "MDHarbor"
        });
    }
}
```

### `Source/DocReview/Private/DocReviewModule.cpp`

```cpp
/** @file Register review commands, a preview, a preferences action and a transfer policy. */
#include "CoreMinimal.h"
#include "Extensions/MDHarborExtensions.h"
#include "Misc/MessageDialog.h"
#include "Modules/ModuleManager.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "DocReview"

DEFINE_LOG_CATEGORY_STATIC(LogDocReview, Log, All);

/** Keep all review features under one user preference and one registration handle. */
class FDocReviewModule final : public IModuleInterface
{
public:
    /** Each feature is independent. This example chooses to roll back if any registration fails. */
    void StartupModule() override
    {
        FText Error;
        if (!RegisterFeatures(Error))
        {
            ReleaseFeatures();
            UE_LOG(LogDocReview, Error, TEXT("DocReview registration failed. %s"), *Error.ToString());
        }
    }

    /** Release the callbacks before the module code is unloaded. */
    void ShutdownModule() override { ReleaseFeatures(); }

private:
    using API = FMDHarborExtensions;
    using EStage = EMDHarborTransferStage;
    FDelegateHandle Provider;

    /** Show help only on an explicit user action. */
    static void ShowUsage()
    {
        FMessageDialog::Open(EAppMsgType::Ok,
            LOCTEXT("Usage", "Insert tasks with /review or add a status with /review-status."));
    }

    /** One provider handle removes every feature that this module still owns. */
    void ReleaseFeatures()
    {
        if (!Provider.IsValid()) return;
        const bool bRemoved = API::Unregister(Provider);
        ensure(bRemoved);
        Provider.Reset();
    }

    /** Keep a returned feature handle if the feature should be detachable on its own. */
    bool RegisterFeatures(FText& Error)
    {
        Provider = API::RegisterProvider({
            TEXT("DocReview.Commands"), LOCTEXT("Name", "Document review"),
            LOCTEXT("About", "Add checklists and review status previews."), 20
        }, &Error);
        if (!Provider.IsValid()) return false;

        FMDHarborSlashCommand Tasks;
        Tasks.Command = TEXT("/review-list");
        Tasks.Aliases.Add(TEXT("/review"));
        Tasks.Label = LOCTEXT("Tasks", "Review checklist");
        Tasks.Description = LOCTEXT("TasksHint", "Insert review tasks for this location.");
        Tasks.Keywords = TEXT("verify reproduce");
        Tasks.bAllowInCells = true;
        Tasks.CreateForContext = [](const FMDHarborCommandContext& Context)
        {
            // Keep the short version portable to inline and table editors.
            return Context.Surface == MDHarbor::Surface::Document
                ? FString(TEXT("- [ ] Reproduce\n- [ ] Verify the fix"))
                : FString(TEXT("- [ ] Verify the fix"));
        };

        FMDHarborSlashCommand Status;
        Status.Command = TEXT("/review-status");
        Status.Label = LOCTEXT("Status", "Review status");
        Status.Description = LOCTEXT("StatusHint", "Insert a review status code block.");
        Status.FenceLanguage = TEXT("review-status");
        Status.CreateContent = []() { return FString(TEXT("Pending")); };

        FMDHarborCodeLanguage Language;
        Language.TypeId = FName(*Status.FenceLanguage);
        Language.DisplayName = Status.Label;
        Language.Aliases.Add(TEXT("review-state"));
        Language.Keywords = {TEXT("Pending"), TEXT("Accepted"), TEXT("Blocked")};
        Language.bAutoIndent = false;
        Language.bAutoDedent = false;

        FMDHarborFenceRenderer Renderer;
        Renderer.Language = Status.FenceLanguage;
        Renderer.Aliases = Language.Aliases;
        Renderer.CreatePreview = [](const TAttribute<FString>& Body) -> TSharedPtr<SWidget>
        {
            // Capture the live attribute by value. The source remains in the host editor.
            return SNew(STextBlock).AutoWrapText(true).Text_Lambda([Body]()
            {
                return FText::Format(LOCTEXT("Preview", "Review status ({0})"),
                    FText::FromString(Body.Get().TrimStartAndEnd()));
            });
        };

        FMDHarborPreferenceAction Help;
        Help.Id = TEXT("Help");
        Help.Label = LOCTEXT("Help", "Show usage");
        Help.Description = LOCTEXT("HelpHint", "Show the available review commands.");
        Help.Execute = &FDocReviewModule::ShowUsage;

        FMDHarborShortcut Shortcut;
        Shortcut.Id = Help.Id;
        Shortcut.Label = Help.Label;
        Shortcut.Chord = FInputChord(EKeys::U, true, true, false, false);
        Shortcut.Execute = [](const FMDHarborShortcutContext&)
        {
            ShowUsage();
            return true;
        };

        // Stop on the first error. Each successful call returns an individual lifetime handle.
        return API::RegisterCommand(Provider, MoveTemp(Tasks), &Error).IsValid()
            && API::RegisterCommand(Provider, MoveTemp(Status), &Error).IsValid()
            && API::RegisterLanguage(Provider, MoveTemp(Language), &Error).IsValid()
            && API::RegisterRenderer(Provider, MoveTemp(Renderer), &Error).IsValid()
            && API::RegisterAction(Provider, MoveTemp(Help), &Error).IsValid()
            && API::RegisterShortcut(Provider, MoveTemp(Shortcut), &Error).IsValid()
            && API::RegisterTransfer(Provider, EStage::ImportSheet, &Transform, &Error).IsValid()
            && API::RegisterTransfer(Provider, EStage::ExportSheet, &Transform, &Error).IsValid()
            && API::RegisterTransfer(Provider, EStage::ExportBundle, &Transform, &Error).IsValid();
    }

    /** Mark exported bundles, remove that marker on import and veto sheets on hold. */
    static bool Transform(const FMDHarborTransferContext& Context, FString& Markdown, FText& Error)
    {
        const FString Marker = TEXT("<!-- DocReview export -->");
        switch (Context.Stage)
        {
        case EMDHarborTransferStage::ImportSheet:
            if (Markdown.RemoveFromStart(Marker, ESearchCase::CaseSensitive))
            {
                if (!Markdown.RemoveFromStart(TEXT("\r\n"))) Markdown.RemoveFromStart(TEXT("\n"));
            }
            break;
        case EMDHarborTransferStage::ExportSheet:
            if (Markdown.StartsWith(TEXT("<!-- hold -->"), ESearchCase::CaseSensitive))
            {
                Error = FText::Format(LOCTEXT("Held", "Remove the review hold from {0} before export."),
                    FText::FromString(Context.SheetTitle));
                return false;
            }
            break;
        case EMDHarborTransferStage::ExportBundle:
            Markdown = Marker + TEXT("\n") + Markdown;
            break;
        }
        return true;
    }
};

IMPLEMENT_MODULE(FDocReviewModule, DocReview)
#undef LOCTEXT_NAMESPACE
```

## Try the extension

1. In a blank paragraph type `/review` and press Enter. Expect two tasks. In a table cell the same alias inserts just one.
2. Select `/review-status` and edit `Pending`. The label follows the source. A manually authored `review-state` fence uses the same preview.
3. Open the gear → **Preferences** → **Extensions** → **Document review**. Choose **Show usage**, or press Ctrl+Shift+U in the document. Disable the extension, check that its commands disappear and the source remains readable, then enable it again.
4. Start a published sheet with `<!-- hold -->` and export it. The example cancels the export and identifies the sheet. Remove the hold, publish again and export. The bundle starts with `<!-- DocReview export -->`. Import removes that marker when it appears at the start of the incoming sheet.

## Registration and preferences

- Call `RegisterProvider` once in `StartupModule`. Its handle reserves a unique ID. The first successful feature makes the card visible. A provider handle can register any combination of features. Passing a feature handle, an old handle or a menu ticket fails safely.
- Save a feature handle to remove just that item with `Unregister(Feature)`. Other commands and active previews remain usable. Call `Unregister(Provider)` in `ShutdownModule` to release the group. A failed registration leaves existing features intact. Use `Register(FMDHarborExtension, &Error)` for an atomic batch if the group must appear all at once.
- Register on the game thread outside callbacks and change notifications. Provide a stable, unique `Id` and at least one feature. An invalid handle indicates that the call failed. Check `Error`. Extension and action IDs, command names after `/`, fence languages and aliases accept 1–64 ASCII characters. Begin with a letter and continue with letters, digits, `-`, `_` or `.`. Matching ignores case. Registered names stay reserved when disabled. Built-in commands and aliases are reserved too.
- The ID `MDHarbor` belongs to built-in commands. Only the verified Mermaid activation can reserve `MDHarbor.Mermaid`.
- `DisplayName` falls back to the ID. Supply a localized `Description` and choose `bEnabledByDefault`. Each `Actions` entry needs an ID unique within the extension, a `Label` and an `Execute` callback. An optional description explains the button. Opening Markdown never runs the action.
- `FMDHarborExtensions::List()` returns snapshots with commands, languages, `bTransforms`, `bRegistered`, `bEnabled` and metadata for actions and shortcuts. `IsEnabled` reports the user's preference. An optional renderer can still be missing. Use `InvokeAction(Action)` on an explicit click. Disabling, replacing or removing a registration invalidates old tickets. Refresh from `List()` after `OnChanged()` reports the affected ID. Bind weakly or remove your listener at shutdown.
- `SetEnabled(Id, false, false)` disables commands, actions, previews and transfer hooks for this session. Omit the last argument to remember the setting in `[MDHarbor.Extensions]` in the editor's per-project user settings. Re-enabling that registration restores open previews with the latest source.
- Before module unload, cancel background tasks, stop timers, release extra widget references and call `Unregister(Provider)` on the game thread. Existing previews detach and weak editing actions expire. A new registration with the same ID receives a new handle. Previously detached views stay detached.

## Slash commands and insertion locations

The [built-in catalog](../../Source/MDHarbor/Private/Extensions/Commands/Catalog/MDHarborCatalog.h) groups related commands. Pass a `FMDHarborSlashCommand` to `RegisterCommand` or add it to a batch in `Commands`. Leave the host's private enums and catalog unchanged.

- `Command` and each entry in `Aliases` start with `/` and share a menu row. `Keywords` help search only. Set literal `Content` or override it with exactly one factory, `CreateContent` or `CreateForContext`. Search does not run the factory. On selection, `Context.Command` always holds the canonical name.
- `Context.Surface` is an `FName`. By default commands appear in `Document`. `bAllowInline` adds `Inline`. `bAllowInCells` adds both `Inline` and `Cell`. Return simple content on unfamiliar surfaces. Unsupported blocks such as nested tables are rejected. With `FenceLanguage` set, return the code body without delimiters.
- `bool FMDHarborExtensions::ListCommands(FName Surface, const FString& Query, TArray<FMDHarborCommandInfo>& Out)` fills `Out` with the current menu matches in order, including enabled external commands, without running factories. An unsupported surface returns `false`.
- To expand an enabled external command into a local `FString Markdown`, check the result of `FMDHarborExtensions::ExpandCommand(TEXT("/review"), TEXT("Cell"), Markdown)`.

## Add a language or shortcut

- [Code language rules](../../Source/MDHarbor/Public/Extensions/MDHarborCodeLanguage.h) use the same tokenizer as the built-in languages. Pass a canonical `TypeId`, a translated `DisplayName` and optional aliases to `RegisterLanguage`. Configure keywords, type words, comment markers, color and indentation. The picker and syntax rules work independently of a preview. The editor keeps the original fence token. Disabled providers still reserve aliases.
- [Shortcuts](../../Source/MDHarbor/Public/Extensions/MDHarborShortcuts.h) use `FInputChord` and a localized label. Use Ctrl or Ctrl+Shift with a letter, digit or F1–F12. Reserved keys, duplicate chords and duplicate IDs within one provider fail registration. Use `ListShortcuts()` for active bindings and `InvokeShortcut(Info, Context)` for explicit dispatch. Check `Context.Surface` and `Context.bReadOnly` before editing. Return `false` to leave the key unhandled.

## Embed a preview or implement a renderer

Use the [public preview host](../../Source/MDHarbor/Public/Extensions/MDHarborCodePreview.h) from your own Slate editor. `FMDHarborCodePreview::Supports(LanguageId)` reports a known layout, including disabled renderers and optional Mermaid. Create a read-only host with `auto View = FMDHarborCodePreview::Create(TEXT("review-state"), TEXT("Pending"));`. Check `View.Widget` before attaching it. Unknown languages return an empty handle. Forward source edits with `View.OnSourceChanged.ExecuteIfBound(FText::FromString(Body));`.

Each renderer must provide exactly one factory. A null result falls back to the source. In `CreatePreview` capture the live attribute by value as in the sample. For interactive previews use the [live widget contract](../../Source/MDHarbor/Public/Extensions/MDHarborFencePreview.h).

1. Derive from `SMDHarborFencePreview`. Bind `CreateLivePreview` to a factory accepting `const FMDHarborFenceContext&`. Copy the language, initial source, `bDark` and needed delegates before the temporary context expires.
2. Receive exact text through `SetSource`. Coalesce expensive renders and discard stale results. Never write back from `SetSource`. Use a bound `OnInsertSample` only for deliberate edits and `OnGoToLine` for one-based diagnostic lines.
3. Return a lightweight `FMDHarborPreviewStatus` from `Inspect`. Track `Requested` and `Rendered` separately while showing the last successful render. Implement `Request` for supported presentation actions, `Refresh` or `ToggleTheme`. Inspection and replay cannot start an installer.

## Import and export

`RegisterTransfer` selects a stage. A batch `Transform` receives every stage. Both receive `DocumentTitle`, `SheetTitle` and the current stage. Lower `Order` runs first, then lexical ID, then registration order within that provider. Use `FMDHarborExtensions::ApplyTransfer(Context, Markdown, OutError)` to run the same pipeline from another module. It edits a working copy. Returning `false` with an explanation discards changes and leaves the caller's text intact.

- `ImportSheet` can run during preview and again on apply. Keep it deterministic and free of side effects.
- `ExportSheet` runs per published sheet, followed by one `ExportBundle` with an empty `SheetTitle`, before attachment collection.
- Ordinary opens, indexing, edits and saves bypass these hooks.

## Optional Mermaid module

The [Mermaid module](../../Source/Mermaid/MDHarborMermaid/Private/MDHarborMermaidModule.cpp) owns the reserved languages `mermaid` and `mmd` under `MDHarbor.Mermaid`. The built-in `/mermaid` command remains available without a renderer. The [preview widget](../../Source/Mermaid/MDHarborMermaid/Private/Preview/SMDHarborMermaidPreview.cpp) delays repeated renders, allocates its browser according to visibility and recovers from errors.

- The desktop `EditorNoCommandlet` module and separate `MDHarborMermaidTests` module use `LoadingPhase` = `None`. The [build rules](../../Source/Mermaid/MDHarborMermaid/MDHarborMermaid.Build.cs) add `WebBrowser` only when `Target.bCompileCEF3` is true. Other builds use `FDefaultModuleImpl` without a renderer.
- The [host check](../../Source/MDHarbor/Private/Extensions/Optional/MDHarborMermaidRuntime.cpp) considers browser settings, rendering capability and module availability. A shared worker verifies the pinned script and license in `Resources/ThirdParty/mermaid/`. The game thread loads a fixed module through `IModuleInterface`. The standard `StartupModule` listener can take the verified bytes once, then call `RegisterRenderer`. A manual load cannot bypass verification. Markdown cannot choose an executable or trigger installation.
- Use [Preferences](../../Source/MDHarbor/Private/UI/Preferences/SMDHarborPreferences.cpp) to enable, install or recheck Mermaid after running the installer. `-NoMDHarborMermaid` disables it for one process. Its saved switch is `bEnableMermaid` in `[MDHarbor]`. A loaded runtime retains the verified bytes until module shutdown.

## Large documents and thread boundaries

The [sheet loader](../../Source/MDHarbor/Private/Storage/Loading/MDHarborSheetLoader.cpp) snapshots the manifest, Markdown and draft from an immutable request. A [bounded queue](../../Source/MDHarbor/Private/Storage/Loading/MDHarborReadQueue.h) allows one worker and one latest pending request per owner. The [reader](../../Source/MDHarbor/Private/Storage/Loading/MDHarborTextReader.cpp) decodes UTF-8 and BOM-marked UTF-16 in chunks. Parsing preserves original offsets and logical lines across mixed line endings. The editor reuses prepared blocks, normalized line starts and headings.

Keep Slate, UObject access, factories and transfer callbacks on the game thread. Normal navigation runs asynchronously and retries changed files a limited number of times. Explicit scripted opens, conflict checks, publication, transaction finalization and requested project reports can perform synchronous work. Autosave, deletion and publication check the last saved draft before changing it. No format migration is required to add a renderer.
