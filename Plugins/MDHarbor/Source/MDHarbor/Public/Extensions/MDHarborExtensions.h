/** @file MDHarborExtensions.h
 * Public extension contract for modules that depend on MDHarbor.
 */
#pragma once

#include "CoreMinimal.h"
#include "Extensions/MDHarborCodeLanguage.h"
#include "Extensions/MDHarborFencePreview.h"
#include "Extensions/MDHarborIds.h"
#include "Extensions/MDHarborShortcuts.h"
#include "Misc/Attribute.h"

class SWidget;

/** Portable dispatch context. Additional surface names need no change to an enum or an editor-internal type. */
struct FMDHarborCommandContext
{
	FString Command; /**< Canonical command, even if the user entered an alias. */
	FName Surface; /**< Document, Inline or Cell. Unknown future surfaces should use a portable fallback. */
};

/** An enabled slash row without a dispatch handle, factory, live widget or private block type. */
struct FMDHarborCommandInfo
{
	FName Owner;
	FString Command;
	TArray<FString> Aliases;
	FText Label;
	FText Description;
};

/** Insert portable Markdown, or a named code fence with an optional custom preview. */
struct FMDHarborSlashCommand
{
	/** Stable ASCII command beginning with '/', for example '/review'. */
	FString Command;

	/** Localizable menu text and optional search terms. Keywords are not command aliases. */
	FText Label;
	FText Description;
	FString Keywords;

	/** Literal Markdown or the body of a named fence. */
	FString Content;

	/** If supplied, this factory replaces Content and runs only on explicit selection. */
	TFunction<FString()> CreateContent;

	/** Leave empty for Markdown blocks. A language preserves unknown elements as source code. */
	FString FenceLanguage;

	/** Opt into inline and table cell editors. Nested tables and unsupported blocks are rejected. */
	bool bAllowInCells = false;

	/** Slash-prefixed aliases take part in collision checks and search without duplicating the row. */
	TArray<FString> Aliases;
	/** Allow an inline editor without also opting into table cells. */
	bool bAllowInline = false;
	/** An alternative to CreateContent that can adapt the same command to different editing surfaces. */
	TFunction<FString(const FMDHarborCommandContext&)> CreateForContext;
};

/** Render a named fence without changing its Markdown representation. */
struct FMDHarborFenceRenderer
{
	/** Case-insensitive language ID. The packaged diagram extension owns mermaid and mmd. */
	FString Language;

	/** Bind to the supplied attribute for live updates. Return null for a plain text fallback. */
	TFunction<TSharedPtr<SWidget>(const TAttribute<FString>&)> CreatePreview;

	/** Alternative factory with explicit change notifications, diagnostics and weak editing actions. */
	TFunction<TSharedPtr<SMDHarborFencePreview>(const FMDHarborFenceContext&)> CreateLivePreview;

	/** Additional names share one factory and one registration lifetime. */
	TArray<FString> Aliases;
};

/** Explicit transfers only. Ordinary opening, indexing and saving bypass these stages. */
enum class EMDHarborTransferStage : uint8
{
	ImportSheet,
	ExportSheet,
	ExportBundle
};

/** Logical metadata. Transformations need no knowledge of the local folder layout. */
struct FMDHarborTransferContext
{
	EMDHarborTransferStage Stage;
	FString DocumentTitle;

	/** Empty for a complete bundle. */
	FString SheetTitle;
};

/** An explicit button on this extension's preferences card. Never invoked by opening Markdown. */
struct FMDHarborPreferenceAction
{
	FName Id; /**< Unique inside this extension, independent of the translated button text. */
	FText Label;
	FText Description;
	TFunction<void()> Execute; /**< Called on the editor thread while the provider is enabled. */
};

/** Copyable presentation data. No client callback survives the provider's registration. */
struct FMDHarborActionInfo
{
	FName Id;
	FText Label;
	FText Description;
	FDelegateHandle Ticket; /**< Invalid after disabling, unloading or replacing the provider. */
};

/** A transfer veto leaves the input Markdown intact. A hook must tolerate repeated import previews. */
using FMDHarborTransferHook = TFunction<bool(const FMDHarborTransferContext&, FString&, FText&)>;

/** Metadata shared by independently registered features. One provider corresponds to one preferences switch. */
struct FMDHarborProvider
{
	FName Id; /**< A unique stable ID, independent of translated labels and module load order. */
	FText DisplayName;
	FText Description;
	int32 Order = 0; /**< Lower numbers run first, with provider IDs breaking ties. */
	bool bEnabledByDefault = true;
};

/** An optional atomic batch for callers that want all features to succeed or fail together. */
struct FMDHarborExtension
{
	/** Unique across registered extensions. Prefer a stable module-qualified name. */
	FName Id;

	/** Lower numbers run first. Ties use lexical ID, independent of module load order. */
	int32 Order = 0;

	TArray<FMDHarborSlashCommand> Commands;
	TArray<FMDHarborFenceRenderer> Renderers;

