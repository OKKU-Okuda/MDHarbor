/** @file View lifecycle and synchronization between Markdown source, visual editing and preview. */
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "UI/Theme/MDHarborTextMetrics.h"
#include "Storage/Loading/MDHarborSheetLoader.h"

#include "Algo/BinarySearch.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Text/TextLayout.h"
#include "HAL/PlatformTime.h"
#include "Styling/CoreStyle.h"
#include "UI/Controls/MDHarborSourceMarshaller.h"
#include "UI/Theme/MDHarborLayout.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/SBoxPanel.h"

#define LOCTEXT_NAMESPACE "MDHarborWorkspace"

/** Build the source and block views once and share their surrounding navigation controls. */
void SMDHarborWorkspace::Construct(const FArguments& InArgs)
{
	LastEditMode = InArgs._PreferredMode;
	SheetNavigation = InArgs._SheetTabs;
	ZoomPercent = InArgs._ZoomPercent;
	ZoomLabel = FText::AsPercent(ZoomPercent * .01);
	bExpandPage = InArgs._ExpandPage;
	OnMarkdownChanged = InArgs._OnMarkdownChanged;
	OnImageFilesDropped = InArgs._OnImageFilesDropped;
	OnImageInsertRequested = InArgs._OnImageInsertRequested;
	OnReferencePicker = InArgs._OnReferencePicker;
	OnEditAt = InArgs._OnEditAt;
	const TSharedRef<const FMDHarborTextActions> Actions = MakeDocumentActions();
	const auto ShowNavigation = [Focus = InArgs._FocusMode]()
	{
		return Focus.Get(false) ? EVisibility::Collapsed : EVisibility::Visible;
	};

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[BuildFindBar()]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SAssignNew(SplitView, SSplitter)
			+ SSplitter::Slot().Value(0.5f)
			[
				SNew(SVerticalBox)
				.Visibility_Lambda([this]() { return ShowsSource() ? EVisibility::Visible : EVisibility::Collapsed; })
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder).Padding(FMargin(10.f, 5.f))
					.BorderImage(MDHarborStyle::Solid()).BorderBackgroundColor(MDHarborStyle::Tools)
					.Visibility_Lambda([this]() { return bReadOnly ? EVisibility::Collapsed : EVisibility::Visible; })
					[ BuildSourceBar() ]
				]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SDPIScaler).DPIScale(this, &SMDHarborWorkspace::ReadingScale)
					[
						SAssignNew(SourceBox, SMDHarborTextBox).Style(MDHarborStyle::EditorField())
						.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Mono"), 11))
						.Marshaller(MakeShared<FMDHarborSourceMarshaller>())
						.Margin(FMargin(21.f, 17.f))
						.LineHeightPercentage(MDHarborTextMetrics::Body)
						.AutoWrapText(true)
						.ClearTextSelectionOnFocusLoss(false)
						.AllowMultiLine(true)
						.ClearKeyboardFocusOnCommit(false)
						.SelectAllTextWhenFocused(false)
						.IsReadOnly_Lambda([this]() { return bReadOnly; })
						.HintText(LOCTEXT("SourceHint", "Enter Markdown…"))
						.OnTextChanged(this, &SMDHarborWorkspace::SourceChanged)
						.OnCursorMoved(this, &SMDHarborWorkspace::CursorMoved)
						.OnKeyDownHandler(this, &SMDHarborWorkspace::HandleSourceKey)
					]
				]
			]
			+ SSplitter::Slot().Value(0.5f)
			[
				SAssignNew(Blocks, SMDHarborMarkdownEditor)
				.HistoryTools(BuildHistoryTools())
				.DocumentActions(Actions)
				.ReadingScale(this, &SMDHarborWorkspace::ReadingScale)
				.ExpandPage(this, &SMDHarborWorkspace::IsPageExpanded)
				.Visibility_Lambda([this]() { return Mode == EMode::Source ? EVisibility::Collapsed : EVisibility::Visible; })
				.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateSP(this, &SMDHarborWorkspace::BlocksChanged))
				.OnImageFilesDropped(InArgs._OnImageFilesDropped)
				.OnImageFilesImported(InArgs._OnImageFilesImported)
				.OnResolveDraftImage(InArgs._OnResolveDraftImage)
				.OnImageInsertRequested(InArgs._OnImageInsertRequested)
				.OnAssetPicker(InArgs._OnAssetPicker)
				.OnReferencePicker(InArgs._OnReferencePicker)
				.OnSheetPicker(InArgs._OnSheetPicker)
				.OnEditAt(InArgs._PreviewOnly ? FOnMDHarborEditAt() : FOnMDHarborEditAt::CreateSP(this, &SMDHarborWorkspace::EditAt))
				.OnLinkTargetBroken(InArgs._OnLinkTargetBroken)
				.OnLinkOpenRequested(InArgs._OnLinkOpenRequested)
				.OnLinkBrowseRequested(InArgs._OnLinkBrowseRequested)
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SVerticalBox).Visibility_Lambda(ShowNavigation)
			+ SVerticalBox::Slot().AutoHeight()[MDHarborStyle::Rule()]
			+ SVerticalBox::Slot().AutoHeight()[BuildSheetBar(InArgs._SheetTabs)]
			+ SVerticalBox::Slot().AutoHeight()[BuildStatusBar()]
		]
	];
	SourceBox->DocumentActions = Actions;
}

