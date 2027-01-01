/** @file SMDHarborMarkdownEditorTableClipboard.cpp
 * Transfer rectangular table selections to and from spreadsheets using quoted TSV.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Integrations/MDHarborAssetLinks.h"
#include "Tables/MDHarborTableTsv.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "MDHarborTableClipboard"

/** Validate a pasted rectangle and apply it in display order as a single edit. */
bool SMDHarborMarkdownEditor::PasteTableRange(const FString& Text, FText* OutIssue)
{
	if (OutIssue)
	{
		*OutIssue = FText::GetEmpty();
	}
	const auto Reject = [OutIssue](const FText& Message)
	{
		if (OutIssue)
		{
			*OutIssue = Message;
		}
		return false;
	};
	if (bReadOnly || bMinimumMode || HasBlockSelection() || !Blocks.IsValidIndex(ActiveBlockIndex))
	{
		return false;
	}
	FMDHarborMarkdownBlock& Block = Blocks[ActiveBlockIndex];
	const bool bCreate = Block.Type == EMDHarborMarkdownBlockType::Paragraph && Block.Text.IsEmpty();
	if (!bCreate && !IsEditingCell())
	{
		return false;
	}
	if (const TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin(); !bCreate && Cell && Cell->Blocks.IsValidIndex(Cell->ActiveBlockIndex)
		&& Cell->Blocks[Cell->ActiveBlockIndex].Type == EMDHarborMarkdownBlockType::CodeBlock)
	{
		return false;
	}

	TArray<TArray<FString>> Incoming;
	const bool bCells = HasTableRange();
	if (bCells && TableRange->Size() == FIntPoint(1, 1))
	{
		// Preserve the display name when pasting a single copied asset reference.
		const TArray<FString> Objects = FMDHarborAssetLinks::ParseCopiedReferences(Text);
		if (Objects.Num() == 1)
		{
			FLinkSelection Selected;
			if (!ReadLinkSelection(Selected) || !Selected.Cell)
			{
				return Reject(LOCTEXT("Asset", "Select text in a cell before pasting an asset reference as a link."));
			}
			const FString Label = Selected.Label.IsEmpty() ? FMDHarborAssetLinks::Name(Objects[0]) : Selected.Label;
			return WriteLinkSelection(Selected, Label, TEXT("ueasset:") + Objects[0]);
		}
	}
	const FMDHarborTableTsv::EReadResult Result = FMDHarborTableTsv::Read(Text, Incoming, bCells);
	if (Result != FMDHarborTableTsv::EReadResult::Success)
	{
		if (!bCells)
		{
			return false;
		}
		const bool bTooLarge = Result == FMDHarborTableTsv::EReadResult::TooLarge;
		return Reject(bTooLarge ? LOCTEXT("ClipboardLimit", "Paste up to 2,048 cells and 524,288 characters at a time.")
			: LOCTEXT("Inconsistent", "Check the number of columns and the quotation marks. Paste prose inside a cell."));
	}
	if (bCreate)
	{
		// A tab or indentation in one line of prose should not create a table in an empty paragraph.
		if (Incoming.Num() < 2)
		{
			return false;
		}
		Block.Type = EMDHarborMarkdownBlockType::Table;
		Block.TableRows = MoveTemp(Incoming);
		ActiveRowIndex = ActiveColumnIndex = 0;
	}
	else
	{
		if (!TableSupportsRange(ActiveBlockIndex))
		{
			return false;
		}
		const FTableGrid* View = TableGrids.Find(ActiveBlockIndex);
		TArray<int32> Order = View ? View->Order : GetTableDisplayRowOrder(ActiveBlockIndex);
		const int32 Start = bCells ? TableRange->First().Y : Order.IndexOfByKey(ActiveRowIndex);
		const int32 Left = bCells ? TableRange->First().X : ActiveColumnIndex;
		if (Start == INDEX_NONE)
		{
			return false;
		}
		FIntPoint Size(Incoming[0].Num(), Incoming.Num());
		const FIntRect* Span = Block.TableModel.MergeAt({Left, Start});
		const bool bOneMerged = Span && Size == FIntPoint(1, 1) && Span->Min == FIntPoint(Left, Start)
			&& (!bCells || Span->Contains(TableRange->Last()));
		// Tile a smaller source only when it covers the selection exactly.
		if (bCells && !bOneMerged && TableRange->Size().X % Size.X == 0 && TableRange->Size().Y % Size.Y == 0)
		{
			const int64 Copies = int64(TableRange->Size().X / Size.X) * (TableRange->Size().Y / Size.Y);
			if (Copies * Text.Len() > FMDHarborTableRange::MaxGeneratedCharacters)
			{
				return Reject(LOCTEXT("RepeatLimit", "Repeating the text exceeds the character limit. Select a smaller destination."));
			}
			Size = TableRange->Size();
		}
		const FMDHarborTableRange Target{ActiveBlockIndex, {Left, Start}, {Left + Size.X - 1, Start + Size.Y - 1}};
		if (!bOneMerged && (Target.TouchesMerge(Block.TableModel.Merges) || (bCells && TableRange->TouchesMerge(Block.TableModel.Merges))))
		{
			return Reject(LOCTEXT("MergedPaste", "Cannot paste across merged cells. Unmerge them or paste elsewhere."));
		}
		const int32 Height = FMath::Max(Block.TableRows.Num(), Start + Size.Y);
		const int32 Width = FMath::Max(Block.TableRows[0].Num(), Left + Size.X);
		if ((Height > Block.TableRows.Num() || Width > Block.TableRows[0].Num())
			&& int64(Height) * Width > FMDHarborTableRange::MaxExpandedCells)
		{
			return Reject(LOCTEXT("ExpansionLimit", "Pasting can expand the table by up to 2,048 cells. Change the starting point or range."));
		}
		// Map visible rows back to their source indices while a temporary sort is active.
		while (Order.Num() < Height)
		{
			Order.Add(Block.TableRows.AddDefaulted());
		}
		for (int32 R = 0; R < Size.Y; ++R)
		{
			TArray<FString>& Dest = Block.TableRows[Order[Start + R]];
			if (Dest.Num() < Width)
			{
				Dest.SetNum(Width);
			}
			const TArray<FString>& From = Incoming[R % Incoming.Num()];
			for (int32 C = 0; C < Size.X; ++C)
			{
				Dest[Left + C] = From[C % From.Num()];
			}
		}
		if (bCells)
		{
			EnsureTableShape(Block);
			ResetTypingFormat();
			RefreshTableRange(bOneMerged ? *TableRange : Target);
			return true;
		}
	}
	EnsureTableShape(Block);
	ResetTypingFormat();
	CloseSlashCommandMenu();
	PendingFocusBlockIndex = ActiveBlockIndex;
	PendingFocusLineIndex = ActiveLineIndex = 0;
	PendingFocusRowIndex = ActiveRowIndex;
	PendingFocusColumnIndex = ActiveColumnIndex;
	PendingFocusCursorOffset = 0;
	bPendingFocusAtEnd = false;
	RebuildBlockList();
	NotifyMarkdownChanged(ActiveBlockIndex);
	return true;
}

