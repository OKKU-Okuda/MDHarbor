/** @file Grouped shortcuts, template tools and file transfer controls. */
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Theme/MDHarborTextMetrics.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Extensions/MDHarborExtensions.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/Paths.h"
#include "UI/Controls/MDHarborKeycap.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Controls/SMDHarborSection.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Window/Inspector/MDHarborShortcutIndex.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SMDHarborWindow"

namespace MDHarborGuidePrivate
{
	/** Use one layout for grouped and searched shortcuts. Long translated labels can wrap. */
	static TSharedRef<SWidget> Row(const FText& Label, const FText& Keys, bool bPrimary = false)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(Label).AutoWrapText(true)
				.Font(MDHarborStyle::Font(10, bPrimary)).ColorAndOpacity(bPrimary ? MDHarborStyle::OnPrimary : MDHarborStyle::Text)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
			[
				SNew(SBox).MaxDesiredWidth(164.f)[MDHarborKeys::Keycap(Keys, true)]
			];
	}

	/** Show matching commands across collapsed sections without losing the current expansion state. */
	static void Filter(const FText& Query, const FMDHarborShortcutIndex& Index, const FMDHarborShortcutIndex& Extensions,
		SVerticalBox& Groups, SVerticalBox& Results)
	{
		const FString Text = Query.ToString().TrimStartAndEnd();
		Results.ClearChildren();
		Groups.SetVisibility(Text.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed);
		if (Text.IsEmpty())
		{
			return;
		}

		FText Last;
		const auto Match = [&Results, &Last](const FMDHarborShortcutIndex::FRow& Item)
		{
			if (!Last.EqualTo(Item.Section))
			{
				Last = Item.Section;
				Results.AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 4.f)
				[
					SNew(STextBlock).Text(Item.Section).AutoWrapText(true)
					.Font(MDHarborStyle::Font(10, true)).ColorAndOpacity(MDHarborStyle::Accent)
				];
			}
			Results.AddSlot().AutoHeight().Padding(0.f, 4.f)[Row(Item.Label, Item.Keys)];
		};
		Index.Search(Text, Match);
		Extensions.Search(Text, Match);
		if (Results.GetChildren()->Num() == 0)
		{
			Results.AddSlot().AutoHeight().Padding(0.f, 8.f)
			[
				SNew(STextBlock).Text(LOCTEXT("NoShortcutMatch", "No matching shortcuts. Try an action or a key."))
				.AutoWrapText(true).ColorAndOpacity(MDHarborStyle::Muted)
			];
		}
	}

	/** Share one live provider section between the visible guide and its search results. */
	struct FView : TSharedFromThis<FView>
	{
		TSharedRef<SVerticalBox> Groups = SNew(SVerticalBox);
		TSharedRef<SVerticalBox> Results = SNew(SVerticalBox).Tag(TEXT("MDHarbor.ShortcutResults"));
		TSharedPtr<SMDHarborSection> Section;
		TSharedPtr<SVerticalBox> Rows;
		FMDHarborShortcutIndex Index;
		FMDHarborShortcutIndex Extensions;
		FText Title = LOCTEXT("GuideExtensions", "Extension shortcuts");
		FText Query;

		/** Preserve the search text even when the result list is rebuilt by a settings change. */
		void Search(const FText& Text)
		{
			Query = Text;
			Filter(Query, Index, Extensions, *Groups, *Results);
		}

		/** Refresh only contributed rows. Keep the search field, keyboard focus and expansion state. */
		void Reload(FName)
		{
			const TArray<FMDHarborShortcutInfo> Shortcuts = FMDHarborExtensions::ListShortcuts();
			Section->SetVisibility(Shortcuts.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible);
			Rows->ClearChildren();
			Extensions = FMDHarborShortcutIndex();
			for (const FMDHarborShortcutInfo& Shortcut : Shortcuts)
			{
				const FText Label = FText::Format(INVTEXT("{0}  ·  {1}"), Shortcut.Label, FText::FromName(Shortcut.Owner));
				const FText Keys = FMDHarborShortcuts::FormatChord(Shortcut.Chord);
				Extensions.Add(Title, Label, Keys);
				Rows->AddSlot().AutoHeight().Padding(0.f, 4.f)[Row(Label, Keys)];
			}
			if (!Query.IsEmpty())
			{
				Filter(Query, Index, Extensions, *Groups, *Results);
			}
		}
	};
}

