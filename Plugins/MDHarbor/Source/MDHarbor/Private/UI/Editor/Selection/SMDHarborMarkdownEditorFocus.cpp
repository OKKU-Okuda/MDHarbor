/** @file SMDHarborMarkdownEditorFocus.cpp
 * Preserve active fields, caret positions and focus while regenerating widgets.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Documents/MDHarborFindIndex.h"
#include "Documents/MDHarborTextLines.h"
#include "Framework/Application/SlateApplication.h"
#include "Markdown/MDHarborMarkdownCodeBlockUtils.h"
#include "Markdown/Elements/MDHarborMarkdownElements.h"
#include "UI/Controls/MDHarborFocus.h"
#include "UI/Controls/MDHarborMarkdownRichTextMarshaller.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/SBoxPanel.h"

namespace MDHarborMarkdownEditor
{
	/** Convert an LF-normalized character offset into a Slate location. */
	FTextLocation TextOffsetToLocation(const FString& Text, int32 Offset)
	{
		const MDHarborTextLines::FLocation Location = MDHarborTextLines::Locate(Text, Offset);
		return FTextLocation(Location.Row, Location.Column);
	}

	/** Translate a visual line and column back into a bounded source offset. */
	int32 TextLocationToOffset(const FString& Text, int32 LineIndex, int32 Offset)
	{
		return MDHarborTextLines::ToOffset(Text, LineIndex, Offset);
	}
}

/** Record caret ownership and invalidate obsolete style information. */
void SMDHarborMarkdownEditor::UpdateInlineCursor(int32 BlockIndex, const FTextLocation& Location, int32 LineIndex, int32 RowIndex, int32 ColumnIndex)
{
	if (bSettingRange)
	{
		return;
	}
	MarkEditingBlock(BlockIndex, LineIndex, RowIndex, ColumnIndex);
	if (!Blocks.IsValidIndex(BlockIndex))
	{
		return;
	}

	const FString* TargetText = nullptr;
	const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	const IMDHarborMarkdownElement& Element = GetMDHarborMarkdownElement(Block.Type);
	const bool bTitle = Block.Type == EMDHarborMarkdownBlockType::Details && LineIndex == MDHarborFind::DetailsTitleLine;
	if (Element.IsTable(Block)
		&& Block.TableRows.IsValidIndex(RowIndex)
		&& Block.TableRows[RowIndex].IsValidIndex(ColumnIndex))
	{
		TargetText = &Block.TableRows[RowIndex][ColumnIndex];
	}
	else if (Element.IsListLike(Block) && Block.Lines.IsValidIndex(LineIndex))
	{
		TargetText = &Block.Lines[LineIndex];
	}
	else
	{
		TargetText = &Block.Text;
	}

	const bool bPlainRawTableCell = Element.IsTable(Block)
		&& ShouldEditTableCellAsPlainRawMarkdown(BlockIndex, RowIndex, ColumnIndex);
	// Only decorated prose needs conversion to the visible string. Titles and raw cells can be borrowed.
	FString Visible;
	if (bTitle)
	{
		TargetText = &Block.LinkTarget;
	}
	else if (!bPlainRawTableCell)
	{
		Visible = MakeInlineTextEditable(*TargetText);
		TargetText = &Visible;
	}
	ActiveInlineCursorBlockIndex = BlockIndex;
	ActiveInlineCursorLineIndex = LineIndex;
	ActiveInlineCursorRowIndex = RowIndex;
	ActiveInlineCursorColumnIndex = ColumnIndex;
	ActiveInlineCursorOffset = MDHarborTextLines::ToOffset(*TargetText, Location.GetLineIndex(), Location.GetOffset());
}

/** Track the active line and column separately from prose selection. */
void SMDHarborMarkdownEditor::UpdateCodeCursor(int32 BlockIndex, const FTextLocation& Location)
{
	if (bSuppressCodeCursorSync)
	{
		return;
	}

	ActiveCodeCursorBlockIndex = BlockIndex;
	ActiveCodeCursorLineIndex = Location.GetLineIndex();
	ActiveCodeCursorOffset = Location.GetOffset();
}

