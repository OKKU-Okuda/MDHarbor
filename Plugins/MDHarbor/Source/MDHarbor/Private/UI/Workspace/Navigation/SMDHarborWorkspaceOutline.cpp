/** @file Maps Markdown headings to filterable, scroll-aware navigation rows. */
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "UI/Theme/MDHarborTextMetrics.h"

#include "Framework/Application/SlateApplication.h"
#include "Framework/Text/TextLayout.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborWorkspaceBar"

/** Keep the heading filter and scrollable navigation list separate. */
TSharedRef<SWidget> SMDHarborWorkspace::BuildOutline(FSimpleDelegate OnPicked)
{
	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	OutlineRows = Rows;
	OnHeadingPicked = MoveTemp(OnPicked);
	bOutlineFilterRequested = false;
	OutlineFilter.Reset();
	UpdateOutline(true);
	TSharedRef<SMDHarborSearchEntry> Search = SNew(SMDHarborSearchEntry).Style(MDHarborStyle::Search())
		.HintText(LOCTEXT("FilterOutline", "Filter headings"))
		.ToolTipText(LOCTEXT("FilterOutlineTip", "Use spaces to filter. Press Enter to go to the first heading."))
		.OnTextChanged(this, &SMDHarborWorkspace::FilterOutline)
		.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Type)
		{
			if (Type != ETextCommit::OnEnter)
			{
				return;
			}
			UpdateOutline();
			if (!VisibleHeadings.IsEmpty())
			{
				GoToHeading(VisibleHeadings[0]);
			}
		});
	OutlineSearch = Search;
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			.Visibility_Lambda([this]() { return bOutlineFilterRequested || Headings.Num() >= 6 || !OutlineFilter.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; })
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 1.f, 5.f, 7.f)[Search]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 1.f, 2.f, 7.f)
			[
				SNew(STextBlock).Text_Lambda([this]()
				{
					return FText::FromString(OutlineFilter.IsEmpty() ? FString::FromInt(Headings.Num())
						: FString::Printf(TEXT("%d / %d"), VisibleHeadings.Num(), Headings.Num()));
				}).ColorAndOpacity(MDHarborStyle::Muted)
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SScrollBox) + SScrollBox::Slot()[Rows]
		];
}

/** Restore keyboard focus after the filter becomes visible. */
void SMDHarborWorkspace::FocusOutlineFilter()
{
	// A shortcut should focus the filter even when a short outline would normally hide it.
	bOutlineFilterRequested = true;
	Invalidate(EInvalidateWidgetReason::Layout);
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSPLambda(this, [this](double, float)
	{
		if (TSharedPtr<SSearchBox> Search = OutlineSearch.Pin())
		{
			FSlateApplication::Get().SetKeyboardFocus(Search, EFocusCause::SetDirectly);
		}
		return EActiveTimerReturnType::Stop;
	}));
}

/** Normalize full-width spaces before matching heading labels. */
void SMDHarborWorkspace::FilterOutline(const FText& Value)
{
	OutlineFilter = Value.ToString().Replace(TEXT("　"), TEXT(" ")).TrimStartAndEnd();
	// Filter the existing headings without reparsing Markdown on each keystroke.
	RebuildOutlineRows();
}

/** Reveal a heading in the active surface and notify a temporary inspector. */
FReply SMDHarborWorkspace::GoToHeading(int32 Index)
{
	if (!Headings.IsValidIndex(Index))
	{
		return FReply::Handled();
	}
	if (bFinding)
	{
		CloseFind();
	}
	if (Mode == EMode::Preview)
	{
		FocusBody();
	}
	JumpToSourceLine(Headings[Index].Line, Headings[Index].Title, true);
	OutlinePositionTime = 0.;
	OnHeadingPicked.ExecuteIfBound();
	return FReply::Handled();
}

/** Return whether the visible document offset lies beneath this heading. */
bool SMDHarborWorkspace::IsCurrentHeading(int32 Index)
{
	// Share a sampled scroll position across the visible heading rows.
	const double Now = FPlatformTime::Seconds();
	if (Now >= OutlinePositionTime)
	{
		VisibleOffset = GetViewOffset();
		OutlinePositionTime = Now + .12;
	}
	return Headings.IsValidIndex(Index) && Headings[Index].Offset <= VisibleOffset
		&& (!Headings.IsValidIndex(Index + 1) || Headings[Index + 1].Offset > VisibleOffset);
}

