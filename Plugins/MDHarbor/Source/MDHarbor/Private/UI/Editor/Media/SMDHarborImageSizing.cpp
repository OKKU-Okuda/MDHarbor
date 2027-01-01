/** @file Measure, preview and commit image sizing and alignment in one popup. */
#include "UI/Editor/Media/SMDHarborImageSizing.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Framework/Application/IMenu.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/ITextInputMethodSystem.h"
#include "InputCoreTypes.h"
#include "Markdown/MDHarborHtml.h"
#include "UI/Controls/MDHarborMarkdownRichTextMarshaller.h"
#include "UI/Controls/MDHarborKeycap.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "UI/Controls/SMDHarborTextBox.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborImagePlacement"

/** Display the active mode without showing a dormant percentage next to actual size or fit. */
FText FMDHarborImagePlacement::Label() const
{
	switch (Layout.Mode)
	{
	case EMode::Fill: return LOCTEXT("Fit", "Fit width");
	case EMode::Original: return LOCTEXT("Original", "Original size");
	case EMode::Pixels: return Layout.Pixels > 0 ? FText::FromString(FString::Printf(TEXT("%d px"), Layout.Pixels)) : FText::GetEmpty();
	default: return FText::AsPercent(Percent / 100.);
	}
}

/** Keep the image context menu identical to the one available at narrow toolbar widths. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildImageMenu(int32 Index)
{
	if (Index == INDEX_NONE || SelectedImageIndex() != Index || !PrepareForEditorCommand())
	{
		return SNullWidget::NullWidget;
	}
	FMDHarborMenu Menu;
	Menu.AddWidget(BuildImageSizes(Index));
	return Menu.MakeWidget();
}

/** Keep metadata and visual placement under a single Apply action and a shared feedback line. */
void SMDHarborImageSizing::Construct(const FArguments&, TSharedRef<SMDHarborMarkdownEditor> InEditor, int32 InIndex)
{
	SetCanTick(false);
	Editor = InEditor;
	Index = InIndex;
	Generation = InEditor->WidgetGeneration;
	View = InEditor->ImageFrames.FindRef(Index);
	if (const TSharedPtr<FMDHarborImageView> Frame = View.Pin(); Frame && !Frame->bRaster)
	{
		Frame->OnSourceLoaded = FSimpleDelegate::CreateSPLambda(this, [this]()
		{
			if (!bFinished && CurrentEditor())
			{
				RefreshPreview();
			}
		});
	}
	Original = FMDHarborImageSettings::Read(InEditor->Blocks[Index]);
	Draft = MakeShared<FMDHarborImageSettings>(Original);

	const TWeakPtr<SMDHarborImageSizing> Weak = SharedThis(this);
	const auto Button = [this, Weak](bool bApply, const FText& Label)
	{
		const MDHarborKeys::EAction Action = bApply ? MDHarborKeys::EAction::Confirm : MDHarborKeys::EAction::Cancel;
		return SNew(SMDHarborButton).Tag(bApply ? TEXT("MDHarbor.Image.Apply") : TEXT("MDHarbor.Image.Cancel"))
			.Tone(bApply ? EMDHarborTone::Primary : EMDHarborTone::Neutral)
			.AccessibleText(Label).ToolTipText(MDHarborKeys::Tip(Action, Label))
			.IsEnabled_Lambda([Weak, bApply]()
			{
				const TSharedPtr<SMDHarborImageSizing> Form = Weak.Pin();
				return Form && !Form->bFinished && (!bApply || (!Form->bInvalid && Form->SourceError.IsEmpty() && Form->CurrentEditor().IsValid()));
			})
			.OnClicked(this, &SMDHarborImageSizing::Finish, bApply)
			[MDHarborKeys::CommandFace(Label, MDHarborKeys::Hint(Action), bApply)];
	};
	ChildSlot
	[
		SNew(SBox).WidthOverride(346.f).Padding(4.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[BuildSource()]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)[MDHarborStyle::Rule()]
			+ SVerticalBox::Slot().AutoHeight()[BuildWidth()]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f, 0.f, 6.f)
			[
				SNew(STextBlock).Tag(TEXT("MDHarbor.Image.Feedback"))
				.AutoWrapText(true).WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping)
				.Text_Lambda([Weak]()
				{
					const TSharedPtr<SMDHarborImageSizing> Form = Weak.Pin();
					if (!Form)
					{
						return FText::GetEmpty();
					}
					return Form->SourceError.IsEmpty() ? Form->Feedback : Form->SourceError;
				})
				.Font(MDHarborStyle::Font(9))
				.ColorAndOpacity_Lambda([Weak]()
				{
					const TSharedPtr<SMDHarborImageSizing> Form = Weak.Pin();
					return FSlateColor(Form && (Form->bInvalid || !Form->SourceError.IsEmpty()) ? MDHarborStyle::Danger : MDHarborStyle::Muted);
				})
			]
			+ SVerticalBox::Slot().AutoHeight()[BuildAlignment()]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 9.f)[MDHarborStyle::Rule()]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)[Button(false, NSLOCTEXT("MDHarborLinkEditor", "Cancel", "Cancel"))]
				+ SHorizontalBox::Slot().AutoWidth()[Button(true, NSLOCTEXT("MDHarborLinkEditor", "Apply", "Apply"))]
			]
		]
	];
	RefreshPreview();
}