/** Keep essentials visible, with a searchable list of shortcuts from all enabled providers. */
TSharedRef<SWidget> SMDHarborWindow::BuildEditorHelp(TSharedPtr<SSearchBox>* OutSearch) const
{
	using A = MDHarborKeys::EAction;
	using MDHarborKeys::Hint;
	const TSharedRef<MDHarborGuidePrivate::FView> View = MakeShared<MDHarborGuidePrivate::FView>();
	const TSharedRef<SVerticalBox>& Guide = View->Groups;
	const TSharedRef<SVerticalBox>& Results = View->Results;
	FMDHarborShortcutIndex& Index = View->Index;
	FText Section;
	TSharedPtr<SVerticalBox> Rows;
	const auto AddSection = [&Guide, &Rows, &Section](const FText& Label)
	{
		const bool bFirst = !Rows;
		const TSharedRef<SVerticalBox> Group = SNew(SVerticalBox);
		Rows = Group;
		Section = Label;
		const TSharedRef<SMDHarborSection> Header = SNew(SMDHarborSection).InitiallyCollapsed(!bFirst)
			.HeaderContent()
			[
				SNew(STextBlock).Text(Label).Font(MDHarborStyle::Font(10, true))
				.ColorAndOpacity(MDHarborStyle::Text).AutoWrapText(true)
			]
			.BodyContent()[Group];
		Guide->AddSlot().AutoHeight().Padding(0.f, 2.f)[Header];
		return Header;
	};
	const auto AddShortcut = [&Rows, &Section, &Index](const FText& Key, const FText& Action)
	{
		Index.Add(Section, Action, Key);
		Rows->AddSlot().AutoHeight().Padding(0.f, 4.f)[MDHarborGuidePrivate::Row(Action, Key)];
	};
	const auto Add = [&AddShortcut](A Action)
	{
		AddShortcut(Hint(Action), MDHarborKeys::Label(Action));
	};
	const auto Both = [](A First, A Second)
	{
		return FText::Format(INVTEXT("{0} / {1}"), Hint(First), Hint(Second));
	};

	AddSection(LOCTEXT("GuideEssentials", "Getting started"));
	Add(A::QuickOpen);
	Add(A::StartEdit);
	AddShortcut(Hint(A::Save), LOCTEXT("HelpSave", "Save the current sheet and return to reading"));
	Add(A::QuickPreview);
	Add(A::Preferences);
	Add(A::Guide);
	AddShortcut(INVTEXT("/"), LOCTEXT("GuideSlash", "Filter options in a blank paragraph. Press Enter to insert or Esc to close."));
	Add(A::Link);
	Add(A::Undo);
	Add(A::Redo);
	Add(A::Find);
	Add(A::Replace);

	View->Section = AddSection(View->Title);
	View->Rows = Rows;
	View->Reload(NAME_None);
	FMDHarborExtensions::OnChanged().AddSP(View, &MDHarborGuidePrivate::FView::Reload);

	AddSection(LOCTEXT("GuideCanvas", "Visual editing"));
	AddShortcut(INVTEXT("/details"), LOCTEXT("GuideDetails", "Insert a collapsible section. Tab goes to the body, Shift+Tab to the heading."));
	AddShortcut(LOCTEXT("ShortcutSpace", "#   /   -   /   []  + Space"), LOCTEXT("GuideQuick", "Heading / Bullets / Checklist"));
	Add(A::Bold);
	Add(A::Italic);
	Add(A::Underline);
	Add(A::Highlight);
	Add(A::ClearFormat);
	Add(A::Strike);
	Add(A::InlineCode);
	AddShortcut(Hint(A::Unlink), LOCTEXT("GuideUnlink", "Remove a link from selected text"));
	AddShortcut(LOCTEXT("ShortcutVisit", "Ctrl+click"), LOCTEXT("GuideVisit", "Open a link in the text"));
	Add(A::Paragraph);
	Add(A::Heading1);
	Add(A::Heading2);
	Add(A::Heading3);
	Add(A::Numbered);
	Add(A::Bulleted);
	Add(A::Checklist);
	AddShortcut(Both(A::Next, A::Previous), LOCTEXT("GuideNestList", "Indent / outdent list items"));
	AddShortcut(Both(A::Confirm, A::BreakLine), LOCTEXT("GuideBreak", "Next paragraph or item / Line break"));
	AddShortcut(INVTEXT("Ctrl+↑↓ / Home / End"), LOCTEXT("GuideProseJump", "Move by paragraph or go to the start or end. Hold Shift to select."));
	Add(A::MoveUp);
	Add(A::MoveDown);
	Add(A::Duplicate);
	AddShortcut(Hint(A::CopyMarkdown), LOCTEXT("GuideProseCopy", "Copy selection as Markdown"));
	Add(A::PastePlain);
	AddSection(LOCTEXT("GuideTable", "Editing tables"));
	Rows->AddSlot().AutoHeight().Padding(0.f, 4.f)
	[
		SNew(STextBlock).AutoWrapText(true).LineHeightPercentage(MDHarborTextMetrics::LineHeight(120)).ColorAndOpacity(MDHarborStyle::Text)
		.Text(LOCTEXT("GuideTableIntro", "Choose Table and select a size in the grid. Drag row numbers or column letters to select a range, then drag again to move it. Full width fits the table to the text area."))
	];
	AddShortcut(Hint(A::Paste), LOCTEXT("GuideTablePaste", "Paste a range into an empty paragraph or cell"));
	AddShortcut(Both(A::Next, A::Previous), LOCTEXT("GuideCell", "Next / previous cell"));
	AddShortcut(Hint(A::GoToCell), LOCTEXT("GuideCellJump", "Go to cell or range (B8, B2:D8, A:C, 2:8)"));
	AddShortcut(Hint(A::AddRow), LOCTEXT("GuideAfter", "Add a row while editing or fill multiple selected cells with a value"));
	Add(A::InsertTableColumn);
	Add(A::InsertTableContent);
	AddShortcut(Hint(A::AfterTable), LOCTEXT("GuideExit", "Add a paragraph below the table"));
	AddShortcut(Both(A::Cancel, A::Rename), LOCTEXT("GuideCellMode", "Select a cell / edit the selected cell"));
	AddShortcut(Hint(A::Confirm), LOCTEXT("GuideCellConfirm", "Start editing a selection or confirm and move down in a regular cell"));
	AddShortcut(Hint(A::BreakLine), LOCTEXT("GuideCellBreak", "Insert a line break in a cell"));
	AddShortcut(LOCTEXT("ShortcutDrag", "Drag / Shift+click"), LOCTEXT("GuideMerge", "Select a range and choose Merge. Select a merged cell and choose Unmerge."));
	Rows->AddSlot().AutoHeight().Padding(0.f, 4.f)
	[
		SNew(STextBlock).AutoWrapText(true).LineHeightPercentage(MDHarborTextMetrics::LineHeight(120)).ColorAndOpacity(MDHarborStyle::Text)
		.Text(LOCTEXT("GuideMergeText", "Merged text appears on separate lines from left to right, then top to bottom. Unmerging restores the original layout if the line count is unchanged. Otherwise all text stays in the top-left cell. Select headers and body cells separately."))
	];
	AddShortcut(LOCTEXT("ShortcutExtend", "Shift+arrow"), LOCTEXT("GuideExtend", "Extend the cell selection"));
	AddShortcut(Both(A::SelectColumn, A::SelectRow), LOCTEXT("GuideBand", "Select column / select row with a cell selected"));
	Add(A::SelectTable);
	AddShortcut(LOCTEXT("ShortcutMove", "Alt+Shift+arrow"), LOCTEXT("GuideBandMove", "Move rows up or down / columns left or right"));
	AddShortcut(Both(A::Duplicate, A::FillRight), LOCTEXT("GuideFill", "Fill down / right from the selection"));
	AddShortcut(INVTEXT("PageUp / PageDown"), LOCTEXT("GuidePage", "Move one screen through the table. Hold Shift to select."));
	AddShortcut(LOCTEXT("ShortcutWheel", "Shift+wheel"), LOCTEXT("GuidePan", "Scroll horizontally in a wide table"));
	AddShortcut(Both(A::Link, A::Assets), LOCTEXT("GuideCellAsset", "Set a cell link / choose an asset"));
	Rows->AddSlot().AutoHeight().Padding(0.f, 4.f)
	[
		SNew(STextBlock).AutoWrapText(true).LineHeightPercentage(MDHarborTextMetrics::LineHeight(120)).ColorAndOpacity(MDHarborStyle::Text)
		.Text(LOCTEXT("GuideTableFill", "Select two numbers and drag the bottom-right handle to extend the series. Orange marks values that will be overwritten. Hold Ctrl when releasing to repeat, or double-click to fill blanks below.\nUse Size to allocate extra space to one column or equalize selected rows or columns."))
	];
	AddSection(LOCTEXT("GuideAsset", "Working with assets"));
	AddShortcut(FText::Format(INVTEXT("{0} / /asset"), Hint(A::Assets)), LOCTEXT("GuidePick", "Choose an asset to insert"));
	AddShortcut(Hint(A::Paste), LOCTEXT("GuideRef", "Convert copied references to links"));
	Rows->AddSlot().AutoHeight().Padding(0.f, 4.f)
	[
		SNew(STextBlock).AutoWrapText(true).LineHeightPercentage(MDHarborTextMetrics::LineHeight(120)).ColorAndOpacity(MDHarborStyle::Text)
		.Text(LOCTEXT("GuideCB", "Drag assets from the Content Browser into the text. Right-click an asset and choose Open related document to return to the sheet that references it."))
	];
	AddSection(LOCTEXT("GuideImages", "Inserting and adjusting images"));
	AddShortcut(FText::Format(INVTEXT("/image / {0}"), Hint(A::Paste)), LOCTEXT("GuideImageFiles", "Choose an image or paste image files copied in Windows"));
	AddShortcut(LOCTEXT("ShortcutImage", "Click image"), LOCTEXT("GuideImagePosition", "Choose scale and alignment at the top. Drag an edge to resize or press Esc to cancel."));
	AddSection(LOCTEXT("GuideBlock", "Select blocks with the left handle"));
	AddShortcut(LOCTEXT("ShortcutSelect", "Shift+click / Shift+↑↓"), LOCTEXT("GuideRange", "Select a range"));
	AddShortcut(Both(A::MoveUp, A::MoveDown), LOCTEXT("GuideMove", "Move together"));
	AddShortcut(FText::Format(INVTEXT("{0} / {1}"), Both(A::Duplicate, A::DeleteSelection), Hint(A::Cancel)), LOCTEXT("GuideDuplicate", "Duplicate / Delete / Deselect"));
	AddSection(LOCTEXT("HelpSheet", "Sheets and text"));
	AddShortcut(LOCTEXT("ShortcutAddSheet", "+ on the sheet bar"), LOCTEXT("HelpAddSheet", "Create a blank sheet and enter a name"));
	AddShortcut(FText::Format(LOCTEXT("ShortcutRenameSheet", "Double-click tab / {0}"), Hint(A::Rename)), LOCTEXT("HelpRenameSheet", "Rename a sheet. Press Enter to confirm or Esc to cancel."));
	Add(A::Source);
	Add(A::Split);
	Add(A::FindNext);
	Add(A::FindPrevious);
	Add(A::PreviousSheet);
	Add(A::NextSheet);
	Add(A::Back);
	Add(A::Forward);
	Add(A::Library);
	Add(A::Focus);
	Add(A::PageWidth);
	Add(A::ZoomIn);
	Add(A::ZoomOut);
	Add(A::ZoomReset);
	Add(A::Outline);
	Add(A::FindDocument);
	Add(A::Reload);
	AddSection(LOCTEXT("HelpRaw", "Editing in source and split views"));
	AddShortcut(Hint(A::Link), LOCTEXT("HelpLink", "Insert link"));
	AddShortcut(Both(A::Next, A::Previous), LOCTEXT("HelpIndent", "Indent / Outdent"));
	AddShortcut(Hint(A::Confirm), LOCTEXT("HelpEnter", "Continue list or exit on empty item"));
	AddSection(LOCTEXT("HelpDraft", "Drafts and saving"));
	Rows->AddSlot().AutoHeight()
	[
		SNew(STextBlock).AutoWrapText(true).LineHeightPercentage(MDHarborTextMetrics::LineHeight(120)).ColorAndOpacity(MDHarborStyle::Text)
		.Text(FText::Format(LOCTEXT("HelpDraftText", "Text is saved automatically as a draft for each sheet. Open sheets marked with a yellow dot using Edit draft. To also save the title, status, owner and tags, press {0} before switching sheets."), Hint(A::Save)))
	];

	// Keep the field outside both result lists so typing never loses focus.
	const TSharedRef<SMDHarborSearchEntry> Search = SNew(SMDHarborSearchEntry).Style(MDHarborStyle::Search()).Tag(TEXT("MDHarbor.ShortcutSearch"))
		.HintText(LOCTEXT("FindShortcut", "Search actions or shortcuts…"))
		.OnTextChanged_Lambda([View](const FText& Query) { View->Search(Query); });
	if (OutSearch)
	{
		*OutSearch = Search;
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[Search]
		+ SVerticalBox::Slot().AutoHeight()[Results]
		+ SVerticalBox::Slot().AutoHeight()[Guide];
}

/** Name the active sheet and document before offering template creation. */
TSharedRef<SWidget> SMDHarborWindow::BuildTemplatePanel() const
{
	const FMDHarborSheet* CurrentSheet = FindSheetById(CurrentSheetId);
	const FText Empty = LOCTEXT("NoSelection", "None selected");
	const FText DocumentTitle = bHasCurrentSpec ? FText::FromString(CurrentSpec.Title) : Empty;
	const FText SheetTitle = CurrentSheet ? FText::FromString(CurrentSheet->Title) : Empty;
	return SNew(SMDHarborSection).Icon(EMDHarborIcon::Template).InitiallyCollapsed(true)
		.HeaderContent()
		[
			SNew(STextBlock).Text(LOCTEXT("TemplateHelpTitle", "Templates")).Font(MDHarborStyle::Font(10, true))
			.ColorAndOpacity(MDHarborStyle::Text)
		]
		.BodyContent()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(FText::Format(LOCTEXT("TemplateCurrentSpecLabel", "Document: {0}"), DocumentTitle))
				.Font(MDHarborStyle::Font(10)).ColorAndOpacity(MDHarborStyle::Text).AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f)
			[
				SNew(STextBlock).Text(FText::Format(LOCTEXT("TemplateCurrentSheetLabel", "Sheet: {0}"), SheetTitle))
				.Font(MDHarborStyle::Font(10)).ColorAndOpacity(MDHarborStyle::Muted).AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)
			[
				SNew(STextBlock).Text(LOCTEXT("TemplateHelpCreate", "Save the current document or sheet as a template in the New menu."))
				.AutoWrapText(true).Font(MDHarborStyle::Font(9)).ColorAndOpacity(MDHarborStyle::Muted)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SMDHarborButton).Icon(EMDHarborIcon::Document).HAlign(HAlign_Left)
				.Text(LOCTEXT("SaveSpecTemplateButton", "Save document as template"))
				.ToolTipText(LOCTEXT("SaveSpecTemplateTooltip", "Save the entire document as a template."))
				.IsEnabled_Lambda([this]() { return bHasCurrentSpec && !bSheetLoadFailed && Service.IsValid(); })
				.OnClicked(this, &SMDHarborWindow::SaveCurrentSpecAsTemplate)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SMDHarborButton).Icon(EMDHarborIcon::Sheets).HAlign(HAlign_Left)
				.Text(LOCTEXT("SaveSheetTemplateButton", "Save sheet as template"))
				.ToolTipText(LOCTEXT("SaveSheetTemplateTooltip", "Save only the current sheet as a template."))
				.IsEnabled_Lambda([this]() { return bHasCurrentSpec && !bSheetLoadFailed && Service.IsValid() && !CurrentSheetId.IsEmpty(); })
				.OnClicked(this, &SMDHarborWindow::SaveCurrentSheetAsTemplate)
			]
		];
}

