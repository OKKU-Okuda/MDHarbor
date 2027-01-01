/** @file Element capabilities and editing commands shared by the document model and Slate. */
#pragma once

#include "CoreMinimal.h"
#include "Markdown/MDHarborMarkdown.h"

class SMDHarborMarkdownEditor;
class SWidget;

/** Available commands in a block handle menu. */
enum class EMDHarborMarkdownElementAction : uint8
{
	Copy,
	Cut,
	Duplicate,
	Delete,
	InsertParagraphAfter,
	ConvertToParagraph,
	ConvertToHeading,
	ConvertToBulletList,
	ConvertToNumberedList,
	ConvertToCheckList,
	IncreaseHeadingLevel,
	DecreaseHeadingLevel,
	AddListLine,
	ToggleAllCheckListItems,
	AddTableRow,
	AddTableColumn,
	DeleteTableLastRow,
	DeleteTableLastColumn,
	SetTableSizeAuto,
	SetTextAlignLeft,
	SetTextAlignCenter,
	SetTextAlignRight,
	SetMediaAlignLeft,
	SetMediaAlignCenter,
	SetMediaAlignRight,
	SetMediaWidth25,
	SetMediaWidth50,
	SetMediaWidth75,
	SetMediaWidth100,
	SetNoteInfo,
	SetNoteWarn,
	SetNoteAlert,
	ToggleDetailsOpen
};

/** A labeled menu command and its tooltip. */
struct FMDHarborMarkdownElementActionDefinition
{
	EMDHarborMarkdownElementAction Action = EMDHarborMarkdownElementAction::Copy;
	FText Label;
	FText Tooltip;
};

/** Coordinates of the next editor that should receive keyboard focus. */
struct FMDHarborMarkdownElementFocusTarget
{
	int32 LineIndex = INDEX_NONE;
	int32 RowIndex = INDEX_NONE;
	int32 ColumnIndex = INDEX_NONE;
};

/** Define serialization, presentation and editing capabilities for one block kind. */
class IMDHarborMarkdownElement
{
public:
	/** Release shared element providers through their common interface. */
	virtual ~IMDHarborMarkdownElement() = default;

	/** Display name for handle tooltips and contextual controls. */
	virtual FText GetDisplayName(const FMDHarborMarkdownBlock& Block) const = 0;

	/** Serialize this element as Markdown. */
	virtual FString ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const;

	/** Create initial content for toolbar and slash-command insertion. */
	virtual FMDHarborMarkdownBlock MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const;

	/** Build the block's Slate representation. */
	virtual TSharedRef<SWidget> BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const;

	/** Build optional controls embedded in the block context menu. */
	virtual TSharedPtr<SWidget> BuildElementSpecificContextWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const;

	/** Append commands specific to the current element. */
	virtual void GetElementContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const;

	/** Append shared commands such as copy and delete. */
	void GetCommonContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const;

	/** Collect element-specific and common commands in menu order. */
	virtual void GetContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const;

	/** Return whether the inline formatting toolbar applies to this block. */
	virtual bool SupportsInlineStyle(const FMDHarborMarkdownBlock& Block) const;

	/** Return whether the text alignment toolbar applies to this block. */
	virtual bool SupportsTextAlignment(const FMDHarborMarkdownBlock& Block) const;

	/** Whether the block participates in list editing. */
	virtual bool IsListLike(const FMDHarborMarkdownBlock& Block) const;

	/** Whether any item in this list has a check state. */
	virtual bool UsesCheckedStates(const FMDHarborMarkdownBlock& Block) const;

	/** Whether the block exposes an editable table grid. */
	virtual bool IsTable(const FMDHarborMarkdownBlock& Block) const;

	/** Whether this block uses code-specific keyboard handling. */
	virtual bool IsCodeBlock(const FMDHarborMarkdownBlock& Block) const;

	/** Test a row or a whole block for structural deletion and Enter handling. */
	virtual bool IsEmpty(const FMDHarborMarkdownBlock& Block, int32 LineIndex) const;

	/** Recognize literal input that must not be parsed as a new Markdown fragment. */
	virtual bool IsPlainTextEquivalent(const FMDHarborMarkdownBlock& Block, const FString& SourceText) const;

	/** Extract the primary text to preserve when converting to another element. */
	virtual FString GetPrimaryTextForConversion(const FMDHarborMarkdownBlock& Block) const;

	/** Populate a converted block with the previous element's text. */
	virtual void ApplyPrimaryTextFromConversion(FMDHarborMarkdownBlock& NewBlock, const FString& PrimaryText, const FMDHarborMarkdownBlock& SourceBlock) const;

	/** Append a blank list row. */
	virtual bool AddTrailingLine(FMDHarborMarkdownBlock& Block) const;

	/** Insert a blank row immediately after an existing item. */
	virtual bool InsertLineAfter(FMDHarborMarkdownBlock& Block, int32 LineIndex) const;

	/** Remove one list item. */
	virtual bool RemoveLineAt(FMDHarborMarkdownBlock& Block, int32 LineIndex) const;

	/** Resolve the focus target at the beginning of the block. */
	virtual void PrepareFocusStart(FMDHarborMarkdownBlock& Block, FMDHarborMarkdownElementFocusTarget& OutTarget) const;

	/** Resolve the focus target at the end of the block. */
	virtual void PrepareFocusEnd(FMDHarborMarkdownBlock& Block, FMDHarborMarkdownElementFocusTarget& OutTarget) const;

	/** Return the heading level to retain during conversion. */
	virtual int32 GetHeadingLevelForConversion(const FMDHarborMarkdownBlock& Block) const;
};

/** Resolve the element implementation for a block kind. */
const IMDHarborMarkdownElement& GetMDHarborMarkdownElement(EMDHarborMarkdownBlockType Type);