/** Update the widget for the current geometry, real time and elapsed frame time. */
void SMDHarborWorkspace::Tick(const FGeometry& Geometry, double Time, float DeltaTime)
{
	// Adapt the split orientation and restore source visibility after a layout change.
	SCompoundWidget::Tick(Geometry, Time, DeltaTime);
	if (bFinding)
	{
		// Reorient existing rows without moving focus, committing text or interrupting an IME.
		const EOrientation Direction = FMDHarborLayout::FindOrientation(Geometry.GetLocalSize().X);
		if (FindControls->GetOrientation() != Direction)
		{
			FindControls->SetOrientation(Direction);
			ReplaceControls->SetOrientation(Direction);
		}
	}
	if (Mode == EMode::Split)
	{
		const auto Size = Geometry.GetLocalSize();
		const EOrientation Orientation = FMDHarborLayout::SplitOrientation(Size.X, Size.Y);
		if (SplitView->GetOrientation() != Orientation)
		{
			if (!bPreviewPending)
			{
				Blocks->KeepVisibleContent();
			}
			SplitView->SetOrientation(Orientation);
			RevealAfterResize = Caret;
		}
	}
	if (RevealAfterResize != INDEX_NONE)
	{
		const FTextLocation Location = LocationAt(FMath::Clamp(RevealAfterResize, 0, Display.Len()));
		if (ShowsSource())
		{
			SourceBox->ScrollTo(Location);
		}
		RevealAfterResize = INDEX_NONE;
	}
}

/** Reflow the page while retaining the visible block. */
FReply SMDHarborWorkspace::TogglePageWidth()
{
	bExpandPage = !bExpandPage;
	if (Mode != EMode::Source && !bPreviewPending)
	{
		Blocks->KeepVisibleContent();
	}
	Invalidate(EInvalidateWidgetReason::Layout);
	return FReply::Handled();
}

/** Scale the document and preserve the current reading position. Zero resets the scale. */
FReply SMDHarborWorkspace::Zoom(int32 Delta)
{
	const int32 Next = Delta == 0 ? 100 : FMath::Clamp(ZoomPercent + Delta, 80, 150);
	if (Next != ZoomPercent)
	{
		// Scale the existing controls without rebuilding Markdown, the selection or edit history.
		if (ShowsSource())
		{
			RevealAfterResize = Caret;
		}
		if (Mode != EMode::Source && !bPreviewPending)
		{
			Blocks->KeepVisibleContent();
		}
		ZoomPercent = Next;
		ZoomLabel = FText::AsPercent(ZoomPercent * .01);
		Invalidate(EInvalidateWidgetReason::Layout);
	}
	return FReply::Handled();
}