/** Rewrite a code field without recursively handling the resulting caret movement. */
void SMDHarborMarkdownEditor::SetCodeTextBoxTextAndRestoreCursor(const TSharedPtr<SMultiLineEditableTextBox>& CodeTextBox, int32 BlockIndex, const FString& NewText, const FTextLocation& CursorLocation)
{
	if (!CodeTextBox.IsValid())
	{
		return;
	}

	ActiveCodeCursorBlockIndex = BlockIndex;
	ActiveCodeCursorLineIndex = CursorLocation.GetLineIndex();
	ActiveCodeCursorOffset = CursorLocation.GetOffset();

	const bool bPreviousSuppressCodeCursorSync = bSuppressCodeCursorSync;
	bSuppressCodeCursorSync = true;
	CodeTextBox->SetText(FText::FromString(NewText));
	bSuppressCodeCursorSync = bPreviousSuppressCodeCursorSync;

	CodeTextBox->GoTo(CursorLocation);
}

/** Return the actual content width available to the table grid. */
float SMDHarborMarkdownEditor::GetTableLayoutWrapWidth(int32 BlockIndex) const
{
	// Use the space actually allotted to the table. The layout already accounts for handles and scrollbars.
	const FTableGrid* Grid = TableGrids.Find(BlockIndex);
	const float Handles = Grid && Grid->bHandles ? FMDHarborTableLayout::RowHandleWidth + FMDHarborTableLayout::AppendWidth : 0.f;
	if (TSharedPtr<SScrollBox> Viewport = TableViewports.FindRef(BlockIndex).Pin())
	{
		const float Width = Viewport->GetCachedGeometry().GetLocalSize().X;
		if (Width > 1.f)
		{
			return FMath::Max(1.f, Width - Handles - 1.f);
		}
	}
	return FMath::Max(80.f, GetCachedGeometry().GetLocalSize().X - Handles - 84.f);
}

/** Defer code focus until the replacement field has joined the layout. */
bool SMDHarborMarkdownEditor::QueueFocusForSavedCodeCursor(int32 BlockIndex)
{
	if (!Blocks.IsValidIndex(BlockIndex)
		|| !GetMDHarborMarkdownElement(Blocks[BlockIndex].Type).IsCodeBlock(Blocks[BlockIndex])
		|| ActiveCodeCursorBlockIndex != BlockIndex
		|| ActiveCodeCursorLineIndex == INDEX_NONE
		|| ActiveCodeCursorOffset == INDEX_NONE)
	{
		return false;
	}

	QueueFocusForBlockStart(BlockIndex);
	PendingFocusCursorOffset = MDHarborMarkdownEditor::TextLocationToOffset(Blocks[BlockIndex].Text, ActiveCodeCursorLineIndex, ActiveCodeCursorOffset);
	bPendingFocusAtEnd = false;
	return true;
}

/** Save an inline selection for the next widget generation. */
bool SMDHarborMarkdownEditor::QueueFocusForSavedInlineCursor(int32 BlockIndex)
{
	if (!Blocks.IsValidIndex(BlockIndex) || ActiveInlineCursorBlockIndex != BlockIndex)
	{
		return false;
	}

	const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	const IMDHarborMarkdownElement& Element = GetMDHarborMarkdownElement(Block.Type);
	const FString* TargetText = nullptr;
	if (Element.IsTable(Block)
		&& Block.TableRows.IsValidIndex(ActiveInlineCursorRowIndex)
		&& Block.TableRows[ActiveInlineCursorRowIndex].IsValidIndex(ActiveInlineCursorColumnIndex))
	{
		TargetText = &Block.TableRows[ActiveInlineCursorRowIndex][ActiveInlineCursorColumnIndex];
	}
	else if (Element.IsListLike(Block) && Block.Lines.IsValidIndex(ActiveInlineCursorLineIndex))
	{
		TargetText = &Block.Lines[ActiveInlineCursorLineIndex];
	}
	else if (ActiveInlineCursorLineIndex == INDEX_NONE
		&& ActiveInlineCursorRowIndex == INDEX_NONE
		&& ActiveInlineCursorColumnIndex == INDEX_NONE)
	{
		TargetText = &Block.Text;
	}

	if (TargetText == nullptr)
	{
		return false;
	}

	PendingFocusBlockIndex = BlockIndex;
	PendingFocusLineIndex = ActiveInlineCursorLineIndex;
	PendingFocusRowIndex = ActiveInlineCursorRowIndex;
	PendingFocusColumnIndex = ActiveInlineCursorColumnIndex;
	const bool bPlainRawTableCell = Element.IsTable(Block)
		&& ShouldEditTableCellAsPlainRawMarkdown(BlockIndex, ActiveInlineCursorRowIndex, ActiveInlineCursorColumnIndex);
	PendingFocusCursorOffset = FMath::Clamp(ActiveInlineCursorOffset, 0, bPlainRawTableCell ? TargetText->Len() : MakeInlineTextEditable(*TargetText).Len());
	bPendingFocusAtEnd = false;
	return true;
}

