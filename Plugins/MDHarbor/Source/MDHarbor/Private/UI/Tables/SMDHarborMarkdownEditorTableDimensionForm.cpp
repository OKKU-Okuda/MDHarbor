/** @file SMDHarborMarkdownEditorTableDimensionForm.cpp
 * Stage and validate table dimensions before applying one layout edit.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Controls/SMDHarborEntry.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "UI/Controls/MDHarborKeycap.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Input/NumericTypeInterface.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborTableDimensions"

namespace MDHarborTableDimensionsPrivate
{
	/** Keep one field's pending numeric input separate from the underlying table. */
	struct FEntry
	{
		TOptional<int32> Original;
		TOptional<int32> Pending;
		TWeakPtr<SEditableTextBox> Field;
		int32 Minimum = 0;
		int32 Maximum = 0;
		bool bValid = true;
		bool bAutomatic = false;

		/** Keep Slate's locale-aware number and expression parsing, including full-width digits. */
		void Update(const FText& Text)
		{
			FString Number = Text.ToString().TrimStartAndEnd();
			if (Number.IsEmpty())
			{
				// An untouched mixed field has no value. Clearing an explicit value selects Auto.
				bValid = true;
				if (Original || bAutomatic)
				{
					Pending = 0;
				}
				else
				{
					Pending.Reset();
				}
				return;
			}
			bAutomatic = false;
			for (TCHAR& C : Number)
			{
				if (C >= TEXT('０') && C <= TEXT('９'))
				{
					C = TCHAR(C - TEXT('０') + TEXT('0'));
				}
			}
			TDefaultNumericTypeInterface<int32> Parser;
			Pending = Parser.FromString(Number, Original.Get(0));
			bValid = Pending && (*Pending == 0 || (*Pending >= Minimum && *Pending <= Maximum));
			if (Pending == Original)
			{
				Pending.Reset();
			}
		}

		/** Mark even a mixed selection for an explicit reset and update the field's placeholder. */
		void SetAutomatic()
		{
			bAutomatic = true;
			bValid = true;
			Pending = 0;
			if (const TSharedPtr<SEditableTextBox> Box = Field.Pin())
			{
				Box->SetText(FText::GetEmpty());
			}
		}
	};

	/** A single Apply accepts all fields. Tab and focus changes only move between draft values. */
	struct FDraft
	{
		FEntry Percent;
		FEntry Column;
		FEntry Row;
		bool bClosed = false;

		/** Identify the first dimension needing correction without reparsing during layout. */
		const FEntry* Invalid() const
		{
			if (!Percent.bValid)
			{
				return &Percent;
			}
			if (!Column.bValid)
			{
				return &Column;
			}
			return Row.bValid ? nullptr : &Row;
		}
	};

	/** Intercept Escape before the numeric editor commits a pending dimension. */
	class SSizeForm final : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSizeForm) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
			SLATE_EVENT(FSimpleDelegate, OnCancel)
		SLATE_END_ARGS()

		/** Attach the dimension rows and their shared cancellation handler. */
		void Construct(const FArguments& Args)
		{
			OnCancel = Args._OnCancel;
			ChildSlot[Args._Content.Widget];
		}

		/** Preview a key press on its way to the focused widget. */
		virtual FReply OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Key) override
		{
			// Cancel the form without applying unfinished numeric input.
			if (FMDHarborMenu::RoutePopupKey(Key))
			{
				return FReply::Handled();
			}
			if (Key.GetKey() != EKeys::Escape)
			{
				return FReply::Unhandled();
			}
			OnCancel.ExecuteIfBound();
			return FReply::Handled();
		}

	private:
		FSimpleDelegate OnCancel;
	};
}