/** Detach the document history and capture an active block selection at the given offset. */
TSharedRef<FMDHarborEditSession> SMDHarborWorkspace::ReleaseSession(int32 Offset)
{
	TSharedRef<FMDHarborEditSession> State = MakeShared<FMDHarborEditSession>();
	if (!bReadOnly && !bFinding && Mode == EMode::Blocks)
	{
		State->Selection = Blocks->CaptureViewSelection(Offset);
	}
	State->Document = MoveTemp(Document);
	return State;
}

/** Load one sheet, restoring an editing session only when its text still matches. */
void SMDHarborWorkspace::Open(const FString& Markdown, const FString& BaseDir, bool bInReadOnly, int32 InitialOffset,
	FMDHarborEditSession* Resume, FMDHarborPreparedText* Prepared, bool bRestoreFocus)
{
	const SMDHarborMarkdownEditor::FViewSelection* Previous = nullptr;
	if (Resume && !bInReadOnly && Resume->Document.GetText().Equals(Markdown, ESearchCase::CaseSensitive))
	{
		if (Resume->Selection && Resume->Selection->Offset == InitialOffset)
		{
			Previous = &Resume->Selection.GetValue();
		}
		Document = MoveTemp(Resume->Document);
		Document.EndTypingGroup();
	}
	else
	{
		Document.Open(Markdown);
	}
	bReadOnly = bInReadOnly;
	bFinding = bReplacing = false;
	BeforeReplace.Reset();
	FocusBeforeFind.Reset();
	FindSelection.Reset();
	Caret = 0;
	RefreshIndex(Prepared);
	Blocks->SetImageBaseDir(BaseDir);
	Switch(bReadOnly ? EMode::Preview : LastEditMode, true, InitialOffset, bRestoreFocus ? Previous : nullptr, Prepared, bRestoreFocus);
}

/** Switch between reading and the preferred editing mode. */
void SMDHarborWorkspace::SetReadOnly(bool bInReadOnly)
{
	if (bInReadOnly && !bReadOnly && !PrepareForEditorCommand())
	{
		return;
	}
	bReadOnly = bInReadOnly;
	Switch(bReadOnly ? EMode::Preview : LastEditMode);
}

/** Return the source caret or a restorable position in the visible blocks. */
int32 SMDHarborWorkspace::GetViewOffset() const
{
	if (ShowsSource())
	{
		return Caret;
	}
	const int32 Offset = Blocks->GetViewOffset();
	return Offset == INDEX_NONE ? Caret : Offset;
}

/** Defer to the current viewport after scrolling away or opening a separate search. */
bool SMDHarborWorkspace::IsShowingSearchHit(int32 Line, int32 ViewOffset) const
{
	return !bFinding && !ShowsSource() && Blocks->GetSearchHitLine() == Line
		&& LocationAt(ViewOffset).GetLineIndex() + 1 == Line;
}

/** A visible page can contain many editable blocks. Rebuilding it must preserve the actual editing position. */
int32 SMDHarborWorkspace::GetRestyleOffset() const
{
	if (!bReadOnly && Mode == EMode::Blocks && !bFinding)
	{
		const int32 Active = Blocks->GetEditingOffset();
		if (Active != INDEX_NONE)
		{
			return Active;
		}
	}
	return GetViewOffset();
}

/** Give focus to the active editor, including its first empty paragraph. */
void SMDHarborWorkspace::FocusBody()
{
	if (Mode == EMode::Blocks && Document.GetText().IsEmpty() && Blocks->FocusEmptyParagraph())
	{
		return;
	}
	if (ShowsSource())
	{
		FSlateApplication::Get().SetKeyboardFocus(SourceBox, EFocusCause::SetDirectly);
	}
	else
	{
		FSlateApplication::Get().SetKeyboardFocus(Blocks, EFocusCause::SetDirectly);
	}
}