/** Choose the final editable field and offset of a block. */
void SMDHarborMarkdownEditor::QueueFocusForBlockEnd(int32 BlockIndex)
{
	PendingFocusBlockIndex = BlockIndex;
	PendingFocusLineIndex = INDEX_NONE;
	PendingFocusRowIndex = INDEX_NONE;
	PendingFocusColumnIndex = INDEX_NONE;
	PendingFocusCursorOffset = INDEX_NONE;
	bPendingFocusAtEnd = true;

	if (!Blocks.IsValidIndex(BlockIndex))
	{
		return;
	}

	FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	FMDHarborMarkdownElementFocusTarget FocusTarget;
	GetMDHarborMarkdownElement(Block.Type).PrepareFocusEnd(Block, FocusTarget);
	PendingFocusLineIndex = FocusTarget.LineIndex;
	PendingFocusRowIndex = FocusTarget.RowIndex;
	PendingFocusColumnIndex = FocusTarget.ColumnIndex;
	if (PendingFocusRowIndex != INDEX_NONE && PendingFocusColumnIndex != INDEX_NONE && PendingFocusLineIndex == INDEX_NONE)
	{
		PendingFocusLineIndex = 0;
	}
}

/** Choose the first editable field and offset of a block. */
void SMDHarborMarkdownEditor::QueueFocusForBlockStart(int32 BlockIndex)
{
	PendingFocusBlockIndex = BlockIndex;
	PendingFocusLineIndex = INDEX_NONE;
	PendingFocusRowIndex = INDEX_NONE;
	PendingFocusColumnIndex = INDEX_NONE;
	PendingFocusCursorOffset = INDEX_NONE;
	bPendingFocusAtEnd = false;

	if (!Blocks.IsValidIndex(BlockIndex))
	{
		return;
	}

	FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	FMDHarborMarkdownElementFocusTarget FocusTarget;
	GetMDHarborMarkdownElement(Block.Type).PrepareFocusStart(Block, FocusTarget);
	PendingFocusLineIndex = FocusTarget.LineIndex;
	PendingFocusRowIndex = FocusTarget.RowIndex;
	PendingFocusColumnIndex = FocusTarget.ColumnIndex;
	if (PendingFocusRowIndex != INDEX_NONE && PendingFocusColumnIndex != INDEX_NONE && PendingFocusLineIndex == INDEX_NONE)
	{
		PendingFocusLineIndex = 0;
	}
}

/** Cancel deferred focus without touching the current user selection. */
void SMDHarborMarkdownEditor::ClearPendingFocusTarget()
{
	PendingCellClick.Reset();
	PendingFocusBlockIndex = INDEX_NONE;
	PendingFocusLineIndex = INDEX_NONE;
	PendingFocusRowIndex = INDEX_NONE;
	PendingFocusColumnIndex = INDEX_NONE;
	PendingFocusCursorOffset = INDEX_NONE;
	bPendingFocusAtEnd = false;
	bCenterPendingFocus = false;
	PendingFocusEditableTextBox.Reset();
	PendingFocusMultiLineTextBox.Reset();
}