/** An external click dismisses the popup without a Slate command or a focus commit. */
SMDHarborImageSizing::~SMDHarborImageSizing()
{
	RestorePreview();
}

/** Validate the editor, block and semantic snapshot before staging or committing an edit. */
TSharedPtr<SMDHarborMarkdownEditor> SMDHarborImageSizing::CurrentEditor() const
{
	const TSharedPtr<SMDHarborMarkdownEditor> Owner = Editor.Pin();
	if (!Owner || Owner->bReadOnly || Owner->bRebuilding || Owner->WidgetGeneration != Generation
		|| !Owner->Blocks.IsValidIndex(Index))
	{
		return {};
	}
	// Popup fields own no document caret. A changed selection invalidates the entire draft.
	if (Owner->SelectedImageIndex() != Index || !Original.Matches(Owner->Blocks[Index]))
	{
		return {};
	}
	return Owner;
}

/** Keep rich alternative text and the target alongside the position controls at every entry point. */
TSharedRef<SWidget> SMDHarborImageSizing::BuildSource()
{
	const TWeakPtr<SMDHarborImageSizing> Weak = SharedThis(this);
	const auto Locked = [Weak]()
	{
		const TSharedPtr<SMDHarborImageSizing> Form = Weak.Pin();
		return !Form || Form->bFinished || !Form->CurrentEditor();
	};
	const auto Label = [](const FText& Text)
	{
		return SNew(SBox).WidthOverride(90.f).Padding(0.f, 0.f, 6.f, 0.f)
			[SNew(STextBlock).Text(Text).Font(MDHarborStyle::Font(9, true))
				.AutoWrapText(true).ColorAndOpacity(MDHarborStyle::Muted)];
	};
	const TAttribute<FString> Caption = TAttribute<FString>::CreateLambda([Value = Draft]() { return Value->Caption; });
	const FText PathLabel = NSLOCTEXT("MDHarborMarkdownElements", "ImageTargetHint", "Image path");
	const FText Description = LOCTEXT("Description", "Description");
	const TSharedPtr<SMDHarborMarkdownEditor> Owner = Editor.Pin();
	const FString Display = Owner->MakeInlineTextEditable(Draft->Caption);
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(PathLabel)]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				// Slate's single-line control silently removes line breaks before notifying a paste.
				SNew(SBox).MaxDesiredHeight(48.f)
				[
					SAssignNew(TargetEntry, SMDHarborTextBox).Tag(TEXT("MDHarbor.Media.Target"))
					.Style(MDHarborStyle::Field()).Font(MDHarborStyle::Font(10))
					.AccessibleText(PathLabel).HintText(PathLabel).IsReadOnly_Lambda(Locked)
					.AutoWrapText(false).ModiferKeyForNewLine(EModifierKey::Shift)
					.ClearKeyboardFocusOnCommit(false).Text(FText::FromString(Draft->Target))
					.OnTextChanged(this, &SMDHarborImageSizing::OnSourceChanged, true)
					.OnTextCommitted(this, &SMDHarborImageSizing::OnSourceCommitted, true)
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(Description)]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SBox).MaxDesiredHeight(68.f)
				[
					SAssignNew(CaptionEntry, SMDHarborTextBox).Tag(TEXT("MDHarbor.Media.Caption"))
					.Style(MDHarborStyle::Field()).Font(MDHarborStyle::Font(10))
					.AccessibleText(Description).IsReadOnly_Lambda(Locked)
					.HintText(NSLOCTEXT("MDHarborMarkdownElements", "ImageAltHint", "Image name"))
					.AutoWrapText(true).ClearKeyboardFocusOnCommit(false).ClearTextSelectionOnFocusLoss(false)
					.ModiferKeyForNewLine(EModifierKey::Shift)
					.Marshaller(MDHarborMarkdownEditor::CreateMarkdownRichTextMarshaller(Caption, MDHarborStyle::Font(10)))
					.Text(FText::FromString(Display))
					.OnTextChanged(this, &SMDHarborImageSizing::OnSourceChanged, false)
					.OnTextCommitted(this, &SMDHarborImageSizing::OnSourceCommitted, false)
				]
			]
		];
}