/** Relay a request to start editing at a specific reading position. */
FReply SMDHarborWorkspace::EditAt(int32 Offset)
{
	LastEditMode = EMode::Blocks;
	if (bReadOnly)
	{
		return OnEditAt.IsBound() ? OnEditAt.Execute(Offset) : FReply::Unhandled();
	}
	Switch(EMode::Blocks, false, Offset);
	return FReply::Handled();
}

/** Preserve view and selection across visual, source, split and reading modes. */
void SMDHarborWorkspace::Switch(EMode Value, bool bOpening, int32 InitialOffset,
	const SMDHarborMarkdownEditor::FViewSelection* Resume, FMDHarborPreparedText* Prepared, bool bRestoreFocus)
{
	if (bReadOnly && Value == EMode::Blocks)
	{
		return;
	}
	// Non-focusable mode buttons do not commit a focused language field or an IME composition.
	if (!bOpening && Mode != Value && !PrepareForEditorCommand())
	{
		return;
	}
	BeforeSheetSource.Reset();
	if (Mode != Value)
	{
		++CommandRevision;
		BeforeReplace.Reset();
	}
	const bool bSourceWasVisible = ShowsSource();
	const bool bKeepPreview = !bOpening && !bPreviewPending && (Mode == EMode::Preview || Mode == EMode::Split)
		&& (Value == EMode::Preview || Value == EMode::Split);
	if (InitialOffset != INDEX_NONE)
	{
		Caret = FMath::Clamp(InitialOffset, 0, Display.Len());
	}
	else if (!bOpening && !bSourceWasVisible)
	{
		const int32 Visible = Blocks->GetViewOffset();
		const int32 Editing = Visible == INDEX_NONE ? Blocks->GetEditingOffset() : Visible;
		if (Editing != INDEX_NONE)
		{
			Caret = FMath::Clamp(Editing, 0, Display.Len());
		}
	}
	if (bOpening || InitialOffset != INDEX_NONE || bFinding)
	{
		SelectionBeforeSource.Reset();
	}
	else if (Mode == EMode::Blocks && Value != Mode)
	{
		SelectionBeforeSource = Blocks->CaptureViewSelection(Caret);
	}
	const SMDHarborMarkdownEditor::FViewSelection* Previous = Value == EMode::Blocks && SelectionBeforeSource && SelectionBeforeSource->Offset == Caret
		? &SelectionBeforeSource.GetValue() : nullptr;
	if (Value == EMode::Blocks && Resume && Resume->Offset == Caret)
	{
		Previous = Resume;
	}
	Mode = Value;
	if (!bReadOnly && Mode != EMode::Preview)
	{
		LastEditMode = Mode;
	}
	if (Mode != EMode::Source)
	{
		if (!bKeepPreview)
		{
			RenderBlocks(bRestoreFocus && Mode == EMode::Blocks && (!bOpening || InitialOffset != INDEX_NONE) ? Caret : INDEX_NONE, false, Previous, Prepared);
		}
		Blocks->JumpToSourceLine(LocationAt(Caret).GetLineIndex() + 1, FString(), InitialOffset != INDEX_NONE,
			bOpening && InitialOffset == INDEX_NONE ? INDEX_NONE : Caret);
	}
	if (ShowsSource() && (!bSourceWasVisible || bOpening))
	{
		SyncSource(Caret, Caret, bRestoreFocus && (!bOpening || InitialOffset != INDEX_NONE));
	}
	if (!ShowsSource())
	{
		bReplacing = false;
		if (bRestoreFocus && (!bOpening || Previous) && (!Previous || !Blocks->ResumeProseSelection(*Previous)))
		{
			FSlateApplication::Get().SetKeyboardFocus(Blocks, EFocusCause::SetDirectly);
		}
	}
	if (Value == EMode::Blocks)
	{
		SelectionBeforeSource.Reset();
	}
	Invalidate(EInvalidateWidgetReason::Layout);
	if (bFinding && Matches.IsValidIndex(MatchIndex))
	{
		RevealMatch();
	}
}