/** Undo history can retain files that no longer occur in the sheet. Only active images need a reminder. */
bool SMDHarborWindow::HasDraftImages() const
{
	return bHasCurrentSpec && bIsEditing && !CurrentDraftAttachments.IsEmpty();
}

/** Offer the existing publish action without copying files, reading the draft or committing input on menu open. */
TSharedRef<SWidget> SMDHarborWindow::BuildDraftImageGuide()
{
	const FMDHarborSheet* Sheet = FindSheetById(CurrentSheetId);
	if (!HasDraftImages() || !Sheet || !Service)
	{
		return SNullWidget::NullWidget;
	}

	// Mirror the sheet-relative destination used on save. Never expose the private staging directory.
	const FString Directory = FPaths::ConvertRelativePathToFull(Service->GetRootDir() / CurrentSpec.Id);
	FString Relative = Directory / TEXT("Attachments");
	if (!FPaths::MakePathRelativeTo(Relative, *(FPaths::GetPath(Directory / Sheet->Path) + TEXT("/"))))
	{
		Relative = TEXT("Attachments");
	}

	// A popup can outlive a page change. Do not publish a different sheet from a retained button.
	const auto CanSave = [Owner = TWeakPtr<SMDHarborWindow>(SharedThis(this)), Target = VisiblePage]()
	{
		const TSharedPtr<SMDHarborWindow> Window = Owner.Pin();
		return Window && !Window->bShuttingDown && Target.IsSame(Window->VisiblePage) && !Window->HasPendingPageLoad()
			&& Window->HasDraftImages() && Window->CanSaveCurrentSpec();
	};
	return SNew(SBorder).BorderImage(MDHarborStyle::Round()).BorderBackgroundColor(MDHarborStyle::Surface).Padding(10.f)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Font(MDHarborStyle::Font(10, true)).ColorAndOpacity(MDHarborStyle::Draft)
			.AutoWrapText(true).Text(FText::Format(LOCTEXT("ImageCount", "Images only in this draft · {0}"),
				FText::AsNumber(CurrentDraftAttachments.Num())))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f, 0.f, 9.f)
		[
			SNew(STextBlock).Tag(TEXT("MDHarbor.ImagePath")).Font(MDHarborStyle::Font(10))
			.ColorAndOpacity(MDHarborStyle::Text).AutoWrapText(true).LineHeightPercentage(MDHarborTextMetrics::LineHeight(125))
			.Text(FText::Format(LOCTEXT("ImagePath", "Save to create relative image links. Share the saved Markdown and keep the {0} folder in its original location."),
				FText::FromString(Relative + TEXT("/"))))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SMDHarborButton).Tag(TEXT("MDHarbor.SaveDraftImages")).Icon(EMDHarborIcon::Check)
			.Tone(EMDHarborTone::Primary).HAlign(HAlign_Fill).IsEnabled_Lambda(CanSave)
			.OnClicked(FOnClicked::CreateSPLambda(this, [this, CanSave]()
			{
				const auto CanSaveAfterClose = CanSave;
				const TSharedRef<SMDHarborWindow> Window = SharedThis(this);
				if (!CanSaveAfterClose())
				{
					return FReply::Handled();
				}
				FSlateApplication::Get().DismissAllMenus();
				return CanSaveAfterClose() ? Window->SaveCurrentSpec() : FReply::Handled();
			}))
			[
				MDHarborGuidePrivate::Row(LOCTEXT("SaveImages", "Save sheet and images"), MDHarborKeys::Hint(MDHarborKeys::EAction::Save), true)
			]
		]
	];
}