/** Never move the block selection or reload an image while a path or caption is incomplete. */
void SMDHarborImageSizing::OnSourceChanged(const FText& Text, bool bTarget)
{
	const TSharedPtr<SMDHarborMarkdownEditor> Owner = CurrentEditor();
	if (bFinished || !Owner)
	{
		return;
	}
	WatchDismissal();
	if (bTarget)
	{
		PreviousUnit.Reset();
		Draft->Target = Text.ToString();
		if (Draft->HasMultilineTarget())
		{
			SourceError = LOCTEXT("MultilineTarget", "Enter one image path on a single line.");
		}
		else if (FStringView(Draft->Target).TrimStart().IsEmpty())
		{
			SourceError = LOCTEXT("MissingTarget", "Enter an image path before applying changes.");
		}
		else
		{
			SourceError = FText::GetEmpty();
		}
		RefreshPreview();
	}
	else
	{
		Owner->UpdateInlineTextFromEditable(Draft->Caption, MDHarborHtml::NormalizeImageText(Text.ToString()));
	}
}

/** Tab and focus loss are navigation, not confirmation. Ignore late commits after dismissal. */
void SMDHarborImageSizing::OnSourceCommitted(const FText& Text, ETextCommit::Type Reason, bool bTarget)
{
	if (Reason != ETextCommit::OnEnter || bFinished || IsComposing())
	{
		return;
	}
	OnSourceChanged(Text, bTarget);
	Finish(true);
}

/** The input method owns candidate selection and cancellation until its native session ends. */
bool SMDHarborImageSizing::IsComposing() const
{
	return (CaptionEntry && CaptionEntry->IsComposing()) || (TargetEntry && TargetEntry->IsComposing())
		|| (Entry && Entry->GetInputContext()->IsComposing());
}