/** Render the current source and optionally restore selection or history position. */
void SMDHarborWorkspace::RenderBlocks(int32 RestoreOffset, bool bHistory,
	const SMDHarborMarkdownEditor::FViewSelection* Previous, FMDHarborPreparedText* Prepared)
{
	TGuardValue<bool> Guard(bUpdating, true);
	bPreviewPending = false;
	Blocks->SetMarkdownText(Document.GetText(), Mode != EMode::Blocks, RestoreOffset, bHistory, Previous,
		Prepared ? &Prepared->Blocks : nullptr);
}

/** Index normalized source offsets, line ending styles and active search results. */
void SMDHarborWorkspace::RefreshIndex(FMDHarborPreparedText* Prepared)
{
	++CommandRevision;
	SelectionBeforeSource.Reset();
	bOutlineIndexed = false;
	int32 LineEndings;
	if (Prepared && !Prepared->Starts.IsEmpty())
	{
		Display = MoveTemp(Prepared->Display);
		LineStarts = MoveTemp(Prepared->Starts);
		LineEndings = Prepared->Endings;
		// Reuse worker-parsed headings before the visual editor takes ownership of the blocks.
		if (!Prepared->Blocks.IsEmpty())
		{
			Headings.Reset();
			for (const FMDHarborMarkdownBlock& Block : Prepared->Blocks)
			{
				if (Block.Type != EMDHarborMarkdownBlockType::Heading)
				{
					continue;
				}
				const int32 Line = MDHarborFind::FRow::ContentLine(Block, Display, LineStarts);
				if (Line == INDEX_NONE)
				{
					continue;
				}
				const FString Label = Blocks->MakeInlineTextEditable(Block.Text).TrimStartAndEnd();
				Headings.Add({Label, Block.HeadingLevel, LineStarts[Line], Line + 1});
			}
			bOutlineIndexed = true;
			bOutlineRowsDirty = true;
		}
	}
	else
	{
		LineEndings = FMDHarborPreparedText::Index(Document.GetText(), Display, LineStarts);
	}
	LineEndingName = LineEndings <= 1 ? TEXT("LF") : LineEndings == 2 ? TEXT("CRLF") : LineEndings == 4 ? TEXT("CR") : NSLOCTEXT("MDHarbor", "MixedLineEndings", "Mixed line endings").ToString();
	Caret = FMath::Clamp(Caret, 0, Display.Len());
	FindRows.Reset();
	RefreshMatches();
}

/** Convert a display offset into a zero-based Slate line and column. */
FTextLocation SMDHarborWorkspace::LocationAt(int32 Offset) const
{
	if (LineStarts.IsEmpty())
	{
		return FTextLocation(0, 0);
	}
	Offset = FMath::Clamp(Offset, 0, Display.Len());
	const int32 Line = Algo::UpperBound(LineStarts, Offset) - 1;
	return FTextLocation(Line, Offset - LineStarts[Line]);
}

/** Convert a Slate line and column into a bounded display offset. */
int32 SMDHarborWorkspace::OffsetAt(const FTextLocation& Location) const
{
	const int32 Line = Location.GetLineIndex();
	if (!LineStarts.IsValidIndex(Line))
	{
		return Display.Len();
	}
	const int32 End = LineStarts.IsValidIndex(Line + 1) ? LineStarts[Line + 1] - 1 : Display.Len();
	return FMath::Clamp(LineStarts[Line] + Location.GetOffset(), LineStarts[Line], End);
}

/** Track the source caret and reveal the matching block in a split preview. */
void SMDHarborWorkspace::CursorMoved(const FTextLocation& Location)
{
	if (bUpdating)
	{
		return;
	}
	const int32 PreviousLine = LocationAt(Caret).GetLineIndex();
	Caret = OffsetAt(Location);
	if (SelectionBeforeSource && SelectionBeforeSource->Offset != Caret)
	{
		SelectionBeforeSource.Reset();
	}
	// Follow explicit source caret moves, leaving the preview free to scroll independently.
	if (Mode == EMode::Split && !bPreviewPending && !bFinding && SourceBox->HasFocusedDescendants()
		&& PreviousLine != Location.GetLineIndex())
	{
		Blocks->JumpToSourceLine(Location.GetLineIndex() + 1);
	}
}

