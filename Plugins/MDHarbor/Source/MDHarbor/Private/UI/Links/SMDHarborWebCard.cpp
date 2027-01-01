/** @file A compact domain and title tile with an on-demand local metadata editor. */
#include "UI/Links/SMDHarborWebCard.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SNullWidget.h"
#include "InputCoreTypes.h"
#include "Markdown/Links/MDHarborWebLink.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborWebCard"

/** Never spawn hidden text fields in a reading view. */
void SMDHarborWebCard::Construct(const FArguments& Args)
{
	Model = Args._Content;
	Changed = Args._OnChanged;
	BuildFace = Args._OnBuildFace;
	Convert = Args._OnInline;
	bReadOnly = Args._ReadOnly;
	if (!bReadOnly && Model.Target.IsEmpty())
	{
		ShowForm();
	}
	else
	{
		ShowCard();
	}
	// Initial construction can occur during a rebuild while another block owns the caret.
	Editing = Args._OnEditing;
}

/** Render the same caption, icon and actions used by document and Unreal cards. */
void SMDHarborWebCard::ShowCard()
{
	ChildSlot[BuildFace.IsBound() ? BuildFace.Execute() : SNullWidget::NullWidget];
}

/** Initialize the form without writing back until the first user change. */
FReply SMDHarborWebCard::ShowForm()
{
	if (bReadOnly)
	{
		return FReply::Unhandled();
	}
	Editing.ExecuteIfBound();
	if (Address)
	{
		return FReply::Handled().SetUserFocus(Address.ToSharedRef());
	}
	namespace Style = MDHarborStyle;
	bInvalid = false;
	const auto Field = [this](TSharedPtr<SEditableTextBox>& Box, FName FieldTag, const FString& Value, const FText& Hint)
	{
		return SAssignNew(Box, SMDHarborEntry).Style(Style::Field()).Tag(FieldTag)
			.Text(FText::FromString(Value)).HintText(Hint).ToolTipText(Hint).SelectAllTextWhenFocused(true)
			.OnTextChanged_Lambda([this](const FText&) { Update(); })
			.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Type)
			{
				if (Type == ETextCommit::OnEnter && !bInvalid && Address)
				{
					Finish();
					FSlateApplication::Get().SetKeyboardFocus(AsShared());
				}
			});
	};
	ChildSlot
	[
		SNew(SBorder).BorderImage(Style::Card()).Padding(12.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[Field(Address, TEXT("MDHarbor.Card.Address"), Model.Target, INVTEXT("https://…"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
			[Field(Caption, TEXT("MDHarbor.Card.Caption"), Model.Label, LOCTEXT("Caption", "Link title (optional)"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
			[Field(Summary, TEXT("MDHarbor.Card.Description"), Model.Description, LOCTEXT("Summary", "Description (optional)"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 7, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0, 0, 8, 0)
				[
					SNew(STextBlock).Font(Style::Font(9)).AutoWrapText(true)
					.ColorAndOpacity_Lambda([this]() { return FSlateColor(bInvalid ? Style::Draft : Style::Muted); })
					.Text_Lambda([this]()
					{
						return bInvalid ? NSLOCTEXT("MDHarborLinkEditor", "InvalidWeb", "Enter an HTTP or HTTPS address without credentials or spaces.")
							: LOCTEXT("Local", "Only the text you enter is stored. The site is contacted only when you open it.");
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Card.Done")).Tone(EMDHarborTone::Primary)
					.Icon(EMDHarborIcon::Check).Text(LOCTEXT("Done", "Done"))
					.IsEnabled_Lambda([this]() { return !bInvalid && !Model.Target.IsEmpty(); })
					.OnClicked(this, &SMDHarborWebCard::Finish)
				]
			]
		]
	];
	return FReply::Handled().SetUserFocus(Address.ToSharedRef());
}

/** Maintain normal autosave semantics while the editor contains a valid address. */
void SMDHarborWebCard::Update()
{
	if (!Address || !Caption || !Summary)
	{
		return;
	}
	FMDHarborCardText Value{Address->GetText().ToString().TrimStartAndEnd(), Caption->GetText().ToString(), Summary->GetText().ToString()};
	bInvalid = MDHarborWebLink::Host(Value.Target).IsEmpty();
	if (bInvalid)
	{
		return;
	}
	Model = MoveTemp(Value);
	Changed.ExecuteIfBound(Model);
}

/** Avoid forwarding an incomplete or unsupported destination to the host. */
FReply SMDHarborWebCard::Finish()
{
	if (Model.Target.IsEmpty())
	{
		return Convert.IsBound() ? Convert.Execute() : FReply::Handled();
	}
	ShowCard();
	Address.Reset();
	Caption.Reset();
	Summary.Reset();
	return FReply::Handled().SetUserFocus(AsShared());
}

/** Handle a key press routed from the focused widget and return the requested Slate actions. */
FReply SMDHarborWebCard::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	// Keep card-specific commands local and leave the rest to the workspace.
	if (!bReadOnly && Address && Event.GetKey() == EKeys::Escape)
	{
		return Finish();
	}
	return SCompoundWidget::OnKeyDown(Geometry, Event);
}

#undef LOCTEXT_NAMESPACE