/** Display the active sizing mode, actual numeric width and normal preview presets. */
TSharedRef<SWidget> SMDHarborImageSizing::BuildWidth()
{
	const auto Choice = [this](EMode Mode, FName FieldTag, const FText& Label, const FText& Tip)
	{
		// Reserve the check mark's footprint even when unselected, keeping the pointer targets stable.
		const auto Selected = [Value = Draft, Mode]() { return Value->Placement.Layout.Mode == Mode; };
		const TSharedRef<SMDHarborButton> Option = SNew(SMDHarborButton).Tag(FieldTag).AccessibleText(Label).ToolTipText(Tip)
			.Tone(EMDHarborTone::Neutral).ContentPadding(0.f).HAlign(HAlign_Fill)
			.Selected_Lambda(Selected)
			.OnClicked(this, &SMDHarborImageSizing::ChooseMode, Mode, 0)
			[
				SNew(SBorder).BorderImage(MDHarborStyle::Round())
				.BorderBackgroundColor_Lambda([Selected]()
				{
					return FSlateColor(Selected() ? MDHarborStyle::Primary : FLinearColor::Transparent);
				})
				.HAlign(HAlign_Center).Padding(FMargin(6.f, 5.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 3.f, 0.f)
					[
						SNew(SMDHarborIcon).Tag(TEXT("MDHarbor.Image.Checked"))
						.Icon(EMDHarborIcon::Check).Size(14.f).ColorAndOpacity(MDHarborStyle::OnPrimary)
						.Visibility_Lambda([Selected]() { return Selected() ? EVisibility::HitTestInvisible : EVisibility::Hidden; })
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text(Label).Font(MDHarborStyle::Font(10, true))
						.ColorAndOpacity_Lambda([Selected]()
						{
							return FSlateColor(Selected() ? MDHarborStyle::OnPrimary : MDHarborStyle::Text);
						})
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					]
				]
			];
		if (Mode == EMode::Original)
		{
			OriginalOption = Option;
		}
		return Option;
	};
	const TSharedRef<SHorizontalBox> Presets = SNew(SHorizontalBox);
	for (int32 Scale : {25, 50, 75, 100, 150, 200, 300})
	{
		Presets->AddSlot().FillWidth(1.f)
		[
			SNew(SMDHarborButton).Text(FText::FromString(FString::FromInt(Scale) + TEXT("%")))
			.ContentPadding(FMargin(2.f, 5.f))
			.Selected_Lambda([Value = Draft, Scale]() { return Value->Placement.Layout.Mode == EMode::Percent && Value->Placement.Percent == Scale; })
			.OnClicked(this, &SMDHarborImageSizing::ChooseMode, EMode::Percent, Scale)
		];
	}
	const FText ScaleHint = LOCTEXT("ScaleHint", "Scale relative to the standard preview (10–300%).");
	const FText PixelHint = LOCTEXT("PixelHint", "Fixed width in pixels (1–16384). Narrow views still fit the image.");
	const bool bNumeric = Original.Placement.Layout.Mode == EMode::Pixels || Original.Placement.Layout.Mode == EMode::Percent;
	const int32 Number = Original.Placement.Layout.Mode == EMode::Pixels ? Original.Placement.Layout.Pixels : Original.Placement.Percent;
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[SNew(STextBlock).Text(LOCTEXT("Width", "Image width")).Font(MDHarborStyle::Font(10, true)).ColorAndOpacity(MDHarborStyle::Text)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock).Tag(TEXT("MDHarbor.Image.Conversion"))
				.Font(MDHarborStyle::Font(10, true)).ColorAndOpacity(MDHarborStyle::Accent)
				.Text_Lambda([Weak = SharedThis(this).ToWeakPtr()]()
				{
					const TSharedPtr<SMDHarborImageSizing> Form = Weak.Pin();
					return Form ? Form->Summary : FText::GetEmpty();
				})
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 5.f, 0.f)
			[Choice(EMode::Fill, TEXT("MDHarbor.Image.Fill"), LOCTEXT("Fit", "Fit width"),
				NSLOCTEXT("MDHarborSelection", "FillTip", "Follow the page or cell width, keeping the aspect ratio."))]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[Choice(EMode::Original, TEXT("MDHarbor.Image.Original"), LOCTEXT("Original", "Original size"), FText::GetEmpty())]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SAssignNew(Entry, SMDHarborEntry).Tag(TEXT("MDHarbor.Image.Width"))
				.Style(MDHarborStyle::Field()).Font(MDHarborStyle::Font(10))
				.SelectAllTextWhenFocused(true).ClearKeyboardFocusOnCommit(false)
				.Text(bNumeric ? FText::FromString(FString::FromInt(Number)) : FText::GetEmpty())
				.HintText(LOCTEXT("WidthHint", "Enter px or %"))
				.OnTextChanged(this, &SMDHarborImageSizing::OnWidthChanged)
				.OnTextCommitted(this, &SMDHarborImageSizing::OnWidthCommitted)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
			[Choice(EMode::Pixels, TEXT("MDHarbor.Image.Pixels"), INVTEXT("px"), PixelHint)]
			+ SHorizontalBox::Slot().AutoWidth()
			[Choice(EMode::Percent, TEXT("MDHarbor.Image.Percent"), INVTEXT("%"), ScaleHint)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 1.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(STextBlock).Text(LOCTEXT("Relative", "Standard preview scale")).ToolTipText(ScaleHint)
				.AutoWrapText(true).WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping)
				.Font(MDHarborStyle::Font(9, true)).ColorAndOpacity(MDHarborStyle::Muted)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SAssignNew(ReferenceWidth, STextBlock).Tag(TEXT("MDHarbor.Image.ReferenceWidth"))
				.Font(MDHarborStyle::Font(9, true)).ColorAndOpacity(MDHarborStyle::Text)
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[Presets];
}

/** Keep the position choices available at every toolbar width. */
TSharedRef<SWidget> SMDHarborImageSizing::BuildAlignment()
{
	const auto Add = [this](FName Name, EHorizontalAlignment Position, EMDHarborIcon Icon, FText Label)
	{
		return SNew(SMDHarborButton).Tag(Name).Icon(Icon).IconSize(14.f).Text(Label)
			.Tone(EMDHarborTone::Neutral).ContentPadding(FMargin(4.f, 6.f))
			.Selected_Lambda([Value = Draft, Position]() { return Value->Placement.Alignment == Position; })
			.OnClicked(FOnClicked::CreateSPLambda(this, [this, Position]()
			{
				if (!bFinished && CurrentEditor())
				{
					Draft->Placement.Alignment = Position;
					RefreshPreview();
				}
				return FReply::Handled();
			}));
	};
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[Add(TEXT("MDHarbor.Image.Left"), HAlign_Left, EMDHarborIcon::AlignLeft, NSLOCTEXT("MDHarborMarkdownElements", "MediaAlignLeft", "Left"))]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f)
		[Add(TEXT("MDHarbor.Image.Center"), HAlign_Center, EMDHarborIcon::AlignCenter, NSLOCTEXT("MDHarborMarkdownElements", "MediaAlignCenter", "Center"))]
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[Add(TEXT("MDHarbor.Image.Right"), HAlign_Right, EMDHarborIcon::AlignRight, NSLOCTEXT("MDHarborMarkdownElements", "MediaAlignRight", "Right"))];
}

