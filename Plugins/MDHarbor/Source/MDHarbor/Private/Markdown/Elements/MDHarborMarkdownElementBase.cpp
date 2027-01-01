/** @file Default element behavior and common context menu actions. */
#include "Markdown/Elements/MDHarborMarkdownElementTypes.h"

#include "Markdown/Elements/MDHarborMarkdownElementHelpers.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "Widgets/SNullWidget.h"

#define LOCTEXT_NAMESPACE "MDHarborMarkdownElements"

/** Serialize this element as Markdown. */
FString IMDHarborMarkdownElement::ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const
{
	return MDHarborMarkdownElements::IsNonLeftAlignment(Block.TextAlignment)
		? MDHarborMarkdownElements::ComposeAlignedTextBlockHtml(Block, TEXT("p"), TEXT("paragraph"), MDHarborMarkdownElements::ComposeInlineHtml(Block.Text))
		: Block.Text;
}

/** Create initial content for toolbar and slash-command insertion. */
FMDHarborMarkdownBlock IMDHarborMarkdownElement::MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const
{
	FMDHarborMarkdownBlock Block;
	Block.Type = Type;
	Block.Text = FString();
	return Block;
}

/** Build the block's Slate representation. */
TSharedRef<SWidget> IMDHarborMarkdownElement::BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
{
	return SNullWidget::NullWidget;
}

/** Build optional controls embedded in the block context menu. */
TSharedPtr<SWidget> IMDHarborMarkdownElement::BuildElementSpecificContextWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
{
	return nullptr;
}

/** Append commands specific to the current element. */
void IMDHarborMarkdownElement::GetElementContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const
{
}

/** Append shared commands such as copy and delete. */
void IMDHarborMarkdownElement::GetCommonContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const
{
	OutActions.Add({ EMDHarborMarkdownElementAction::Copy, LOCTEXT("CopyBlock", "Copy"), LOCTEXT("CopyBlockTooltip", "Copy the selected blocks as Markdown.") });
	OutActions.Add({ EMDHarborMarkdownElementAction::Cut, LOCTEXT("CutBlock", "Cut"), LOCTEXT("CutBlockTooltip", "Cut the selected blocks as Markdown.") });
	OutActions.Add({ EMDHarborMarkdownElementAction::Duplicate, LOCTEXT("DuplicateBlock", "Duplicate"), LOCTEXT("DuplicateBlockTooltip", "Duplicate the selected blocks.") });
	OutActions.Add({ EMDHarborMarkdownElementAction::Delete, LOCTEXT("DeleteBlock", "Delete"), LOCTEXT("DeleteBlockTooltip", "Delete the selected blocks.") });
}

/** Collect element-specific and common commands in menu order. */
void IMDHarborMarkdownElement::GetContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const
{
	GetElementContextActions(Block, OutActions);
	GetCommonContextActions(Block, OutActions);
}

/** Return whether the inline formatting toolbar applies to this block. */
bool IMDHarborMarkdownElement::SupportsInlineStyle(const FMDHarborMarkdownBlock& Block) const
{
	return false;
}

/** Return whether the text alignment toolbar applies to this block. */
bool IMDHarborMarkdownElement::SupportsTextAlignment(const FMDHarborMarkdownBlock& Block) const
{
	return false;
}

/** Whether the block participates in list editing. */
bool IMDHarborMarkdownElement::IsListLike(const FMDHarborMarkdownBlock& Block) const
{
	return false;
}

/** Whether any item in this list has a check state. */
bool IMDHarborMarkdownElement::UsesCheckedStates(const FMDHarborMarkdownBlock& Block) const
{
	return false;
}

/** Whether the block exposes an editable table grid. */
bool IMDHarborMarkdownElement::IsTable(const FMDHarborMarkdownBlock& Block) const
{
	return false;
}

/** Whether this block uses code-specific keyboard handling. */
bool IMDHarborMarkdownElement::IsCodeBlock(const FMDHarborMarkdownBlock& Block) const
{
	return false;
}

/** Test a row or a whole block for structural deletion and Enter handling. */
bool IMDHarborMarkdownElement::IsEmpty(const FMDHarborMarkdownBlock& Block, int32 LineIndex) const
{
	return FStringView(Block.Text).TrimStart().IsEmpty();
}

/** Recognize literal input that must not be parsed as a new Markdown fragment. */
bool IMDHarborMarkdownElement::IsPlainTextEquivalent(const FMDHarborMarkdownBlock& Block, const FString& SourceText) const
{
	return false;
}

/** Extract the primary text to preserve when converting to another element. */
FString IMDHarborMarkdownElement::GetPrimaryTextForConversion(const FMDHarborMarkdownBlock& Block) const
{
	return Block.Text;
}

/** Populate a converted block with the previous element's text. */
void IMDHarborMarkdownElement::ApplyPrimaryTextFromConversion(FMDHarborMarkdownBlock& NewBlock, const FString& PrimaryText, const FMDHarborMarkdownBlock& SourceBlock) const
{
	NewBlock.Text = PrimaryText;
}

/** Append a blank list row. */
bool IMDHarborMarkdownElement::AddTrailingLine(FMDHarborMarkdownBlock& Block) const
{
	return false;
}

/** Insert a blank row immediately after an existing item. */
bool IMDHarborMarkdownElement::InsertLineAfter(FMDHarborMarkdownBlock& Block, int32 LineIndex) const
{
	return false;
}

/** Remove one list item. */
bool IMDHarborMarkdownElement::RemoveLineAt(FMDHarborMarkdownBlock& Block, int32 LineIndex) const
{
	return false;
}

/** Resolve the focus target at the beginning of the block. */
void IMDHarborMarkdownElement::PrepareFocusStart(FMDHarborMarkdownBlock& Block, FMDHarborMarkdownElementFocusTarget& OutTarget) const
{
}

/** Resolve the focus target at the end of the block. */
void IMDHarborMarkdownElement::PrepareFocusEnd(FMDHarborMarkdownBlock& Block, FMDHarborMarkdownElementFocusTarget& OutTarget) const
{
}

/** Return the heading level to retain during conversion. */
int32 IMDHarborMarkdownElement::GetHeadingLevelForConversion(const FMDHarborMarkdownBlock& Block) const
{
	return 2;
}

namespace MDHarborMarkdownElements
{
	/** Create an element with the supplied localized display name. */
	FNamedElement::FNamedElement(const FText& InDisplayName)
		: DisplayName(InDisplayName)
	{
	}

	/** Display name for handle tooltips and contextual controls. */
	FText FNamedElement::GetDisplayName(const FMDHarborMarkdownBlock& Block) const
	{
		// Return the label shown on block controls.
		return DisplayName;
	}
}

#undef LOCTEXT_NAMESPACE
