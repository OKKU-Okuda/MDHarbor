/** @file SMDHarborMarkdownEditorTableInput.cpp
 * Shared address, exchange and bulk-entry popup with explicit confirmation.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "UI/Controls/MDHarborMenu.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "Extensions/Commands/MDHarborKeys.h"
#include "UI/Controls/MDHarborKeycap.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/Controls/SMDHarborButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SNullWidget.h"

#define LOCTEXT_NAMESPACE "MDHarborTableValues"

namespace MDHarborTableInputPrivate
{
	/** Single-line table input with IME support and explicit apply and cancel gestures. */
	class STableEntryField final : public SMDHarborEntry
	{
	public:
		SLATE_BEGIN_ARGS(STableEntryField) {}
			SLATE_ARGUMENT(FText, HintText)
			SLATE_EVENT(FOnTextChanged, OnTextChanged)
			SLATE_EVENT(FOnTextCommitted, OnTextCommitted)
			SLATE_EVENT(FOnKeyDown, OnKeyDownHandler)
		SLATE_END_ARGS()

		/** Keep focus while validation runs so users can correct an invalid address. */
		void Construct(const FArguments& InArgs)
		{
			SMDHarborEntry::Construct(SEditableTextBox::FArguments()
				.Style(MDHarborStyle::Field())
				.Font(MDHarborStyle::Font(10))
				.HintText(InArgs._HintText)
				.ClearKeyboardFocusOnCommit(false)
				.SelectAllTextWhenFocused(true)
				.OnTextChanged(InArgs._OnTextChanged)
				.OnTextCommitted(InArgs._OnTextCommitted)
				.OnKeyDownHandler(InArgs._OnKeyDownHandler));
		}
	};

	/** Validation and focus state of one address, exchange or bulk-value form. */
	struct FEntry
	{
		FMDHarborTableRange Selection;
		FIntPoint Bounds = FIntPoint::ZeroValue;
		TOptional<FMDHarborTableRange> Destination;
		TWeakPtr<SWidget> PreviousFocus;
		TWeakPtr<STableEntryField> Field;
		FString Value;
		FText Preview;
		TFunction<TOptional<FMDHarborTableRange>(const FString&, FText&)> ResolveExchange;
		int32 Blanks = 0;
		int32 Total = 0;
		bool bBlanksOnly = false;
		bool bClosed = false;
		/** Count only the cells affected by the current fill mode. */
		int32 Count() const { return bBlanksOnly ? Blanks : Total; }
		/** Enforce the same generated character budget as drag fill and paste. */
		bool TooLong() const { return int64(Count()) * Value.Len() > FMDHarborTableRange::MaxGeneratedCharacters; }
		/** Identify an address form by its positive grid bounds. */
		bool IsAddress() const { return Bounds.X > 0; }
		/** Check the generated text budget or the parsed destination before applying. */
		bool CanApply() const
		{
			return IsAddress() ? Destination.IsSet() : Count() > 0 && !TooLong()
				&& !FStringView(Value).TrimStart().IsEmpty() && !Value.Contains(TEXT("\n")) && !Value.Contains(TEXT("\r"));
		}
		/** Revalidate the current edit without touching the underlying table. */
		void Update(const FText& Text)
		{
			Value = Text.ToString();
			if (ResolveExchange)
			{
				Destination = ResolveExchange(Value, Preview);
			}
			else if (IsAddress())
			{
				Destination = FMDHarborTableRange::ParseAddress(Value, Selection.Block, Bounds);
			}
		}
		/** Use one message for both the keyboard and pointer path, before anything changes. */
		FText Feedback() const
		{
			if (ResolveExchange && !Value.IsEmpty())
			{
				return Preview;
			}
			if (IsAddress())
			{
				if (Destination)
				{
					const FIntPoint Size = Destination->Size();
					return FText::Format(LOCTEXT("JumpArea", "{0}   Rows × columns   {1} × {2}"),
						FText::FromString(Destination->Label()), FText::AsNumber(Size.Y), FText::AsNumber(Size.X));
				}
				const FMDHarborTableRange All{Selection.Block, FIntPoint::ZeroValue, Bounds - FIntPoint(1, 1)};
				return FText::Format(Value.IsEmpty() ? LOCTEXT("JumpLimits", "Table range   {0}   Full-width characters are accepted")
					: LOCTEXT("JumpInvalid", "Enter a cell or range within {0}"), FText::FromString(All.Label()));
			}
			if (TooLong())
			{
				return LOCTEXT("TooLong", "Enter fewer characters or select a smaller range");
			}
			if (bBlanksOnly || Blanks == Total)
			{
				return FText::Format(LOCTEXT("BlankCount", "Blank cells to fill   {0}"), FText::AsNumber(Blanks));
			}
			return FText::Format(LOCTEXT("OverwriteCount", "Cells to fill   {0}   Values to overwrite   {1}"),
				FText::AsNumber(Total), FText::AsNumber(Total - Blanks));
		}
	};
}