/** Convert an explicit width independently of viewport clipping. Responsive modes start from the visible image. */
int32 SMDHarborImageSizing::UnitValue(EMode Mode) const
{
	const FMDHarborImagePlacement& Placement = Draft->Placement;
	if (Placement.Layout.Mode == Mode)
	{
		return Mode == EMode::Pixels ? Placement.Layout.Pixels : Placement.Percent;
	}
	if (PreviousUnit.IsSet())
	{
		return PreviousUnit.GetValue();
	}
	const TSharedPtr<FMDHarborImageView> Frame = View.Pin();
	if (!Frame || !Draft->Target.Equals(Original.Target, ESearchCase::CaseSensitive))
	{
		return 0;
	}
	if (!Frame->bRaster)
	{
		if (Mode == EMode::Pixels && Placement.Layout.Mode == EMode::Fill && Frame->Available() > 0.)
		{
			return FMath::RoundToInt32(Frame->Available());
		}
		return 0;
	}
	const bool bNumeric = Placement.Layout.Mode == EMode::Pixels || Placement.Layout.Mode == EMode::Percent;
	const double Width = bNumeric ? Placement.Layout.Measure(Frame->Source, Frame->Bounds, Placement.Percent, 0.).X
		: Frame->Size(Placement).X;
	// Zero denotes missing geometry. A sub-percent conversion must instead fail the visible range check.
	return FMath::Max(1, FMath::RoundToInt32(Mode == EMode::Pixels ? Width : 100. * Width / Frame->ScaleReference().X));
}

/** Changing units starts at the visible width. A responsive or intrinsic image has no implicit 420 px value. */
FReply SMDHarborImageSizing::ChooseMode(EMode Mode, int32 Preset)
{
	if (bFinished || !CurrentEditor())
	{
		return FReply::Handled();
	}
	const bool bSelectUnit = !Preset && (Mode == EMode::Percent || Mode == EMode::Pixels);
	if (bSelectUnit && bUserInput && bInvalid)
	{
		// An invalid number such as 480% can still be corrected by pressing px.
		FString Value = Entry->GetText().ToString().TrimStartAndEnd();
		if (!Value.RemoveFromEnd(TEXT("%")) && !Value.RemoveFromEnd(TEXT("％")))
		{
			Value.RemoveFromEnd(TEXT("px"));
		}
		const FText NumberText = FText::FromString(Value.TrimEnd());
		{
			TGuardValue<bool> Guard(bUpdatingEntry, true);
			Entry->SetText(NumberText);
		}
		Draft->Placement.Layout.Mode = Mode;
		OnWidthChanged(NumberText);
		return FReply::Handled().SetUserFocus(Entry.ToSharedRef(), EFocusCause::SetDirectly);
	}
	const FMDHarborImageLayout::EMode Before = Draft->Placement.Layout.Mode;
	const bool bNumeric = Before == EMode::Percent || Before == EMode::Pixels;
	const int32 Number = bSelectUnit ? UnitValue(Mode) : Preset;
	if (bSelectUnit && Mode == EMode::Pixels && Number > 16384)
	{
		Feedback = LOCTEXT("PixelError", "Enter a whole number from 1 to 16384 px.");
		return FReply::Handled();
	}
	if (bSelectUnit && Mode == EMode::Percent && Number > 0
		&& (Number < FMDHarborMarkdown::MediaWidthPercentMin || Number > FMDHarborMarkdown::MediaWidthPercentMax))
	{
		// Clamping a conversion would resize the image without the user requesting a new size.
		Feedback = LOCTEXT("NoConversion", "This width falls outside 10–300%. Choose a scale below or keep the current width.");
		return FReply::Handled();
	}
	if (bSelectUnit && bNumeric && !bInvalid && Before != Mode && Number > 0)
	{
		PreviousUnit = UnitValue(Before);
	}
	else if (!bSelectUnit || !bNumeric || !Number)
	{
		PreviousUnit.Reset();
	}
	bUserInput = false;
	bInvalid = bSelectUnit && !Number;
	if (bInvalid)
	{
		Feedback = Mode == EMode::Pixels ? LOCTEXT("PixelError", "Enter a whole number from 1 to 16384 px.")
		: LOCTEXT("ScaleError", "Enter a whole percentage from 10 to 300%.");
	}
	Draft->Placement.Layout = {Mode, Number};
	Draft->Placement.Percent = Mode == EMode::Percent ? Number : 100;
	{
		TGuardValue<bool> Guard(bUpdatingEntry, true);
		Entry->SetText(Number ? FText::FromString(FString::FromInt(Number)) : FText::GetEmpty());
	}
	RefreshPreview();
	if (bSelectUnit)
	{
		return FReply::Handled().SetUserFocus(Entry.ToSharedRef(), EFocusCause::SetDirectly);
	}
	return FReply::Handled();
}