/** Stage all dimensions until Apply or Enter, keeping Tab, dismissal and cancellation non-destructive. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableSizeContextWidget(int32 BlockIndex)
{
	using namespace MDHarborTableDimensionsPrivate;
	using A = MDHarborKeys::EAction;
	const FTableGrid* Grid = TableGrids.Find(BlockIndex);
	if (!Grid || Grid->Rows.IsEmpty() || Grid->Columns.IsEmpty())
	{
		return SNullWidget::NullWidget;
	}
	const TOptional<FMDHarborTableRange> Current = CurrentTableRange();
	const bool bSelected = Current && Current->Block == BlockIndex;
	const FMDHarborTableRange Area = bSelected ? *Current : FMDHarborTableRange{BlockIndex, {0, 0}, {Grid->Columns.Num() - 1, Grid->Rows.Num() - 1}};
	const TSharedRef<FDraft> Draft = MakeShared<FDraft>();
	const TWeakPtr<SWidget> Previous = HasTableRange() ? TSharedPtr<SWidget>(AsShared()) : FSlateApplication::Get().GetKeyboardFocusedWidget();
	const TWeakPtr<SMDHarborMarkdownEditor> Weak = SharedThis(this);
	const uint32 Generation = WidgetGeneration;
	// A detached popup must never use its addresses against a replacement table or selection.
	const auto PinEditor = [Weak, Generation, Area, bSelected]() -> TSharedPtr<SMDHarborMarkdownEditor>
	{
		const TSharedPtr<SMDHarborMarkdownEditor> Editor = Weak.Pin();
		if (!Editor || Editor->WidgetGeneration != Generation || Editor->bReadOnly || !Editor->TableSupportsRange(Area.Block))
		{
			return {};
		}
		const TOptional<FMDHarborTableRange> Selected = Editor->CurrentTableRange();
		if (bSelected)
		{
			if (!Selected || Selected->Block != Area.Block || Selected->Anchor != Area.Anchor || Selected->Caret != Area.Caret)
			{
				return {};
			}
		}
		else if (Selected && Selected->Block == Area.Block)
		{
			return {};
		}
		return Editor;
	};
	const auto Finish = [Draft, PinEditor, Previous, Area, Weak, Generation](bool bApply)
	{
		if (Draft->bClosed || (bApply && Draft->Invalid()))
		{
			return FReply::Handled();
		}
		const TSharedPtr<SMDHarborMarkdownEditor> Editor = bApply ? PinEditor() : Weak.Pin();
		if (!Editor || Editor->WidgetGeneration != Generation)
		{
			return FReply::Handled();
		}

		// Capture every dependency before closing. Dismissal may destroy this delegate or rebuild the editor.
		Draft->bClosed = true;
		const TSharedRef<MDHarborTableDimensionsPrivate::FDraft> Confirmed = Draft;
		const TSharedPtr<SWidget> Target = Previous.Pin();
		const FMDHarborTableRange Expected = Area;
		const auto Resolve = PinEditor;
		const uint32 Version = Generation;
		FSlateApplication& App = FSlateApplication::Get();
		App.DismissAllMenus();
		if (Editor->WidgetGeneration != Version || (bApply && !Resolve()))
		{
			return FReply::Handled();
		}
		if (bApply && (Confirmed->Percent.Pending || Confirmed->Column.Pending || Confirmed->Row.Pending))
		{
			// Set the available width before sharing it between columns. Publish the entire form only once.
			if (Confirmed->Percent.Pending)
			{
				Editor->UpdateTableDimension(Expected, ETableDimension::Percent, *Confirmed->Percent.Pending, false);
			}
			if (Confirmed->Column.Pending)
			{
				Editor->UpdateTableDimension(Expected, ETableDimension::Column, *Confirmed->Column.Pending, false);
			}
			if (Confirmed->Row.Pending)
			{
				Editor->UpdateTableDimension(Expected, ETableDimension::Row, *Confirmed->Row.Pending, false);
			}
			Editor->CommitTableLayout(Expected.Block);
		}
		if (Editor->WidgetGeneration == Version && Target && App.FindWidgetWindow(Target.ToSharedRef()))
		{
			App.SetKeyboardFocus(Target, EFocusCause::SetDirectly);
		}
		return FReply::Handled();
	};
	const TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	const auto Input = [Rows, Draft, PinEditor, Area, Finish](FEntry& Entry, ETableDimension Dimension,
		const FText& Label, const FText& Help, int32 Minimum, int32 Maximum, FName FieldTag)
	{
		if (const TSharedPtr<SMDHarborMarkdownEditor> Editor = PinEditor())
		{
			Entry.Original = Editor->GetTableDimension(Area, Dimension);
		}
		Entry.Minimum = Minimum;
		Entry.Maximum = Maximum;
		const FText Automatic = LOCTEXT("Automatic", "Auto");
		const FText Hint = Dimension == ETableDimension::Column ? LOCTEXT("Mixed", "Multiple values")
			: Dimension == ETableDimension::Row && Area.Size().Y > 1 ? LOCTEXT("MultiRow", "Auto / mixed") : Automatic;
		TDefaultNumericTypeInterface<int32> Format;
		const FText Initial = Entry.Original ? FText::FromString(Format.ToString(*Entry.Original)) : FText::GetEmpty();
		// Alias the draft's ownership so even an isolated field keeps its entry alive.
		const TSharedRef<FEntry> State(Draft, &Entry);
		const TSharedRef<SMDHarborEntry> Field = SNew(SMDHarborEntry).Tag(FieldTag).Style(MDHarborStyle::Field()).Font(MDHarborStyle::Font(10))
			.SelectAllTextWhenFocused(true).ClearKeyboardFocusOnCommit(false).Text(Initial)
			.HintText_Lambda([State, Hint, Automatic]() { return State->bAutomatic ? Automatic : Hint; })
			.OnTextChanged_Lambda([Draft, State](const FText& Text)
			{
				if (!Draft->bClosed)
				{
					State->Update(Text);
				}
			})
			.OnTextCommitted_Lambda([Draft, State, Finish](const FText& Text, ETextCommit::Type Why)
			{
				if (Draft->bClosed || (Why != ETextCommit::OnEnter && Why != ETextCommit::OnUserMovedFocus))
				{
					return;
				}
				State->Update(Text);
				if (Why == ETextCommit::OnEnter)
				{
					Finish(true);
				}
			});
		Entry.Field = Field;
		Rows->AddSlot().AutoHeight().Padding(0.f, 2.f)
		[
			SNew(SHorizontalBox).ToolTipText(Help)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(Label).Font(MDHarborStyle::Font(10))
				.ColorAndOpacity_Lambda([State]() { return FSlateColor(State->bValid ? MDHarborStyle::Text : MDHarborStyle::Danger); })
				.AutoWrapText(true).WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f)
			[SNew(SBox).WidthOverride(114.f)[Field]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SMDHarborButton).Tone(EMDHarborTone::Neutral).ContentPadding(FMargin(5.f, 3.f))
				.Text(LOCTEXT("AutoSize", "Auto"))
				.OnClicked_Lambda([Draft, State, PinEditor]()
				{
					if (!Draft->bClosed && PinEditor())
					{
						State->SetAutomatic();
					}
					return FReply::Handled();
				})
			]
		];
	};
	using FLayout = FMDHarborTableLayout;
	Input(Draft->Percent, ETableDimension::Percent, LOCTEXT("Table", "Table width (%)"),
		LOCTEXT("TableTip", "Use 20–100% of the text width. Auto fits the columns."), 20, 100, TEXT("MDHarbor.Table.Percent"));
	Input(Draft->Column, ETableDimension::Column, bSelected ? LOCTEXT("Columns", "Selected column width (px)") : LOCTEXT("AllColumns", "All column widths (px)"),
		LOCTEXT("ColumnTip", "Set each selected column to 72–1,216 px. Scroll horizontally if needed."),
		FLayout::MinContent + FLayout::Inset, FLayout::MaxContent + FLayout::Inset, TEXT("MDHarbor.Table.ColumnWidth"));
	Input(Draft->Row, ETableDimension::Row, bSelected ? LOCTEXT("Rows", "Selected row height (px)") : LOCTEXT("AllRows", "All row heights (px)"),
		LOCTEXT("RowTip", "Set the minimum height of each selected row to 32–812 px. Rows expand to fit their contents."),
		FLayout::MinHeight + 12, FLayout::MaxHeight + 12, TEXT("MDHarbor.Table.RowHeight"));

	Rows->AddSlot().AutoHeight()
	[
		SNew(STextBlock).Font(MDHarborStyle::Font(9)).ColorAndOpacity(MDHarborStyle::Danger).AutoWrapText(true)
		.Visibility_Lambda([Draft]() { return Draft->Invalid() ? EVisibility::Visible : EVisibility::Collapsed; })
		.Text_Lambda([Draft]()
		{
			const MDHarborTableDimensionsPrivate::FEntry* Error = Draft->Invalid();
			return Error ? FText::Format(LOCTEXT("Bounds", "Enter {0}–{1} or choose Auto."),
				FText::AsNumber(Error->Minimum), FText::AsNumber(Error->Maximum)) : FText::GetEmpty();
		})
	];

	// Use the menu's available content width before wrapping translated buttons onto a second line.
	const TSharedRef<SWrapBox> Footer = SNew(SWrapBox).PreferredSize(360.f).InnerSlotPadding(FVector2D(6.f, 4.f));
	Footer->AddSlot().VAlign(VAlign_Center)[MDHarborKeys::LabelledKeycap(LOCTEXT("NextField", "Next"), MDHarborKeys::Hint(A::Next))];
	const auto Button = [Footer, Finish, Draft, PinEditor](bool bApply, const FText& Label, A Action)
	{
		Footer->AddSlot().VAlign(VAlign_Center)
		[
			SNew(SMDHarborButton).Tag(bApply ? TEXT("MDHarbor.Table.ApplyDimensions") : TEXT("MDHarbor.Table.CancelDimensions"))
			.Tone(bApply ? EMDHarborTone::Primary : EMDHarborTone::Neutral).ContentPadding(FMargin(9.f, 5.f))
			.AccessibleText(Label).ToolTipText(MDHarborKeys::Tip(Action, Label))
			.IsEnabled_Lambda([Draft, PinEditor, bApply]() { return !Draft->bClosed && (!bApply || (!Draft->Invalid() && PinEditor())); })
			.OnClicked_Lambda([Finish, bApply]() { return Finish(bApply); })
			[MDHarborKeys::CommandFace(Label, MDHarborKeys::Hint(Action), bApply)]
		];
	};
	Button(false, NSLOCTEXT("MDHarborLinkEditor", "Cancel", "Cancel"), A::Cancel);
	Button(true, NSLOCTEXT("MDHarborLinkEditor", "Apply", "Apply"), A::Confirm);
	Rows->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 6.f, 0.f, 2.f)[Footer];
	return SNew(SSizeForm).Tag(TEXT("MDHarbor.Table.Dimensions"))
		.OnCancel_Lambda([Finish]() { Finish(false); })
	[
		SNew(SBox).MinDesiredWidth(348.f).Padding(FMargin(6.f, 3.f))[Rows]
	];
}

#undef LOCTEXT_NAMESPACE