/** Resolve the preview as text changes. Cells are read only after the destination has passed the same checks as a drag. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableInput(ETableInput Mode, TSharedPtr<SWidget>& FocusTarget)
{
	using A = MDHarborKeys::EAction;
	FocusTarget.Reset();
	const bool bAddress = Mode != ETableInput::Value;
	const bool bExchange = Mode == ETableInput::Exchange;
	const TOptional<FMDHarborTableRange> Area = bAddress ? CurrentTableRange() : TableValueArea();
	if (!Area || !FSlateApplication::IsInitialized())
	{
		return SNullWidget::NullWidget;
	}
	const TSharedRef<MDHarborTableInputPrivate::FEntry> Input = MakeShared<MDHarborTableInputPrivate::FEntry>();
	const FTableGrid& Grid = TableGrids.FindChecked(Area->Block);
	Input->Selection = bAddress ? *Area : *TableRange;
	const auto PinView = [Weak = TWeakPtr<SMDHarborMarkdownEditor>(SharedThis(this)),
		Generation = WidgetGeneration, Source = Input->Selection]() -> TSharedPtr<SMDHarborMarkdownEditor>
	{
		TSharedPtr<SMDHarborMarkdownEditor> View = Weak.Pin();
		return View && View->MatchesTableSelection(Source, Generation) ? View : nullptr;
	};
	if (bAddress)
	{
		Input->Bounds = FIntPoint(Grid.Columns.Num(), Grid.Order.Num());
		if (HasFocusedDescendants())
		{
			Input->PreviousFocus = FSlateApplication::Get().GetKeyboardFocusedWidget();
		}
	}
	else
	{
		const SMDHarborMarkdownEditor::FTableValueCounts Counts = CountTableValues(*Area);
		Input->Total = Counts.Total;
		Input->Blanks = Counts.Blanks;
		Input->bBlanksOnly = Counts.PreferBlanksOnly();
	}
	if (bExchange)
	{
		Input->ResolveExchange = [PinView, Source = *Area](const FString& Value, FText& Feedback) -> TOptional<FMDHarborTableRange>
		{
			const TSharedPtr<SMDHarborMarkdownEditor> View = PinView();
			if (!View)
			{
				return {};
			}
			const TOptional<FMDHarborTableRange> Target = View->TableExchangeDestination(Source, Value, &Feedback);
			if (!Target)
			{
				return {};
			}
			const auto Describe = [&View](const FMDHarborTableRange& Range)
			{
				FString Label = Range.Label();
				if (Range.Size() == FIntPoint(1, 1) && View->Blocks[Range.Block].TableRows[Range.Anchor.Y].IsValidIndex(Range.Anchor.X))
				{
					const FString& Cell = View->Blocks[Range.Block].TableRows[Range.Anchor.Y][Range.Anchor.X];
					// Keep long Markdown, image payloads and multiline cells out of this compact preview.
					if (Cell.Len() <= 96 && !Cell.Contains(TEXT("\n")))
					{
						const FString Plain = View->MakeInlineTextEditable(Cell).TrimStartAndEnd();
						if (!Plain.IsEmpty() && Plain.Len() <= 22)
						{
							Label += TEXT(" (") + Plain + TEXT(")");
						}
					}
				}
				return FText::FromString(Label);
			};
			Feedback = FText::Format(INVTEXT("{0}   ↔   {1}"), Describe(Source), Describe(*Target));
			return Target;
		};
	}
	const auto Close = [Input, PinView](bool bApply)
	{
		if (Input->bClosed || (bApply && !Input->CanApply()))
		{
			return FReply::Handled();
		}
		Input->bClosed = true;
		if (!PinView())
		{
			return FReply::Handled();
		}
		const TSharedRef<MDHarborTableInputPrivate::FEntry> Confirmed = Input;
		const auto Resolve = PinView;
		FSlateApplication::Get().DismissAllMenus();
		if (const TSharedPtr<SMDHarborMarkdownEditor> Editor = Resolve())
		{
			if (bApply && Confirmed->ResolveExchange)
			{
				Editor->ExchangeTableCells(Confirmed->Selection, *Confirmed->Destination);
			}
			else if (bApply && Confirmed->Destination)
			{
				Editor->SetTableRange(*Confirmed->Destination);
			}
			else if (bApply)
			{
				Editor->FillTableValue(Confirmed->Selection, Confirmed->Value, Confirmed->bBlanksOnly);
			}
			const TSharedPtr<SWidget> Previous = Confirmed->PreviousFocus.Pin();
			if (!bApply && Previous)
			{
				FSlateApplication::Get().SetKeyboardFocus(Previous);
			}
			else
			{
				FSlateApplication::Get().SetKeyboardFocus(Editor);
			}
		}
		return FReply::Handled();
	};
	// A translated pair of buttons may wrap in a narrow popup, keeping both keyboard shortcuts intact.
	const TSharedRef<SWrapBox> Footer = SNew(SWrapBox).PreferredSize(294.f).InnerSlotPadding(FVector2D(8.f, 5.f));
	const auto Button = [Footer, Input, PinView, Close](bool bApply, const FText& Label, A Action)
	{
		Footer->AddSlot().VAlign(VAlign_Center)
		[
			SNew(SMDHarborButton).Tag(bApply ? TEXT("MDHarbor.Table.ApplyInput") : TEXT("MDHarbor.Table.CancelInput"))
			.Tone(bApply ? EMDHarborTone::Primary : EMDHarborTone::Neutral).ContentPadding(FMargin(9.f, 5.f))
			.AccessibleText(Label).ToolTipText(MDHarborKeys::Tip(Action, Label))
			.IsEnabled_Lambda([Input, PinView, bApply]() { return !Input->bClosed && (!bApply || (Input->CanApply() && PinView())); })
			.OnClicked_Lambda([Close, bApply]() { return Close(bApply); })
			[MDHarborKeys::CommandFace(Label, MDHarborKeys::Hint(Action), bApply)]
		];
	};
	Button(false, NSLOCTEXT("MDHarborLinkEditor", "Cancel", "Cancel"), A::Cancel);
	Button(true, bExchange ? NSLOCTEXT("MDHarborTableTools", "Swap", "Swap")
		: bAddress ? LOCTEXT("SelectDestination", "Select") : NSLOCTEXT("MDHarborLinkEditor", "Apply", "Apply"), A::Confirm);
	const FText Title = bExchange ? NSLOCTEXT("MDHarborTableExchange", "From", "Swap contents of {0}")
		: bAddress ? LOCTEXT("JumpTitle", "Go to cell or range   Current {0}") : LOCTEXT("Title", "Fill with value   {0}");
	const FText Hint = bExchange ? LOCTEXT("SwapExample", "Destination upper-left cell, e.g. B3")
		: bAddress ? LOCTEXT("JumpExample", "Examples   B8   B2:D8   A:C   2:8") : LOCTEXT("Placeholder", "Value to enter, e.g. To do");
	TSharedPtr<MDHarborTableInputPrivate::STableEntryField> Field;
	const TSharedRef<SBorder> Content = SNew(SBorder).BorderImage(MDHarborStyle::Card()).Padding(FMargin(14.f, 12.f))
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Font(MDHarborStyle::Font(11, true)).ColorAndOpacity(MDHarborStyle::Text)
			.AutoWrapText(true)
			.Text(FText::Format(Title, FText::FromString(Area->Label())))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 9.f, 0.f, 7.f)
		[
			SAssignNew(Field, MDHarborTableInputPrivate::STableEntryField)
			.Tag(TEXT("MDHarbor.Table.Input")).HintText(Hint)
			.OnTextChanged_Lambda([Input](const FText& Text) { Input->Update(Text); })
			.OnTextCommitted_Lambda([Close, Input](const FText& Text, ETextCommit::Type Why)
			{
				if (Why != ETextCommit::OnEnter)
				{
					return;
				}
				Input->Update(Text);
				Close(true);
			})
			.OnKeyDownHandler_Lambda([Close](const FGeometry&, const FKeyEvent& Event)
			{
				return Event.GetKey() == EKeys::Escape ? Close(false) : FReply::Unhandled();
			})
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SMDHarborButton).HAlign(HAlign_Left)
			.Text(LOCTEXT("EmptyOnly", "Fill blank cells only"))
			.Visibility(Input->bBlanksOnly ? EVisibility::Visible : EVisibility::Collapsed)
			.Selected_Lambda([Input]() { return Input->bBlanksOnly; })
			.Icon_Lambda([Input]() { return Input->bBlanksOnly ? EMDHarborIcon::Check : EMDHarborIcon::FillCells; })
			.OnClicked_Lambda([Input]()
			{
				Input->bBlanksOnly = !Input->bBlanksOnly;
				// Return focus to the field so Enter applies the value immediately after a toggle.
				if (const TSharedPtr<MDHarborTableInputPrivate::STableEntryField> Box = Input->Field.Pin())
				{
					FSlateApplication::Get().SetKeyboardFocus(Box);
				}
				return FReply::Handled();
			})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 12.f)
		[
			SNew(STextBlock).Font(MDHarborStyle::Font(9)).AutoWrapText(true)
			.ColorAndOpacity_Lambda([Input]()
			{
				return Input->TooLong() || (!Input->bBlanksOnly && Input->Total > Input->Blanks)
					|| (Input->IsAddress() && !Input->Value.IsEmpty() && !Input->Destination)
					? FSlateColor(MDHarborStyle::Draft) : FSlateColor(MDHarborStyle::Muted);
			})
			.Text_Lambda([Input]() { return Input->Feedback(); })
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Footer]
	];
	Input->Field = Field;
	FocusTarget = Field;
	return Content;
}

/** Mount the form at the top of the document without capturing the operating system cursor. */
void SMDHarborMarkdownEditor::OpenTableInput(ETableInput Mode)
{
	if (!PrepareForEditorCommand() || !FSlateApplication::IsInitialized())
	{
		return;
	}
	TSharedPtr<SWidget> Field;
	const TSharedRef<SWidget> Content = BuildTableInput(Mode, Field);
	if (!Field)
	{
		return;
	}
	const FGeometry& Frame = GetCachedGeometry();
	const float Width = FMath::Clamp(float(Frame.GetLocalSize().X) - 20.f, 285.f, 346.f);
	const auto Anchor = Frame.LocalToAbsolute(FVector2D(FMath::Max(6., (Frame.GetLocalSize().X - Width) * .5), 40.));
	FMDHarborMenu::OpenContext(AsShared(), SNew(SBox).WidthOverride(Width)[Content], Anchor, false);
	FSlateApplication::Get().SetKeyboardFocus(Field);
}

#undef LOCTEXT_NAMESPACE