/** Accept ungrouped integers, including Japanese full-width input and pasted units. Reject overflow before conversion. */
void SMDHarborImageSizing::OnWidthChanged(const FText& Input)
{
	if (bUpdatingEntry || bFinished || !CurrentEditor())
	{
		return;
	}
	WatchDismissal();
	PreviousUnit.Reset();
	bUserInput = true;
	FString Value = Input.ToString().TrimStartAndEnd();
	for (TCHAR& Ch : Value)
	{
		if (Ch >= TEXT('０') && Ch <= TEXT('９'))
		{
			Ch = TCHAR(Ch - TEXT('０') + TEXT('0'));
		}
		else if (Ch == TEXT('％'))
		{
			Ch = TEXT('%');
		}
	}
	bool bPercent = Draft->Placement.Layout.Mode == EMode::Percent;
	if (Value.RemoveFromEnd(TEXT("%")))
	{
		bPercent = true;
	}
	else if (Value.RemoveFromEnd(TEXT("px")))
	{
		bPercent = false;
	}
	Value.TrimEndInline();
	bool bDigits = !Value.IsEmpty() && Value.Len() <= 5;
	for (const TCHAR Ch : Value)
	{
		if (Ch < TEXT('0') || Ch > TEXT('9'))
		{
			bDigits = false;
			break;
		}
	}
	const int32 Number = bDigits ? FCString::Atoi(*Value) : 0;
	bInvalid = bPercent ? Number < FMDHarborMarkdown::MediaWidthPercentMin || Number > FMDHarborMarkdown::MediaWidthPercentMax
		: Number < 1 || Number > 16384;
	if (bInvalid)
	{
		Summary = FText::GetEmpty();
		Feedback = bPercent ? LOCTEXT("ScaleError", "Enter a whole percentage from 10 to 300%.")
			: LOCTEXT("PixelError", "Enter a whole number from 1 to 16384 px.");
		RestorePreview();
		return;
	}
	Draft->Placement.Layout = bPercent ? FMDHarborImageLayout{} : FMDHarborImageLayout{EMode::Pixels, Number};
	Draft->Placement.Percent = bPercent ? Number : 100;
	RefreshPreview();
}

/** Enter commits one valid edit. Focus changes between fields never touch Markdown. */
void SMDHarborImageSizing::OnWidthCommitted(const FText& Input, ETextCommit::Type Commit)
{
	if (Commit != ETextCommit::OnEnter || bFinished || IsComposing())
	{
		return;
	}
	if (!Input.IsEmpty() || Draft->Placement.Layout.Mode == EMode::Percent || Draft->Placement.Layout.Mode == EMode::Pixels)
	{
		OnWidthChanged(Input);
	}
	Finish(true);
}