/** Lay out import commands vertically so translations never compete for horizontal space. */
TSharedRef<SWidget> SMDHarborWindow::BuildExportPanel()
{
	using EIcon = EMDHarborIcon;
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(9.f, 7.f)
		[
			SNew(STextBlock).Text(LOCTEXT("TransferPanelTitle", "Export / import"))
			.Font(MDHarborStyle::Font(12, true)).ColorAndOpacity(MDHarborStyle::Text)
		]
		+ SVerticalBox::Slot().AutoHeight()[BuildDraftImageGuide()]
		+ SVerticalBox::Slot().AutoHeight().Padding(9.f, 8.f)
		[
			SNew(STextBlock).AutoWrapText(true).LineHeightPercentage(MDHarborTextMetrics::LineHeight(130))
			.Text(LOCTEXT("ShareBundle", "Export includes all saved sheets and the attached images they use. Drafts are excluded. Share the entire exported folder to keep the links working."))
			.Font(MDHarborStyle::Font(10)).ColorAndOpacity(MDHarborStyle::Muted)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SMDHarborButton).Icon(EIcon::Download).HAlign(HAlign_Left)
			.Text(CurrentSpec.bHasDraft || HasEditableChanges() ? LOCTEXT("ExportSaved", "Export saved version") : LOCTEXT("ExportSpecButton", "Export"))
			.ContentPadding(FMargin(9.f, 9.f))
			.OnClicked(this, &SMDHarborWindow::ExportCurrentSpec)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SMDHarborButton).Icon(EIcon::Folder).HAlign(HAlign_Left)
			.Text(LOCTEXT("ImportSpecButton", "Import folder")).ContentPadding(FMargin(9.f, 9.f))
			.OnClicked(this, &SMDHarborWindow::ImportSpecFolder)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SMDHarborButton).Icon(EIcon::Upload).HAlign(HAlign_Left)
			.Text(LOCTEXT("ImportMarkdownButton", "Import Markdown")).ContentPadding(FMargin(9.f, 9.f))
			.OnClicked(this, &SMDHarborWindow::ImportMarkdownFile)
		];
}

#undef LOCTEXT_NAMESPACE
