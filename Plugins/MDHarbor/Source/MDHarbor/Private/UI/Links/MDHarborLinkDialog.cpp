/** @file One anchored link editor for every supported destination and presentation. */
#include "UI/Links/MDHarborLinkDialog.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/ITextInputMethodSystem.h"
#include "InputCoreTypes.h"
#include "Integrations/MDHarborAssetLinks.h"
#include "Integrations/References/MDHarborReference.h"
#include "Markdown/Links/MDHarborWebLink.h"
#include "Markdown/MDHarborMarkdownSyntax.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborLinkEditor"

namespace MDHarborLinkDialogPrivate
{
	/** Keep IME composition and unfinished destinations out of the document. */
	struct FInput
	{
		FMDHarborLink Value;
		FString OriginalTarget;
		TFunction<void(FMDHarborLinkDialog::EAction, const FMDHarborLink&)> Complete;
		FText Error;
		TWeakPtr<SMDHarborEntry> Address;
		TWeakPtr<SMDHarborEntry> Caption;
		TWeakPtr<SMDHarborEntry> Description;
		bool bClosed = false;
		bool bGeneratedCaption = false;

		/** Follow a new destination only for blank or untouched machine-generated names. */
		FMDHarborLink Resolve(const FString& Target, const FString& Suggestion = FString()) const
		{
			FMDHarborLink Link = Value;
			const bool bRetarget = !OriginalTarget.Equals(Target, ESearchCase::CaseSensitive);
			Link.Target = bRetarget ? MDHarborSyntax::NewAddress(Target) : Target;
			// Existing blank captions resolve at display time. Confirming them must not bake the fallback into Markdown.
			if (bGeneratedCaption ? bRetarget : FStringView(Link.Label).TrimStart().IsEmpty())
			{
				Link.Label = Suggestion;
				Link.Label = Link.Caption();
			}
			return Link;
		}

		/** Accept only complete built-in references and safe HTTP addresses as live destinations. */
		void Validate()
		{
			Error = FText::GetEmpty();
			if (Value.Label.Contains(TEXT("\r")) || Value.Label.Contains(TEXT("\n")))
			{
				Error = LOCTEXT("InvalidLabel", "Display names cannot contain line breaks.");
			}
			else if (!Value.Target.IsEmpty() && !Value.IsValid())
			{
				if (Value.Target.StartsWith(TEXT("https:")) || Value.Target.StartsWith(TEXT("http:")))
				{
					Error = LOCTEXT("InvalidWeb", "Enter an HTTP or HTTPS address without credentials or spaces.");
				}
				else if (Value.Target.StartsWith(TEXT("ueasset:")))
				{
					Error = LOCTEXT("InvalidReference", "Enter a valid Unreal reference or choose one below.");
				}
				else
				{
					Error = LOCTEXT("InvalidTarget", "Check the address or choose another destination.");
				}
			}
		}

		/** Give the active IME first refusal on Enter, Escape and editing shortcuts. */
		bool IsComposing() const
		{
			for (const TWeakPtr<SMDHarborEntry>& Entry : {Address, Caption, Description})
			{
				if (const TSharedPtr<SMDHarborEntry> Field = Entry.Pin(); Field && Field->GetInputContext()->IsComposing())
				{
					return true;
				}
			}
			return false;
		}

		/** Do not reparse an Unreal path during every Slate attribute update. */
		bool CanApply() const
		{
			return !bClosed && !Value.Target.IsEmpty() && Error.IsEmpty();
		}
	};
}

/** Anchor to the caret or selected block, keeping actions reachable in narrow, shallow docks. */
FReply FMDHarborLinkDialog::Show(const TSharedRef<SWidget>& Owner, FVector2D Anchor) const
{
	TSharedPtr<SMDHarborEntry> Address;
	const TSharedRef<SWidget> Content = Build(Address);
	const FVector2D Available = Owner->GetCachedGeometry().GetLocalSize();
	const float Width = FMath::Clamp(static_cast<float>(Available.X) - 16.f, 344.f, 460.f);
	const float Height = FMath::Clamp(static_cast<float>(Available.Y) - 12.f, 300.f, 470.f);
	const TSharedRef<SBox> Body = SNew(SBox).WidthOverride(Width).MaxDesiredHeight(Height)
	[
		SNew(SScrollBox)
		+ SScrollBox::Slot()[Content]
	];
	if (FMDHarborMenu::OpenContext(Owner, Body, Anchor, false))
	{
		FSlateApplication::Get().SetKeyboardFocus(Address);
	}
	return FReply::Handled();
}