/** Report only decoded measurements from the selected source, never the previous image or its placeholder. */
void SMDHarborImageSizing::RefreshSourceMetrics(const FMDHarborImageView* Frame)
{
	if (!ReferenceWidth || !OriginalOption)
	{
		return;
	}
	const FVector2D Source = Frame ? Frame->Source : FVector2D::ZeroVector;
	if (MeasuredSource.IsSet() && MeasuredSource.GetValue() == Source)
	{
		return;
	}
	MeasuredSource = Source;

	const FText Tip = NSLOCTEXT("MDHarborSelection", "OriginalTip", "Use the original dimensions, shrinking to fit narrow views.");
	if (!Frame || Source.X <= 0. || Source.Y <= 0.)
	{
		IntrinsicSize = FText::GetEmpty();
		ReferenceWidth->SetText(FText::GetEmpty());
		OriginalOption->SetToolTipText(Tip);
		return;
	}

	IntrinsicSize = FText::FromString(FString::Printf(TEXT("%d × %d px"), FMath::RoundToInt32(Source.X), FMath::RoundToInt32(Source.Y)));
	OriginalOption->SetToolTipText(FText::Format(INVTEXT("{0}\n{1}"), IntrinsicSize, Tip));

	// Height-limited portraits may have a fractional reference width. Preserve precision in unit conversion.
	const double Width = Frame->ScaleReference().X;
	const int32 Rounded = FMath::RoundToInt32(Width);
	if (FMath::IsNearlyEqual(Width, double(Rounded), 1.e-6))
	{
		ReferenceWidth->SetText(FText::FromString(FString::Printf(TEXT("100%% = %d px"), Rounded)));
	}
	else
	{
		FNumberFormattingOptions Options;
		Options.SetMaximumFractionalDigits(2);
		ReferenceWidth->SetText(FText::Format(INVTEXT("100% ≈ {0} px"), FText::AsNumber(Width, &Options)));
	}
}

/** Preview the selected placement in the document, keeping all serialized block data untouched. */
void SMDHarborImageSizing::RefreshPreview()
{
	Summary = bInvalid ? FText::GetEmpty() : Draft->Placement.Label();
	const TSharedPtr<FMDHarborImageView> Frame = View.Pin();
	const bool bPendingSource = !Draft->Target.Equals(Original.Target, ESearchCase::CaseSensitive);
	RefreshSourceMetrics(!bPendingSource && Frame && Frame->bRaster ? Frame.Get() : nullptr);
	if (bInvalid)
	{
		RestorePreview();
		return;
	}
	if (Frame && !(Draft->Placement == Original.Placement))
	{
		WatchDismissal();
		// The frame borrows just the placement of the single shared draft, never its text fields.
		Frame->Preview = TSharedPtr<FMDHarborImagePlacement>(Draft, &Draft->Placement);
		Frame->Align(Draft->Placement.Alignment);
	}
	else
	{
		RestorePreview();
	}
	if (bPendingSource)
	{
		Feedback = LOCTEXT("PendingSource", "Apply to load the new image and check its size.");
		return;
	}
	if (!Frame || !Frame->bRaster)
	{
		Feedback = LOCTEXT("Unavailable", "Source dimensions unavailable. You can still set a width.");
		return;
	}
	if (Draft->Placement.Layout.Mode == EMode::Original)
	{
		Summary = IntrinsicSize;
	}
	// Show the exact number the other unit button will produce, including a reversible rounded value.
	if (Draft->Placement.Layout.Mode == EMode::Pixels || Draft->Placement.Layout.Mode == EMode::Percent)
	{
		const bool bPixels = Draft->Placement.Layout.Mode == EMode::Pixels;
		const int32 Other = UnitValue(bPixels ? EMode::Percent : EMode::Pixels);
		if (!bPixels || (Other >= FMDHarborMarkdown::MediaWidthPercentMin && Other <= FMDHarborMarkdown::MediaWidthPercentMax))
		{
			const FText Equivalent = bPixels ? FText::AsPercent(Other / 100.)
				: FText::FromString(FString::Printf(TEXT("%d px"), Other));
			Summary = FText::Format(INVTEXT("{0}  ≈  {1}"), Summary, Equivalent);
		}
	}
	const FVector2D Size = Frame->Size(Draft->Placement);
	const FString Dimensions = FString::Printf(TEXT("%d × %d px"), FMath::Max(1, FMath::RoundToInt32(Size.X)),
		FMath::Max(1, FMath::RoundToInt32(Size.Y)));
	const double Requested = Draft->Placement.Layout.Measure(Frame->Source, Frame->Bounds, Draft->Placement.Percent, 0.).X;
	Feedback = FText::Format(Size.X + .5 < Requested && Draft->Placement.Layout.Mode != EMode::Fill
		? LOCTEXT("Constrained", "Shown at {0} to fit this view. The requested size is kept.")
		: LOCTEXT("Dimensions", "Shown at {0} · Aspect ratio locked"), FText::FromString(Dimensions));
}

/** A combo can retain its menu after closing, even if only the text fields have changed. */
void SMDHarborImageSizing::WatchDismissal()
{
	if (bWatchingMenu || bFinished)
	{
		return;
	}
	FSlateApplication& Slate = FSlateApplication::Get();
	FWidgetPath Path;
	if (!Slate.GeneratePathToWidgetUnchecked(AsShared(), Path))
	{
		return;
	}
	if (const TSharedPtr<IMenu> Menu = Slate.FindMenuInWidgetPath(Path))
	{
		Menu->GetOnMenuDismissed().AddSP(this, &SMDHarborImageSizing::OnMenuDismissed);
		bWatchingMenu = true;
	}
}