/** Reparse the outline only on request and reuse unchanged navigation rows. */
void SMDHarborWorkspace::UpdateOutline(bool bForceRebuild)
{
	TSharedPtr<SVerticalBox> List = OutlineRows.Pin();
	if (!List)
	{
		return;
	}
	bForceRebuild |= bOutlineRowsDirty;
	bOutlineRowsDirty = false;
	if (bOutlineIndexed)
	{
		if (bForceRebuild)
		{
			RebuildOutlineRows();
		}
		return;
	}
	// Source edits invalidate the snapshot. Reparse at most once for this version of the text.
	TArray<FMDHarborMarkdownBlock> Parsed;
	FMDHarborMarkdown::Parse(Display, Parsed);
	TArray<FHeading> Next;
	bool bRebuild = bForceRebuild;
	for (const FMDHarborMarkdownBlock& Block : Parsed)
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
		const int32 Index = Next.Num();
		const FString Label = Blocks->MakeInlineTextEditable(Block.Text).TrimStartAndEnd();
		Next.Add({Label, Block.HeadingLevel, LineStarts[Line], Line + 1});
		bRebuild |= !Headings.IsValidIndex(Index) || Headings[Index].Level != Block.HeadingLevel
			|| !Headings[Index].Title.Equals(Label, ESearchCase::CaseSensitive);
	}

	// If only line numbers changed, preserve the existing row widgets and scroll position.
	bRebuild |= Next.Num() != Headings.Num();
	Headings = MoveTemp(Next);
	bOutlineIndexed = true;
	OutlinePositionTime = 0.;
	if (bRebuild)
	{
		RebuildOutlineRows();
	}
}

/** Filter by all terms and indent each visible row by its heading level. */
void SMDHarborWorkspace::RebuildOutlineRows()
{
	TSharedPtr<SVerticalBox> List = OutlineRows.Pin();
	if (!List)
	{
		return;
	}
	VisibleHeadings.Reset();
	List->ClearChildren();
	if (Headings.IsEmpty())
	{
		List->AddSlot().AutoHeight().Padding(7.f, 10.f)
		[
			SNew(STextBlock).AutoWrapText(true).LineHeightPercentage(MDHarborTextMetrics::LineHeight(135))
			.Text(LOCTEXT("NoHeadings", "This sheet has no headings yet. Choose a heading from the paragraph menu to see it here."))
			.ColorAndOpacity(MDHarborStyle::Muted)
		];
		return;
	}
	TArray<FString> Terms;
	OutlineFilter.ParseIntoArrayWS(Terms);
	for (int32 Index = 0; Index < Headings.Num(); ++Index)
	{
		const SMDHarborWorkspace::FHeading& Item = Headings[Index];
		const FText Title = Item.Title.IsEmpty() ? LOCTEXT("BlankHeading", "Untitled heading") : FText::FromString(Item.Title);
		if (Terms.ContainsByPredicate([&Item](const FString& Word) { return !Item.Title.Contains(Word); }))
		{
			continue;
		}
		VisibleHeadings.Add(Index);
		List->AddSlot().AutoHeight().Padding(0.f, 2.f)
		[
			SNew(SMDHarborButton).Tone(EMDHarborTone::Navigation).IsFocusable(false)
			.HAlign(HAlign_Fill).ContentPadding(FMargin(11.f + FMath::Clamp(Item.Level - 1, 0, 5) * 13.f, 8.f, 6.f, 8.f))
			.ToolTipText(Title)
			.Selected_Lambda([this, Index]() { return IsCurrentHeading(Index); })
			.OnClicked_Lambda([this, Index]()
			{
				UpdateOutline();
				return GoToHeading(Index);
			})
			[
				SNew(STextBlock).Text(Title).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.Font(MDHarborStyle::Font(Item.Level == 1 ? 11 : 10, Item.Level == 1))
				.ColorAndOpacity_Lambda([this, Index]() { return FSlateColor(IsCurrentHeading(Index) ? MDHarborStyle::Accent : MDHarborStyle::Text); })
			]
		];
	}
	if (VisibleHeadings.IsEmpty())
	{
		List->AddSlot().AutoHeight().Padding(7.f, 10.f)
		[
			SNew(STextBlock).AutoWrapText(true).Text(LOCTEXT("NoMatchingHeading", "No matching headings."))
			.ColorAndOpacity(MDHarborStyle::Muted)
		];
	}
}

#undef LOCTEXT_NAMESPACE