/** Reassign the current editing context and retire obsolete selections. */
void SMDHarborMarkdownEditor::MarkEditingBlock(int32 BlockIndex, int32 LineIndex, int32 RowIndex, int32 ColumnIndex)
{
	if (bSettingRange)
	{
		return;
	}
	if (TableMatchLine != INDEX_NONE && !bRebuilding)
	{
		ClearTableMatchText();
	}
	if (SearchTableCell && !bReadOnly && !bRebuilding)
	{
		ClearSearchHighlight();
		PendingTableReveal.Reset();
		TableRevealAttempts = 0;
	}
	if (TableRange && (TableRange->Block != BlockIndex || RowIndex != ActiveRowIndex || ColumnIndex != ActiveColumnIndex))
	{
		TableRange.Reset();
	}
	if (ProseRange && !PointerAnchor && !ProseRange->Caret.SameRow({BlockIndex, LineIndex}))
	{
		ClearProseRange();
	}
	if (!Blocks.IsValidIndex(BlockIndex))
	{
		return;
	}

	const bool bActiveTargetChanged = ActiveBlockIndex != BlockIndex
		|| ActiveLineIndex != LineIndex
		|| ActiveRowIndex != RowIndex
		|| ActiveColumnIndex != ColumnIndex;
	if (bActiveTargetChanged && SlashCommandBlockIndex != BlockIndex)
	{
		CloseSlashCommandMenu();
	}
	const bool bSelectionChanged = HasBlockSelection();
	if (bActiveTargetChanged)
	{
		if (!ProseRange && !PointerAnchor && !bRebuilding)
		{
			// Focus can move through a toolbar or a keyboard shortcut without a pointer press.
			TGuardValue<bool> Guard(bSettingRange, true);
			if (const TSharedPtr<SMDHarborTextBox> Previous = ProseBox({ActiveBlockIndex, ActiveLineIndex}))
			{
				Previous->ClearVisualSelection();
			}
		}
		ResetTypingFormat();
	}
	ActiveBlockIndex = BlockIndex;
	ActiveLineIndex = LineIndex;
	ActiveRowIndex = RowIndex;
	ActiveColumnIndex = ColumnIndex;
	ClearBlockSelection();
	if (bActiveTargetChanged || bSelectionChanged)
	{
		if (BlockList.IsValid())
		{
			BlockList->Invalidate(EInvalidateWidgetReason::LayoutAndVolatility);
		}
	}
}

/** Match the next generated text control to a deferred focus request. */
void SMDHarborMarkdownEditor::RememberPendingFocus(int32 BlockIndex, int32 LineIndex, TSharedPtr<SEditableTextBox> TextBox, int32 RowIndex, int32 ColumnIndex)
{
	if (bReadOnly)
	{
		return;
	}

	if (PendingFocusBlockIndex == BlockIndex
		&& PendingFocusLineIndex == LineIndex
		&& PendingFocusRowIndex == RowIndex
		&& PendingFocusColumnIndex == ColumnIndex
		&& TextBox.IsValid())
	{
		PendingFocusEditableTextBox = TextBox;
	}
}

/** Match the next generated text control to a deferred focus request. */
void SMDHarborMarkdownEditor::RememberPendingFocus(int32 BlockIndex, int32 LineIndex, TSharedPtr<SMDHarborTextBox> TextBox, int32 RowIndex, int32 ColumnIndex)
{
	if (bReadOnly)
	{
		return;
	}

	if (TextBox.IsValid())
	{
		const SMDHarborMarkdownEditor::FTextBoxKey Key = MakeTextBoxKey(BlockIndex, LineIndex, RowIndex, ColumnIndex);
		MultiLineTextBoxesByKey.Add(Key, TextBox);
		TextBox->DocumentActions = DocumentActions;
		const TWeakPtr<SMDHarborMarkdownEditor> Owner = SharedThis(this);
		TextBox->IsContextCurrent = [Owner, Key, Generation = WidgetGeneration, Field = TextBox.ToWeakPtr()]()
		{
			const TSharedPtr<SMDHarborMarkdownEditor> Editor = Owner.Pin();
			return Editor && Editor->WidgetGeneration == Generation && Field.IsValid()
				&& Editor->MultiLineTextBoxesByKey.FindRef(Key).Pin() == Field.Pin();
		};
		// A summary is plain text and must not inherit prose link offsets or multi-paragraph selection.
		if (LineIndex == MDHarborFind::DetailsTitleLine && Blocks.IsValidIndex(BlockIndex)
			&& Blocks[BlockIndex].Type == EMDHarborMarkdownBlockType::Details)
		{
			if (PendingFocusBlockIndex == BlockIndex && PendingFocusLineIndex == LineIndex)
			{
				PendingFocusMultiLineTextBox = TextBox;
			}
			return;
		}
		TextBox->OnPointerPlaced = [Weak = TWeakPtr<SMDHarborMarkdownEditor>(SharedThis(this)), BlockIndex, LineIndex](const FPointerEvent& Event)
		{
			TSharedPtr<SMDHarborMarkdownEditor> Editor = Weak.Pin();
			return Editor ? Editor->BeginProseDrag(Event, BlockIndex, LineIndex) : FReply::Unhandled();
		};
		if (Blocks.IsValidIndex(BlockIndex) && SupportsInlineStyle(Blocks[BlockIndex]))
		{
			// Record the same pre-edit range as keyboard input. An inert menu action must leave no deferred edit.
			TextBox->RunMenuEdit = [Owner, Field = TextBox.ToWeakPtr()](TFunctionRef<void()> Apply)
			{
				const TSharedPtr<SMDHarborMarkdownEditor> Editor = Owner.Pin();
				const TSharedPtr<SMDHarborTextBox> Input = Field.Pin();
				if (!Editor || !Input || Editor->bReadOnly || Input->IsComposing())
				{
					return;
				}
				Editor->PendingNativeEdit = CaptureNativeEdit(Input.ToSharedRef(), EKeys::Invalid);
				Apply();
				Editor->PendingNativeEdit = {};
			};
			TextBox->ExtendTextMenu = [Owner, Key](FMDHarborMenu& Menu)
			{
				const TSharedPtr<SMDHarborMarkdownEditor> Editor = Owner.Pin();
				if (!Editor || Editor->bReadOnly || Editor->HasBlockSelection() || Editor->ProseRange)
				{
					return;
				}
				const SMDHarborMarkdownEditor::FTextBoxKey Active = MakeTextBoxKey(Editor->ActiveBlockIndex, Editor->ActiveLineIndex, Editor->ActiveRowIndex, Editor->ActiveColumnIndex);
				if (Active == Key)
				{
					Editor->AppendProseCommands(Menu);
				}
			};
			BindInlineLinks(TextBox.ToSharedRef(), TAttribute<FString>::Create(TAttribute<FString>::FGetter::CreateSP(
				this, &SMDHarborMarkdownEditor::GetInlineTextForMarshaller, BlockIndex, LineIndex, RowIndex, ColumnIndex)), false);
		}
	}

	if (PendingFocusBlockIndex == BlockIndex
		&& PendingFocusLineIndex == LineIndex
		&& PendingFocusRowIndex == RowIndex
		&& PendingFocusColumnIndex == ColumnIndex
		&& TextBox.IsValid())
	{
		PendingFocusMultiLineTextBox = TextBox;
	}
}