/** Outside clicks should cancel a draft immediately, including menus retained by their anchors. */
void SMDHarborImageSizing::OnMenuDismissed(TSharedRef<IMenu>)
{
	bFinished = true;
	RestorePreview();
}

/** A dismissed older popup must never overwrite another popup's preview. */
void SMDHarborImageSizing::RestorePreview()
{
	const TSharedPtr<FMDHarborImageView> Frame = View.Pin();
	if (Frame && Draft && Frame->Preview.Pin().Get() == &Draft->Placement)
	{
		Frame->Preview.Reset();
		if (const TSharedPtr<SMDHarborMarkdownEditor> Owner = Editor.Pin(); Owner && Generation == Owner->WidgetGeneration && Owner->Blocks.IsValidIndex(Index))
		{
			Frame->Align(FMDHarborImagePlacement::Read(Owner->Blocks[Index]).Alignment);
		}
	}
}

/** Hold the form alive through dismissal and check the captured generation again before writing. */
FReply SMDHarborImageSizing::Finish(bool bApply)
{
	if (bFinished || (bApply && (bInvalid || !SourceError.IsEmpty() || IsComposing())))
	{
		return FReply::Handled();
	}
	const TSharedRef<SMDHarborImageSizing> KeepAlive = SharedThis(this);
	const TSharedPtr<SMDHarborMarkdownEditor> Owner = CurrentEditor();
	if (bApply)
	{
		// Finish an accepted IME candidate before reading the draft or closing the popup.
		if (!Owner || !TargetEntry->PrepareForEditorCommand() || !CaptionEntry->PrepareForEditorCommand()
			|| !SourceError.IsEmpty() || !Owner->PrepareForEditorCommand() || !CurrentEditor())
		{
			return FReply::Handled();
		}
		if (Owner->CommandScope == EMDHarborCommandScope::Cell && !Owner->CanResizeTableImage(Draft->Target))
		{
			SourceError = LOCTEXT("CellTarget", "Use an image available to this table cell.");
			return FReply::Handled();
		}
	}
	bFinished = true;
	RestorePreview();
	FSlateApplication& Slate = FSlateApplication::Get();
	if (Slate.FindWidgetWindow(KeepAlive))
	{
		Slate.DismissMenuByWidget(KeepAlive);
	}
	const bool bPublish = bApply && CurrentEditor().IsValid();
	if (bPublish)
	{
		Owner->ApplyImageSettings(Index, *Draft);
	}
	// A replacement rebuilds the image. Return focus for immediate Undo only if this exact edit is still selected.
	const bool bReplaced = bPublish && !Draft->Target.Equals(Original.Target, ESearchCase::CaseSensitive)
		&& Owner->WidgetGeneration == Generation + 1 && Owner->SelectedImageIndex() == Index && Draft->Matches(Owner->Blocks[Index]);
	if (Owner && (Generation == Owner->WidgetGeneration || bReplaced) && Slate.FindWidgetWindow(Owner.ToSharedRef()))
	{
		return FReply::Handled().SetUserFocus(Owner.ToSharedRef(), EFocusCause::SetDirectly);
	}
	return FReply::Handled();
}

/** Preview a key press on its way to the focused widget. */
FReply SMDHarborImageSizing::OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Key)
{
	// Escape cancels every staged field unless an IME candidate or a nested menu owns the key.
	if (IsComposing())
	{
		return FReply::Unhandled();
	}
	if (FMDHarborMenu::RoutePopupKey(Key))
	{
		return FReply::Handled();
	}
	if (Key.GetKey() == EKeys::Escape)
	{
		return Finish(false);
	}
	return SCompoundWidget::OnPreviewKeyDown(Geometry, Key);
}

/** Handle a key press routed from the focused widget and return the requested Slate actions. */
FReply SMDHarborImageSizing::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Key)
{
	// Offer the same keyboard actions to the form as to the focused field.
	if (IsComposing())
	{
		return FReply::Unhandled();
	}
	if (Key.GetKey() == EKeys::Escape)
	{
		return Finish(false);
	}
	if (Key.GetKey() == EKeys::Enter && !Key.IsShiftDown())
	{
		return Finish(true);
	}
	return SCompoundWidget::OnKeyDown(Geometry, Key);
}

#undef LOCTEXT_NAMESPACE