/** Record an edit immediately and debounce rendering of the split preview. */
void SMDHarborWorkspace::SourceChanged(const FText& Value)
{
	if (bReadOnly || bUpdating || !ShowsSource())
	{
		return;
	}
	const FString Markdown = FMDHarborDocument::FromDisplay(Document.GetText(), Value.ToString());
	const double Now = FPlatformTime::Seconds();
	if (!Document.Edit(Markdown, Now, !SMDHarborTextBox::IsApplyingComposition()))
	{
		return;
	}
	RefreshIndex();
	Caret = OffsetAt(SourceBox->GetCursorLocation());
	OnMarkdownChanged.ExecuteIfBound(Document.GetText());
	if (Mode == EMode::Split)
	{
		bPreviewPending = true;
		PreviewDueTime = Now + 0.32;
		if (!bPreviewTimerRegistered)
		{
			bPreviewTimerRegistered = true;
			RegisterActiveTimer(0.12f, FWidgetActiveTimerDelegate::CreateSP(this, &SMDHarborWorkspace::RefreshPreview));
		}
	}
}

/** Refresh the split preview after typing has paused. */
EActiveTimerReturnType SMDHarborWorkspace::RefreshPreview(double Time, float DeltaTime)
{
	if (bPreviewPending && Mode == EMode::Split)
	{
		if (FPlatformTime::Seconds() < PreviewDueTime)
		{
			return EActiveTimerReturnType::Continue;
		}
		RenderBlocks();
		if (!bFinding)
		{
			Blocks->JumpToSourceLine(LocationAt(Caret).GetLineIndex() + 1);
		}
	}
	bPreviewTimerRegistered = false;
	return EActiveTimerReturnType::Stop;
}

/** Accept a visual editor update and notify the document owner. */
void SMDHarborWorkspace::BlocksChanged(const FString& Value)
{
	if (bUpdating || bReadOnly || Mode != EMode::Blocks)
	{
		return;
	}
	if (Document.Edit(Value, FPlatformTime::Seconds(), Blocks->IsTypingChange() && !SMDHarborTextBox::IsApplyingComposition(), Blocks->GetTableEdit()))
	{
		RefreshIndex();
		OnMarkdownChanged.ExecuteIfBound(Document.GetText());
	}
}

/** Select a normalized source range with optional keyboard focus. */
void SMDHarborWorkspace::SelectSource(int32 Start, int32 End, bool bFocus)
{
	if (bFocus)
	{
		FSlateApplication::Get().SetKeyboardFocus(SourceBox, EFocusCause::SetDirectly);
	}
	SourceBox->GoTo(LocationAt(Start));
	if (End > Start)
	{
		SourceBox->SelectText(LocationAt(Start), LocationAt(End));
	}
	Caret = End;
}

/** Replace the source view without treating the update as a new edit. */
void SMDHarborWorkspace::SyncSource(int32 Start, int32 End, bool bFocus)
{
	TGuardValue<bool> Guard(bUpdating, true);
	SourceBox->SetText(FText::FromString(Display));
	SelectSource(Start, End, bFocus);
}

/** Capture the current source selection for one editing command. */
FMDHarborSourceEdit SMDHarborWorkspace::Selection() const
{
	if (!SourceBox->AnyTextSelected())
	{
		const int32 Cursor = OffsetAt(SourceBox->GetCursorLocation());
		return {Display, Cursor, Cursor};
	}
	const FTextSelection Range = SourceBox->GetSelection();
	return {Display, OffsetAt(Range.GetBeginning()), OffsetAt(Range.GetEnd())};
}