/** Restore the caret or selection once its target has a valid layout. */
EActiveTimerReturnType SMDHarborMarkdownEditor::FocusPendingTextBox(double CurrentTime, float DeltaTime)
{
	const int32 CursorOffset = PendingFocusCursorOffset;
	if (TSharedPtr<SMDHarborTextBox> MultiLineTextBox = PendingFocusMultiLineTextBox.Pin())
	{
		if (PendingCellClick && MultiLineTextBox->GetCachedGeometry().GetLocalSize().X <= 0.f && PendingCellClickFrames++ < 2)
		{
			return EActiveTimerReturnType::Continue;
		}
		// A new preview may already own the keyboard. Preserve the editor's caret without taking focus back.
		if (MDHarborFocus::CanRestore(AsShared()))
		{
			FSlateApplication::Get().SetKeyboardFocus(MultiLineTextBox, EFocusCause::SetDirectly);
		}
		BlockList->ScrollDescendantIntoView(MultiLineTextBox, false,
			bCenterPendingFocus ? EDescendantScrollDestination::Center : EDescendantScrollDestination::IntoView, 26.f);
		if (PendingCellClick && MultiLineTextBox->GetCachedGeometry().GetLocalSize().X > 0.f)
		{
			MultiLineTextBox->GoTo(MultiLineTextBox->LocationAt(*PendingCellClick));
		}
		else if (CursorOffset != INDEX_NONE)
		{
			const FString Text = MultiLineTextBox->GetText().ToString();
			const FTextLocation End = MDHarborMarkdownEditor::TextOffsetToLocation(Text, CursorOffset);
			MultiLineTextBox->GoTo(End);
		}
		else
		{
			MultiLineTextBox->GoTo(bPendingFocusAtEnd ? ETextLocation::EndOfDocument : ETextLocation::BeginningOfDocument);
		}
		if (!bMinimumMode)
		{
			PendingProseBox = MultiLineTextBox;
			PendingProseCursor = MultiLineTextBox->GetCursorLocation();
			bKeepReadingPosition = false;
			ProseRevealFrames = 5;
		}
	}
	else if (TSharedPtr<SEditableTextBox> EditableTextBox = PendingFocusEditableTextBox.Pin())
	{
		if (MDHarborFocus::CanRestore(AsShared()))
		{
			FSlateApplication::Get().SetKeyboardFocus(EditableTextBox, EFocusCause::SetDirectly);
		}
		EditableTextBox->GoTo(bPendingFocusAtEnd ? ETextLocation::EndOfDocument : ETextLocation::BeginningOfDocument);
	}

	ClearPendingFocusTarget();
	return EActiveTimerReturnType::Stop;
}
