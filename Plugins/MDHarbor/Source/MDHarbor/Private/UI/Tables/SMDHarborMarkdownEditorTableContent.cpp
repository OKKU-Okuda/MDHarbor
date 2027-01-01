/** @file SMDHarborMarkdownEditorTableContent.cpp
 * Place scoped Markdown elements inside a selected or actively edited cell.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "UI/Controls/MDHarborMenu.h"

#include "Extensions/Commands/Catalog/MDHarborCatalog.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/Tables/SMDHarborTableGrid.h"
#include "Widgets/SNullWidget.h"

/** Resolve a complete merged cell or a single ordinary cell to its source coordinates. */
TOptional<FIntPoint> SMDHarborMarkdownEditor::SingleTableCell() const
{
	const TOptional<FMDHarborTableRange> Range = CurrentTableRange();
	if (!Range || !TableSupportsRange(Range->Block))
	{
		return {};
	}
	const FTableGrid* Grid = TableGrids.Find(Range->Block);
	if (!Grid || !Grid->Order.IsValidIndex(Range->First().Y))
	{
		return {};
	}
	const FMDHarborMarkdownBlock& Block = Blocks[Range->Block];
	const FIntPoint Origin(Range->First().X, Grid->Order[Range->First().Y]);
	if (!Block.TableRows.IsValidIndex(Origin.Y) || !Block.TableRows[Origin.Y].IsValidIndex(Origin.X))
	{
		return {};
	}
	if (Range->Size() == FIntPoint(1, 1))
	{
		return Origin;
	}
	const FIntRect* Span = Block.TableModel.MergeAt(Origin);
	if (Span && Span->Min == Origin && Span->Max == Range->Last() + FIntPoint(1, 1))
	{
		return Origin;
	}
	return {};
}

/** Delay mounting the child editor until the user actually chooses an element. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableContentMenu()
{
	if (!SingleTableCell())
	{
		return SNullWidget::NullWidget;
	}
	return BuildMinimumModeAddBlockMenu(INDEX_NONE);
}

/** Anchor the keyboard menu to the visible cell, including a pinned header after scrolling. */
void SMDHarborMarkdownEditor::OpenTableContentMenu()
{
	if (!SingleTableCell() || !FSlateApplication::IsInitialized() || !FSlateApplication::Get().FindWidgetWindow(AsShared()))
	{
		return;
	}
	const FTableGrid& Grid = TableGrids.FindChecked(ActiveBlockIndex);
	const TSharedPtr<SMDHarborTableGrid> Panel = Grid.Panel.Pin();
	const TOptional<FMDHarborTableRange> Range = CurrentTableRange();
	FVector2D Location = GetCachedGeometry().LocalToAbsolute(FVector2D(12., 36.));
	if (Panel && Range && Panel->X.Ready() && Panel->Y.Ready())
	{
		const FIntPoint Cell = Range->First();
		const float X = Panel->X.Start(Cell.X) + (Cell.X == 0 ? Grid.FirstColumnOffset : 0.f);
		const float Y = Panel->Y.Start(Cell.Y) + (Cell.Y == 0 ? Grid.HeaderOffset : 0.f);
		Location = Panel->GetCachedGeometry().LocalToAbsolute(FVector2D(X + 6.f, Y + 24.f));
	}
	FMDHarborMenu::OpenContext(AsShared(), BuildTableContentMenu(), Location);
}

/** Resolve registered commands at execution time. Cancelled pickers never insert an empty paragraph. */
bool SMDHarborMarkdownEditor::InsertNestedCommand(const FString& Command, FDelegateHandle Registration, int32 InsertIndex)
{
	if (bReadOnly || !PrepareForEditorCommand() || HasOpenSlashMenu())
	{
		return false;
	}
	if (!bMinimumMode)
	{
		const TOptional<FIntPoint> Origin = SingleTableCell();
		if (!Origin)
		{
			return false;
		}
		if (!Registration.IsValid())
		{
			// An unsupported command must leave the selected range intact.
			const MDHarborCatalog::FDefinition* Entry = MDHarborCatalog::FCatalog::Find(Command);
			if (!Entry || !Entry->Supports(EMDHarborCommandScope::Cell))
			{
				return false;
			}
		}
		const bool bSelected = HasTableRange();
		if (bSelected || !ActiveCellEditor.IsValid())
		{
			FocusTableCell(ActiveBlockIndex, Origin->Y, Origin->X, true);
		}
		const TSharedPtr<SMDHarborMarkdownEditor> Child = ActiveCellEditor.Pin();
		if (!Child || Child->CommandScope != EMDHarborCommandScope::Cell)
		{
			return false;
		}
		// From a selection append below the last element. From a caret insert below its current block.
		const int32 At = !bSelected && Child->Blocks.IsValidIndex(Child->ActiveBlockIndex)
			? Child->ActiveBlockIndex + 1 : Child->Blocks.Num();
		return Child->InsertNestedCommand(Command, Registration, At);
	}

	const uint32 Generation = WidgetGeneration;
	TArray<FMDHarborMarkdownBlock> Result;
	const bool bBlank = Blocks.Num() == 1 && Blocks[0].Type == EMDHarborMarkdownBlockType::Paragraph
		&& Blocks[0].Text.IsEmpty() && GetMarkdownText().IsEmpty();
	const int32 At = bBlank ? 0 : FMath::Clamp(InsertIndex, 0, Blocks.Num());
	if (Registration.IsValid())
	{
		if (!FMDHarborCommands::MakeExtension(Command, Registration, FMDHarborCommands::SurfaceId(CommandScope), Result))
		{
			return false;
		}
	}
	else
	{
		const MDHarborCatalog::FDefinition* Entry = MDHarborCatalog::FCatalog::Find(Command);
		if (!Entry || !Entry->Supports(CommandScope))
		{
			return false;
		}
		FMDHarborMarkdownBlock Block;
		if (!FMDHarborCommands::MakeBuiltIn(Command, Block))
		{
			return false;
		}
		if (Block.Type == EMDHarborMarkdownBlockType::Image)
		{
			return InsertImportedImageSnippetsAt(At, bBlank ? 1 : 0);
		}
		Result.Add(MoveTemp(Block));
	}
	// A modal factory can replace the document or invalidate the requested insertion point.
	if (bReadOnly || WidgetGeneration != Generation || Result.IsEmpty())
	{
		return false;
	}
	for (FMDHarborMarkdownBlock& Block : Result)
	{
		Block.SourceStartOffset = Block.SourceEndOffset = INDEX_NONE;
	}
	if (bBlank)
	{
		Blocks.RemoveAt(0);
	}
	Blocks.Insert(MoveTemp(Result), At);
	ClearBlockSelection();
	ClearProseRange();
	ResetTypingFormat();
	PendingNativeEdit = {};
	QueueFocusForBlockStart(At);
	ActiveBlockIndex = At;
	ActiveLineIndex = PendingFocusLineIndex;
	RebuildBlockList();
	NotifyMarkdownChanged();
	return true;
}