/** Copy the current display order. Sorting again would silently move a key that is still being edited. */
FString SMDHarborMarkdownEditor::TableAsTsv(int32 BlockIndex) const
{
	if (!TableSupportsRange(BlockIndex))
	{
		return {};
	}
	const TArray<TArray<FString>>& Rows = Blocks[BlockIndex].TableRows;
	const FMDHarborTableRange All{BlockIndex, {0, 0}, {Rows[0].Num() - 1, Rows.Num() - 1}};
	if (const FTableGrid* Grid = TableGrids.Find(BlockIndex); Grid && Grid->Order.Num() == Rows.Num())
	{
		return FMDHarborTableTsv::Write(Rows, Grid->Order, All);
	}

	// A preview or background copy may have no mounted grid.
	return FMDHarborTableTsv::Write(Rows, GetTableDisplayRowOrder(BlockIndex), All);
}

/** Copy the full table to the system clipboard. */
void SMDHarborMarkdownEditor::CopyTableRange(int32 BlockIndex)
{
	const FString Text = TableAsTsv(BlockIndex);
	if (!Text.IsEmpty())
	{
		FPlatformApplicationMisc::ClipboardCopy(*Text);
	}
}

/** Export the selection in display order, optionally reducing Markdown to visible text. */
FString SMDHarborMarkdownEditor::SelectedTableAsTsv(bool bDisplayOnly) const
{
	if (!HasTableRange())
	{
		return {};
	}
	const TArray<int>& Order = TableGrids.FindChecked(TableRange->Block).Order;
	const FMDHarborMarkdownBlock& Block = Blocks[TableRange->Block];
	FMDHarborTableRange Range = *TableRange;
	// A single merged value is one clipboard field. A larger selection retains the complete grid.
	if (const FIntRect* Span = Block.TableModel.MergeAt(Range.First()); Span && Span->Contains(Range.Last()))
	{
		Range.Anchor = Range.Caret = Span->Min;
	}

	FMDHarborTableTsv::FDisplayText DisplayText;
	if (bDisplayOnly)
	{
		DisplayText = [this](const FString& Source) { return MakeInlineTextEditable(Source); };
	}
	return FMDHarborTableTsv::Write(Block.TableRows, Order, Range, DisplayText);
}

/** Copy the selection before clearing it for a cut. */
void SMDHarborMarkdownEditor::CopySelectedTableCells(bool bCut, bool bDisplayOnly)
{
	const FString Text = SelectedTableAsTsv(bDisplayOnly);
	if (Text.IsEmpty())
	{
		return;
	}
	FPlatformApplicationMisc::ClipboardCopy(*Text);
	if (bCut)
	{
		ApplyTableRange([](FString& Cell) { Cell.Reset(); });
	}
}

/** Paste into the selection and surface validation errors. */
void SMDHarborMarkdownEditor::PasteSelectedTableCells()
{
	if (!HasTableRange())
	{
		return;
	}
	FString Text;
	FPlatformApplicationMisc::ClipboardPaste(Text);
	if (Text.IsEmpty())
	{
		return;
	}
	FText Issue;
	if (!PasteTableRange(Text, &Issue))
	{
		ShowTableIssue(Issue.IsEmpty() ? LOCTEXT("NotPasted", "Check the cell selection and paste again.") : Issue);
	}
}

/** Show a transient report without taking keyboard focus from the table. */
void SMDHarborMarkdownEditor::ShowTableIssue(const FText& Message)
{
	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().FindWidgetWindow(AsShared()))
	{
		return;
	}
	FNotificationInfo Info(Message);
	Info.ExpireDuration = 4.f;
	Info.bUseLargeFont = false;
	FSlateNotificationManager::Get().AddNotification(Info);
}

#undef LOCTEXT_NAMESPACE