/** Apply a source edit or replacement and synchronize only the open views. */
void SMDHarborWorkspace::CommitEdit(const FMDHarborSourceEdit& Edit, bool bFindReplacement)
{
	if (bReadOnly || (!ShowsSource() && !bFindReplacement))
	{
		return;
	}
	const FString Value = FMDHarborDocument::FromDisplay(Document.GetText(), Edit.Text);
	if (Document.Edit(Value, FPlatformTime::Seconds(), false))
	{
		RefreshIndex();
		OnMarkdownChanged.ExecuteIfBound(Document.GetText());
		// Keep focus in the find field and update only the visible replacement targets.
		if (ShowsSource())
		{
			SyncSource(Edit.Start, Edit.End, !bFindReplacement);
		}
		else
		{
			Caret = Edit.End;
		}
		if (Mode != EMode::Source)
		{
			RenderBlocks();
			Blocks->JumpToSourceLine(LocationAt(Caret).GetLineIndex() + 1);
		}
	}
}

/** Apply undo or redo and restore any recorded table selection. */
FReply SMDHarborWorkspace::History(bool bRedo)
{
	if (bReadOnly)
	{
		return FReply::Unhandled();
	}
	const TOptional<FMDHarborTableEdit> SelectionToRestore = Document.GetTableHistory(bRedo);
	int32 Offset = 0;
	if (bRedo ? Document.Redo(Offset) : Document.Undo(Offset))
	{
		RefreshIndex();
		Caret = Offset;
		if (ShowsSource())
		{
			SyncSource(Caret, Caret, true);
		}
		if (Mode != EMode::Source)
		{
			if (!ShowsSource())
			{
				FSlateApplication::Get().SetKeyboardFocus(Blocks, EFocusCause::SetDirectly);
			}
			RenderBlocks(Mode == EMode::Blocks ? Caret : INDEX_NONE, true);
			if (SelectionToRestore && Mode == EMode::Blocks)
			{
				Blocks->RestoreTableSelection(*SelectionToRestore, bRedo);
			}
			Blocks->JumpToSourceLine(LocationAt(Caret).GetLineIndex() + 1);
		}
		OnMarkdownChanged.ExecuteIfBound(Document.GetText());
	}
	return FReply::Handled();
}

/** Insert Markdown through the currently active editor. */
void SMDHarborWorkspace::InsertMarkdown(const FString& Snippet)
{
	if (bReadOnly || Snippet.IsEmpty())
	{
		return;
	}
	if (ShowsSource())
	{
		FMDHarborSourceEdit Edit = Selection();
		Edit.Replace(FMDHarborDocument::ForDisplay(Snippet));
		Edit.Start = Edit.End;
		CommitEdit(Edit);
	}
	else
	{
		if (Mode == EMode::Preview)
		{
			Switch(EMode::Blocks);
		}
		Blocks->InsertMarkdownSnippet(Snippet);
	}
}

/** Insert staged media at a hit-tested block position or the source caret. */
void SMDHarborWorkspace::InsertDroppedMedia(const FString& Snippet, int32 InsertAt)
{
	if (bReadOnly || Snippet.IsEmpty())
	{
		return;
	}
	if (ShowsSource())
	{
		InsertSourceBlocks(Snippet, InsertAt);
	}
	else
	{
		if (Mode == EMode::Preview)
		{
			Switch(EMode::Blocks);
		}
		Blocks->InsertMarkdownSnippet(Snippet, InsertAt);
	}
}

/** Reveal a one-based source line in every visible pane. */
void SMDHarborWorkspace::JumpToSourceLine(int32 Line, const FString& Label, bool bHeading)
{
	if (LineStarts.IsValidIndex(Line - 1))
	{
		Caret = LineStarts[Line - 1];
		if (ShowsSource())
		{
			SelectSource(Caret, Caret, bHeading || Label.IsEmpty());
		}
	}
	if (Mode != EMode::Source)
	{
		if (bPreviewPending)
		{
			RenderBlocks();
		}
		if (bHeading)
		{
			Blocks->JumpToHeading(Line, Label);
		}
		else
		{
			Blocks->JumpToSourceLine(Line, Label);
		}
	}
}

#undef LOCTEXT_NAMESPACE