	/** Edit the working copy or veto with a reason. Import previews may run this callback again on apply. */
	FMDHarborTransferHook Transform;

	/** Optional metadata for the built-in preferences page. The ID supplies a fallback title. */
	FText DisplayName;
	FText Description;
	bool bEnabledByDefault = true;
	/** Optional settings commands, such as choosing a project-specific template or opening a local help panel. */
	TArray<FMDHarborPreferenceAction> Actions;
	/** Keyboard shortcuts and data-only syntax definitions can also be registered individually. */
	TArray<FMDHarborShortcut> Shortcuts;
	TArray<FMDHarborCodeLanguage> CodeLanguages;
};

/** Copyable description for preferences, debugging and integrations. Contains no plugin-owned callbacks. */
struct FMDHarborExtensionInfo
{
	FName Id;
	FText DisplayName;
	FText Description;
	TArray<FString> Commands;
	TArray<FString> Languages;
	bool bEnabled = false;
	bool bRegistered = false;
	bool bTransforms = false;
	TArray<FMDHarborActionInfo> Actions;
	TArray<FMDHarborShortcutInfo> Shortcuts;
};

/** Dispatched after a registration, removal or enablement change, always on the game thread. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnMDHarborExtensionChanged, FName);

/** Game-thread API. Register at module startup and release the handle before module shutdown. */
class MDHARBOR_API FMDHarborExtensions final
{
public:
	/** Reserve a provider ID. The card appears when the first feature is registered. */
	[[nodiscard]] static FDelegateHandle RegisterProvider(FMDHarborProvider Provider, FText* OutError = nullptr);
	/** Register one slash command and its aliases under this provider. */
	[[nodiscard]] static FDelegateHandle RegisterCommand(FDelegateHandle Provider, FMDHarborSlashCommand Command, FText* OutError = nullptr);
	/** Register a simple or live fence preview. The source remains in the host editor. */
	[[nodiscard]] static FDelegateHandle RegisterRenderer(FDelegateHandle Provider, FMDHarborFenceRenderer Renderer, FText* OutError = nullptr);
	/** Add a language to the picker and syntax highlighter. Preview registration is independent. */
	[[nodiscard]] static FDelegateHandle RegisterLanguage(FDelegateHandle Provider, FMDHarborCodeLanguage Language, FText* OutError = nullptr);
	/** Add a user-triggered action to the provider's preferences card. */
	[[nodiscard]] static FDelegateHandle RegisterAction(FDelegateHandle Provider, FMDHarborPreferenceAction Action, FText* OutError = nullptr);
	/** Register a keyboard binding and its help text. */
	[[nodiscard]] static FDelegateHandle RegisterShortcut(FDelegateHandle Provider, FMDHarborShortcut Shortcut, FText* OutError = nullptr);
	/** Add one stage-specific rule. Hooks in the same provider run in registration order. */
	[[nodiscard]] static FDelegateHandle RegisterTransfer(FDelegateHandle Provider, EMDHarborTransferStage Stage,
		FMDHarborTransferHook Hook, FText* OutError = nullptr);

	/** Register atomically. An invalid handle means no part of the extension was installed. */
	[[nodiscard]] static FDelegateHandle Register(FMDHarborExtension Extension, FText* OutError = nullptr);

	/** Remove a single feature or the provider and all its features. Changes during callbacks are rejected. */
	static bool Unregister(FDelegateHandle Handle);

	/** List registered providers and optional components that can be installed from preferences. */
	static TArray<FMDHarborExtensionInfo> List();
	/** Query the user's choice separately from the availability of the renderer. */
	static bool IsEnabled(FName Id);
	/** Change commands, live previews and transfer hooks together. Session-only calls never write settings. */
	static bool SetEnabled(FName Id, bool bEnabled, bool bRemember = true);
	/** Run an explicit preferences action. Stale cards and calls from other extension callbacks are ignored. */
	static bool InvokeAction(const FMDHarborActionInfo& Action);
	/** Copy enabled shortcut metadata without retaining provider callbacks. */
	static TArray<FMDHarborShortcutInfo> ListShortcuts();
	/** Dispatch a shortcut only if its owner, key and ticket still match a live binding. */
	static bool InvokeShortcut(const FMDHarborShortcutInfo& Info, const FMDHarborShortcutContext& Context);
	/** Use a weak binding or remove the listener when its module shuts down. */
	static FOnMDHarborExtensionChanged& OnChanged();
	/** Search the live menu without executing factories. An unsupported surface never falls back to Document. */
	static bool ListCommands(FName Surface, const FString& Query, TArray<FMDHarborCommandInfo>& Out);
	/** Expand an enabled external command into portable Markdown, without accessing private editor classes. */
	static bool ExpandCommand(const FString& Command, FName Surface, FString& Markdown);
	/** Apply the same ordered import and export hooks to a caller-owned copy. */
	static bool ApplyTransfer(const FMDHarborTransferContext& Context, FString& Markdown, FText& OutError);
};
