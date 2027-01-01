/** @file MDHarborInteraction.h
 * A short-lived MDHarbor workspace for deterministic editor interactions.
 */
#pragma once

#include "CoreMinimal.h"
#include "Toolset/MDHarborToolset.h"

class FJsonObject;
class FMDHarborService;
class SMDHarborWindow;
class SMDHarborMarkdownEditor;
class SMDHarborTextBox;
class SWindow;
struct FMDHarborTableRange;

/** Own a single disposable library and the editor attached to its active document. No operation accepts a storage path or desktop handle. */
class FMDHarborInteraction final
{
public:
	/** Create an isolated editor interaction session. */
	FMDHarborInteraction();

	/** Detach the host before deleting the scratch storage owned by this session. */
	~FMDHarborInteraction();

	/** Initialize a document with a controlled fixture and the normal editing workflow. */
	bool Start(const FString& Fixture, bool bShowWindow, FString& Error);

	/** Reject calls left over from a previous session. */
	bool Matches(const FString& InToken) const { return Token.Equals(InToken, ESearchCase::CaseSensitive); }

	/** Share only the active fixture's storage with library commands carrying this session token. */
	TSharedPtr<FMDHarborService> GetService() const;

	/** Scope busy checks and library notifications to the isolated window. */
	TSharedPtr<SMDHarborWindow> GetWindow() const { return Window; }

	/** Report document state without exposing any local paths or opening the user's working tab. */
	TSharedRef<FJsonObject> Inspect() const;

	/** Route a single validated action and stop the batch at the first failed operation. */
	bool Perform(const FMDHarborAction& Action, FString& Error);

	/** Enumerate the fixed fixtures and action vocabulary without creating a workspace. */
	static FString Describe();

private:
	/** Retain only the fixture text needed to cancel a pending composition or verify a commit. */
	struct FPreedit
	{
		TWeakPtr<SMDHarborTextBox> Field;
		FString Document;
		FString Blocks;
		FString Original;
		FString Candidate;
		int32 Offset = 0;
	};

	/** Remove external pickers and link launchers before any input reaches the fixture. */
	void ConstrainCallbacks() const;

	/** Start a composition in the selected field and publish only the final candidate. */
	bool BeginPreedit(const TSharedRef<SMDHarborTextBox>& Field, int32 Offset, int32 Length, const FString& Candidate, FString& Error);

	/** Update, commit or restore the original selection through Slate's IME context. */
	bool ContinuePreedit(const FString& Op, const FString& Text, FString& Error);

	/** Keep the temporary absolute root out of Markdown and cell assertions. */
	FString PublicText(const FString& Text) const;

	/** Generate a small local PNG and deliver its file event to the active editor. */
	bool DropImage(const FMDHarborAction& Action, FString& Error);

	/** Bind a pre-resolved picker result for one card or inline edit. */
	bool Reference(const FMDHarborAction& Action, FString& Error);

	/** Insert and edit local link information inside the isolated sheet. */
	bool Web(const FMDHarborAction& Action, FString& Error);

	/** Validate a sheet entirely within this session before opening it read-only. */
	bool OpenFixtureSheet(const FMDHarborAction& Action, FString& Error);

	/** Resolve a built-in option by its stable command ID and deliver its acceptance key. */
	bool Slash(const FMDHarborAction& Action, FString& Error);

	/** Publish display-order dimensions and selected TSV without touching the clipboard. */
	void InspectTable(const TSharedRef<FJsonObject>& State) const;

	/** Route keys through child handlers, including the same IME guards used for typing. */
	bool Press(const FString& Chord, FString& Error);

	/** Select a range of visible text and replace it with literal input when requested. */
	bool Type(const FMDHarborAction& Action, FString& Error);

	/** Drive the actual code field, refresh control and color toggle for offline previews. */
	bool Diagram(const FMDHarborAction& Action, FString& Error);

	/** Return only visible diagram status, without querying browser internals. */
	void InspectDiagrams(const TSharedRef<FJsonObject>& State) const;

	/** Apply a named range command to the first or explicitly named table. */
	bool Table(const FMDHarborAction& Action, FString& Error);

	/** Request a specific cell mode without toggling it again when the mode already matches. */
	bool SetCellMode(const FString& Target, FString& Error);

	/** Sort the selected column or resolve the temporary view using the visible sort controls. */
	bool SortTable(const FMDHarborTableRange& Source, const FString& Target, FString& Error);

	/** Share the menu's selection and operation plans, including its rejection reasons. */
	bool EditTableBands(const FMDHarborTableRange& Source, bool bRows, const FString& Target, FString& Error);

	/** Fill towards one destination in display order, optionally preserving existing values. */
	bool FillTable(const FMDHarborTableRange& Source, const FMDHarborAction& Action, FString& Error);

	/** Execute sheet-level commands against this fixture only. */
	bool Sheet(const FMDHarborAction& Action, FString& Error);

	/** Anchor to the active cell's nested editor when it owns input. */
	TSharedPtr<SMDHarborMarkdownEditor> GetInputEditor() const;

	/** Keep both scope and ownership independent of the chosen document title. */
	const FString Token;
	/** Set only for the duration of a verified reference card action. */
	FString ReferenceCommand;
	const FString ScratchParent;
	const FString Root;
	TSharedPtr<SMDHarborWindow> Window;
	TSharedPtr<SWindow> Host;
	bool bOwnsRoot = false;
	bool bVisible = false;
	int32 OperationCount = 0;
	int32 ImageDrops = 0;
	TOptional<FPreedit> Preedit;
};