/** Bind all picker results to the original range and the display mode chosen before opening the picker. */
TSharedRef<SWidget> FMDHarborLinkDialog::Build(TSharedPtr<SMDHarborEntry>& Address) const
{
	using namespace MDHarborLinkDialogPrivate;
	using ELinkChoice = EAction;
	const bool bNew = !bHasLink;
	const TSharedRef<FInput> Input = MakeShared<FInput>();
	// The completion may own an entire source document. Share one copy between all button and key handlers.
	Input->Complete = Finish;
	Input->Value = Initial;
	if (bNew && !bMultiple && Initial.Target.IsEmpty() && !MDHarborWebLink::Host(Initial.Label).IsEmpty())
	{
		Input->Value.Target = Initial.Label;
	}
	Input->OriginalTarget = Input->Value.Target;
	Input->bGeneratedCaption = !Input->OriginalTarget.IsEmpty()
		&& ((bHasLink && FStringView(Initial.Label).TrimStart().IsEmpty())
			|| Input->OriginalTarget.Equals(Initial.Label, ESearchCase::CaseSensitive)
			|| FMDHarborLink{FString(), Input->OriginalTarget}.Caption().Equals(Initial.Label, ESearchCase::CaseSensitive));
	Input->Validate();
	const auto Close = [Input](EAction Choice)
	{
		if (Input->bClosed || Input->IsComposing() || (Choice == EAction::Apply && !Input->CanApply()))
		{
			return FReply::Handled();
		}
		Input->bClosed = true;
		const TSharedRef<FInput> Pending = Input;
		const FMDHarborLink Link = Choice == EAction::Apply ? Input->Resolve(Input->Value.Target) : Input->Value;
		FSlateApplication::Get().DismissAllMenus();
		if (Pending->Complete)
		{
			Pending->Complete(Choice, Link);
		}
		return FReply::Handled();
	};
	const auto Key = [Close, bNew, Input](const FGeometry&, const FKeyEvent& Event)
	{
		if (Input->IsComposing())
		{
			return FReply::Unhandled();
		}
		if (Event.GetKey() == EKeys::Escape)
		{
			return Close(EAction::Cancel);
		}
		if (Event.GetKey() == EKeys::Enter)
		{
			return Close(EAction::Apply);
		}
		if (!bNew && MDHarborKeys::Resolve(Event) == MDHarborKeys::EAction::Unlink)
		{
			return Close(EAction::Remove);
		}
		return FReply::Unhandled();
	};
	const auto LinkTo = [Input](const FString& Label, const FString& Url)
	{
		if (Input->bClosed || !Input->Complete)
		{
			return;
		}
		const FMDHarborLink Link = Input->Resolve(Url, Label);
		if (Link.IsValid())
		{
			Input->bClosed = true;
			Input->Complete(EAction::Apply, Link);
		}
	};
	const auto Mode = [Input](bool bCard, const FText& Label, const FText& Hint)
	{
		return SNew(SMDHarborButton)
			.Tag(bCard ? TEXT("MDHarbor.Link.Card") : TEXT("MDHarbor.Link.Inline"))
			.Tone(EMDHarborTone::Tab).Icon(bCard ? EMDHarborIcon::Preview : EMDHarborIcon::Link)
			.Text(Label).ToolTipText(Hint).Selected_Lambda([Input, bCard]() { return bCard == Input->Value.bCard; })
			.OnClicked_Lambda([Input, bCard]()
			{
				Input->Value.bCard = bCard;
				Input->Validate();
				return FReply::Handled();
			});
	};
	TSharedPtr<SMDHarborEntry> Caption;
	TSharedPtr<SMDHarborEntry> Description;
	const auto Action = [Close](const FText& Text, const FText& Hint, bool bVisible, ELinkChoice Choice)
	{
		return SNew(SMDHarborButton)
			.Visibility(bVisible ? EVisibility::Visible : EVisibility::Collapsed)
			.ContentPadding(FMargin(6.f, 4.f)).Text(Text).ToolTipText(Hint)
			.OnClicked_Lambda([Close, Choice]() { return Close(Choice); });
	};
	const TSharedRef<SBorder> Content = SNew(SBorder).Padding(FMargin(16.f, 12.f))
		.BorderImage(MDHarborStyle::Card())
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Font(MDHarborStyle::Font(9, true)).ColorAndOpacity(MDHarborStyle::Muted)
				.AutoWrapText(true).Text(bMultiple ? LOCTEXT("KeepRows", "Keep each selected line’s text and link it to the same target.") : LOCTEXT("Label", "Display name"))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 8.f)
			[
				SAssignNew(Caption, SMDHarborEntry).Tag(TEXT("MDHarbor.Link.Label")).Style(MDHarborStyle::Field()).Text(FText::FromString(Input->Value.Label))
				.Visibility(bMultiple ? EVisibility::Collapsed : EVisibility::Visible)
				.HintText(LOCTEXT("NoLabel", "Leave blank to show the target"))
				.OnTextChanged_Lambda([Input](const FText& Value)
				{
					Input->bGeneratedCaption = false;
					Input->Value.Label = Value.ToString();
					Input->Validate();
				})
				.OnKeyDownHandler_Lambda(Key)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(MDHarborStyle::Font(9, true)).ColorAndOpacity(MDHarborStyle::Muted)
					.Text(LOCTEXT("Target", "Link target")).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SHorizontalBox)
					.IsEnabled_Lambda([Input]() { return Input->Value.Target.Equals(Input->OriginalTarget, ESearchCase::CaseSensitive); })
					+ SHorizontalBox::Slot().AutoWidth()[Action(LOCTEXT("Open", "Open"), LOCTEXT("OpenHelp", "Open link   Ctrl+click"), bCanOpen, ELinkChoice::Open)]
					+ SHorizontalBox::Slot().AutoWidth()[Action(LOCTEXT("Browse", "Locate"), LOCTEXT("BrowseHelp", "Show in Content Browser"), bCanBrowse, ELinkChoice::Browse)]
					+ SHorizontalBox::Slot().AutoWidth()[Action(LOCTEXT("Copy", "Copy"), LOCTEXT("CopyHelp", "Copy link address"), !Initial.Target.IsEmpty(), ELinkChoice::Copy)]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
			[
				SAssignNew(Address, SMDHarborEntry).Tag(TEXT("MDHarbor.Link.Target")).Style(MDHarborStyle::Field()).Text(FText::FromString(Input->Value.Target))
				.HintText(LOCTEXT("UrlHint", "Paste a URL or use the buttons below"))
				.SelectAllTextWhenFocused(true)
				.OnTextChanged_Lambda([Input](const FText& Value) { Input->Value.Target = Value.ToString().TrimStartAndEnd(); Input->Validate(); })
				.OnKeyDownHandler_Lambda(Key)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).ColorAndOpacity(MDHarborStyle::Draft).Font(MDHarborStyle::Font(9)).AutoWrapText(true)
				.Visibility_Lambda([Input]() { return Input->Error.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
				.Text_Lambda([Input]() { return Input->Error; })
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f, 0.f, 14.f)
			[
				SNew(SHorizontalBox)
				.IsEnabled_Lambda([Input]() { return !Input->Value.Label.Contains(TEXT("\n")) && !Input->Value.Label.Contains(TEXT("\r")); })
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Link.Document")).Tone(EMDHarborTone::Neutral).Icon(EMDHarborIcon::Document).IconSize(14.f)
					.Text(LOCTEXT("ChooseDocumentLabel", "Document")).ToolTipText(LOCTEXT("FindSheet", "Choose document or sheet…"))
					.Visibility(OnSheetPicker.IsBound() ? EVisibility::Visible : EVisibility::Collapsed)
					.OnClicked_Lambda([Picker = OnSheetPicker, LinkTo, Input]()
					{
						if (Input->bClosed || Input->IsComposing())
						{
							return FReply::Handled();
						}
						const FOnMDHarborSheetPicker Open = Picker;
						const auto Apply = LinkTo;
						FSlateApplication::Get().DismissAllMenus();
						Open.ExecuteIfBound([Apply](const FMDHarborSheetChoice& Sheet) { Apply(Sheet.Label(), Sheet.Url()); });
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(6.f, 0.f)
				[
					SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Link.Asset")).Tone(EMDHarborTone::Neutral).Icon(EMDHarborIcon::Asset).IconSize(14.f)
					.Text(NSLOCTEXT("MDHarborReferences", "Asset", "Asset")).ToolTipText(LOCTEXT("FindAsset", "Choose asset…"))
					.Visibility(OnAssetPicker.IsBound() ? EVisibility::Visible : EVisibility::Collapsed)
					.OnClicked_Lambda([Picker = OnAssetPicker, LinkTo, Input]()
					{
						if (Input->bClosed || Input->IsComposing())
						{
							return FReply::Handled();
						}
						const FOnMDHarborAssetPicker Open = Picker;
						const auto Apply = LinkTo;
						FSlateApplication::Get().DismissAllMenus();
						Open.ExecuteIfBound([Apply](const TArray<FString>& Paths)
						{
							if (Paths.Num() == 1)
							{
								if (const TOptional<FMDHarborReference> Ref = FMDHarborReference::Parse(Paths[0]))
								{
									Apply(Ref->Label(), Ref->Target());
								}
							}
						}, true);
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Link.Reference")).Tone(EMDHarborTone::Neutral).Icon(EMDHarborIcon::Type).IconSize(14.f)
					.Text(LOCTEXT("ChooseReferenceLabel", "Reference"))
					.ToolTipText(LOCTEXT("ChooseReferenceHint", "Choose an Unreal type, asset, property, function or parameter…"))
					.Visibility(OnReferencePicker.IsBound() ? EVisibility::Visible : EVisibility::Collapsed)
					.OnClicked_Lambda([Picker = OnReferencePicker, LinkTo, Input]()
					{
						if (Input->bClosed || Input->IsComposing())
						{
							return FReply::Handled();
						}
						const FOnMDHarborReferencePicker Open = Picker;
						const auto Apply = LinkTo;
						FSlateApplication::Get().DismissAllMenus();
						Open.ExecuteIfBound(TEXT("reference"), FMDHarborReferencePicked::CreateLambda([Apply](const FString& Markdown)
						{
							const TArray<FMDHarborAssetReference> Links = FMDHarborAssetLinks::Parse(Markdown);
							if (Links.Num() == 1 && !Links[0].Target.IsEmpty())
							{
								Apply(MDHarborInline::UnescapeLabel(Links[0].Label), Links[0].Target);
							}
						}));
						return FReply::Handled();
					})
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SAssignNew(Description, SMDHarborEntry).Tag(TEXT("MDHarbor.Link.Description")).Style(MDHarborStyle::Field())
				.Text(FText::FromString(Input->Value.Format.TitleText()))
				.Visibility(bMultiple ? EVisibility::Collapsed : EVisibility::Visible)
				.HintText(NSLOCTEXT("MDHarborWebCard", "Summary", "Description (optional)"))
				.OnTextChanged_Lambda([Input](const FText& Value) { Input->Value.SetDescription(Value.ToString()); })
				.OnKeyDownHandler_Lambda(Key)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
			[
				SNew(SHorizontalBox).Visibility(bCanCard ? EVisibility::Visible : EVisibility::Collapsed)
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[Mode(false, LOCTEXT("InlineMode", "Inline"), NSLOCTEXT("MDHarborWebCard", "Inline", "Convert to an inline link"))]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[Mode(true, LOCTEXT("CardMode", "Card"), LOCTEXT("AsCard", "Show as a link card"))]
			]
			+ SVerticalBox::Slot().AutoHeight().VAlign(VAlign_Bottom)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Left)
				[
					SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Link.Remove")).Tone(EMDHarborTone::Danger)
					.Visibility(bNew ? EVisibility::Collapsed : EVisibility::Visible)
					.ToolTipText(MDHarborKeys::Tip(MDHarborKeys::EAction::Unlink,
						LOCTEXT("RemoveHelp", "Remove the link and keep its text and formatting")))
					.Text(LOCTEXT("Remove", "Remove link")).OnClicked_Lambda([Close]() { return Close(ELinkChoice::Remove); })
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f)
				[
					SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Link.Cancel")).Text(LOCTEXT("Cancel", "Cancel")).OnClicked_Lambda([Close]() { return Close(ELinkChoice::Cancel); })
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Link.Apply")).Tone(EMDHarborTone::Primary).ContentPadding(FMargin(16.f, 6.f))
					.Text(bNew ? LOCTEXT("Create", "Insert") : LOCTEXT("Apply", "Apply"))
					.IsEnabled_Lambda([Input]() { return Input->CanApply(); })
					.OnClicked_Lambda([Close]() { return Close(ELinkChoice::Apply); })
				]
			]
		];
	Input->Address = Address;
	Input->Caption = Caption;
	Input->Description = Description;
	return Content;
}

#undef LOCTEXT_NAMESPACE
