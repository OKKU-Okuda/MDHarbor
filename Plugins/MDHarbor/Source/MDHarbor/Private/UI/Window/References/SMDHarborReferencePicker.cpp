/** @file Search UI for Unreal types, Blueprint assets and reflected members. */
#include "UI/Window/References/SMDHarborReferencePicker.h"

#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Window/References/MDHarborReferenceView.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/STableRow.h"

#define LOCTEXT_NAMESPACE "MDHarborReferences"

/** Keep one input and one result list alive when switching between owners and members. */
void SMDHarborReferencePicker::Construct(const FArguments& InArgs)
{
	OnPicked = InArgs._OnPicked;
	bLibrary = InArgs._Mode == TEXT("library");
	bTypeOnly = InArgs._Mode == TEXT("class");
	if (bTypeOnly)
	{
		OwnerScope = EScope::Native;
	}
	if (InArgs._Mode == TEXT("property"))
	{
		MemberScope = EScope::Properties;
	}
	if (InArgs._Mode == TEXT("function"))
	{
		MemberScope = EScope::Functions;
	}
	if (InArgs._Mode == TEXT("parameter"))
	{
		MemberScope = EScope::Parameters;
	}
	SetCanTick(false);
	if (!InArgs._InitialOwner.IsEmpty())
	{
		// The browser already established the owner. Query only its members, never the whole registry.
		bFixedOwner = true;
		Owner = MakeShared<FInfo>();
		Owner->Reference.Path = InArgs._InitialOwner;
		ReadMembers();
	}
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SMDHarborButton).Icon(EMDHarborIcon::Back).ToolTipText(LOCTEXT("Back", "Back"))
				.Visibility_Lambda([this]() { return Owner && (!bFixedOwner || SelectedFunction) ? EVisibility::Visible : EVisibility::Collapsed; })
				.OnClicked(this, &SMDHarborReferencePicker::Back)
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(5.f, 0.f, 8.f, 0.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(this, &SMDHarborReferencePicker::Title).Font(MDHarborStyle::Font(13, true))
					.ColorAndOpacity(MDHarborStyle::Text).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Font(MDHarborStyle::Font(9)).ColorAndOpacity(MDHarborStyle::Muted)
					.Visibility_Lambda([this]() { return Owner ? EVisibility::Visible : EVisibility::Collapsed; })
					.Text_Lambda([this]() { return Owner ? FText::FromString(Owner->Reference.Path) : FText::GetEmpty(); })
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SMDHarborButton).Icon(EMDHarborIcon::Link).Tone(EMDHarborTone::Neutral)
				.Text_Lambda([this]()
				{
					if (SelectedFunction)
					{
						return LOCTEXT("ChooseFunction", "Choose function");
					}
					return bLibrary ? LOCTEXT("SelectOwner", "Choose owner") : LOCTEXT("InsertOwner", "Link to owner");
				})
				.Visibility_Lambda([this]() { return Owner && (!bFixedOwner || SelectedFunction) ? EVisibility::Visible : EVisibility::Collapsed; })
				.OnClicked_Lambda([this]()
				{
					if (SelectedFunction)
					{
						Insert(SelectedFunction->Reference);
					}
					else if (Owner)
					{
						Insert(Owner->Reference);
					}
					return FReply::Handled();
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(7.f, 0.f, 0.f, 0.f).VAlign(VAlign_Center)
			[
				SNew(SMDHarborButton).Icon(EMDHarborIcon::Close).ToolTipText(LOCTEXT("Close", "Close"))
				.OnClicked(this, &SMDHarborReferencePicker::Close)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SAssignNew(Search, SMDHarborEntry).Style(MDHarborStyle::Field()).Font(MDHarborStyle::Font(11))
			.HintText_Lambda([this]()
			{
				return Owner ? LOCTEXT("MemberSearch", "Search names, types, signatures or categories")
					: LOCTEXT("OwnerSearch", "Search by name, class or path");
			})
			.ClearKeyboardFocusOnCommit(false)
			.OnTextChanged(this, &SMDHarborReferencePicker::QueryChanged)
			.OnTextCommitted(this, &SMDHarborReferencePicker::CommitQuery)
			.OnKeyDownHandler(this, &SMDHarborReferencePicker::Navigate)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SAssignNew(Scopes, SBox)[BuildScopes()]
		]
		+ SVerticalBox::Slot().AutoHeight()[MDHarborStyle::Rule()]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Text_Lambda([this]() { return Failure; }).AutoWrapText(true)
			.Visibility_Lambda([this]() { return Failure.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
			.Font(MDHarborStyle::Font()).ColorAndOpacity(MDHarborStyle::Danger).Margin(FMargin(8.f, 7.f))
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 5.f)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SAssignNew(List, SListView<FItem>).ListViewStyle(MDHarborStyle::List()).ListItemsSource(&Rows).SelectionMode(ESelectionMode::Single)
				.OnGenerateRow(this, &SMDHarborReferencePicker::BuildRow)
				.OnMouseButtonClick(this, &SMDHarborReferencePicker::Activate)
			]
			+ SOverlay::Slot().VAlign(VAlign_Center).HAlign(HAlign_Center)
			[
				SNew(STextBlock).Font(MDHarborStyle::Font()).ColorAndOpacity(MDHarborStyle::Muted)
				.Visibility_Lambda([this]() { return Rows.IsEmpty() && Failure.IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				.Text_Lambda([this]()
				{
					if (bPending)
					{
						return LOCTEXT("Searching", "Searching…");
					}
					return Owner ? LOCTEXT("NoMembers", "No matching visible members.")
						: LOCTEXT("NoOwners", "No matching types or assets.");
				})
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[MDHarborStyle::Rule()]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 10.f, 4.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(MDHarborStyle::Font(9)).ColorAndOpacity(MDHarborStyle::Muted)
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.Text_Lambda([this]()
				{
					if (Owner && !SelectedFunction && MemberScope == EScope::Parameters)
					{
						return LOCTEXT("FunctionFirst", "Choose a function to see its parameters.");
					}
					if (bFixedOwner && !SelectedFunction)
					{
						return NSLOCTEXT("MDHarborPickers", "Keys", "↑ ↓  Move    Enter  Confirm    Esc  Close");
					}
					if (bLibrary && Owner)
					{
						return LOCTEXT("ChooseHint", "↑ ↓  Move    Enter  Choose    Esc  Back");
					}
					return Owner || bTypeOnly ? LOCTEXT("PickHint", "↑ ↓  Move    Enter  Insert    Esc  Back")
						: LOCTEXT("OwnersHint", "Choose a type or asset to inspect its members.");
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f, 0.f, 0.f)
			[
				SNew(STextBlock).Text_Lambda([this]() { return ResultCount; }).Font(MDHarborStyle::Font(9))
				.ColorAndOpacity(MDHarborStyle::Muted)
			]
		]
	];
	QueryChanged(FText::GetEmpty());
}

/** Initial focus goes directly into the query rather than the first filter. */
TSharedPtr<SWidget> SMDHarborReferencePicker::InitialFocus() const
{
	return Search;
}

/** Display the selected owner's type name before listing members. */
FText SMDHarborReferencePicker::Title() const
{
	if (SelectedFunction)
	{
		return SelectedFunction->Title();
	}
	if (Owner)
	{
		return Owner->Title();
	}
	if (bLibrary)
	{
		return LOCTEXT("PickerForLibrary", "Choose an Unreal reference");
	}
	if (bTypeOnly)
	{
		return LOCTEXT("ClassTitle", "Insert a type");
	}
	if (MemberScope == EScope::Properties)
	{
		return LOCTEXT("PropertyTitle", "Insert a property");
	}
	if (MemberScope == EScope::Functions)
	{
		return LOCTEXT("FunctionTitle", "Insert a function");
	}
	if (MemberScope == EScope::Parameters)
	{
		return LOCTEXT("ParameterTitle", "Insert a function parameter");
	}
	return LOCTEXT("Title", "Insert reference");
}

/** Replace the owner source filters with member types once a specific owner is selected. */
TSharedRef<SWidget> SMDHarborReferencePicker::BuildScopes()
{
	if (SelectedFunction)
	{
		return SNew(STextBlock).Text(LOCTEXT("Parameters", "Parameters"))
			.Font(MDHarborStyle::Font(10, true)).ColorAndOpacity(MDHarborStyle::Muted);
	}
	const TSharedRef<SHorizontalBox> Group = SNew(SHorizontalBox);
	if (bTypeOnly)
	{
		return Group;
	}
	Group->AddSlot().AutoWidth()[ScopeButton(EScope::All, LOCTEXT("All", "All"))];
	if (Owner)
	{
		Group->AddSlot().AutoWidth().Padding(3.f, 0.f)[ScopeButton(EScope::Properties, LOCTEXT("Properties", "Properties"))];
		Group->AddSlot().AutoWidth()[ScopeButton(EScope::Functions, LOCTEXT("Functions", "Functions"))];
		Group->AddSlot().AutoWidth().Padding(3.f, 0.f)[ScopeButton(EScope::Parameters, LOCTEXT("Parameters", "Parameters"))];
	}
	else
	{
		Group->AddSlot().AutoWidth().Padding(3.f, 0.f)[ScopeButton(EScope::Native, LOCTEXT("Native", "C++"))];
		Group->AddSlot().FillWidth(1.f).HAlign(HAlign_Left)[ScopeButton(EScope::Assets, LOCTEXT("Assets", "Blueprints & data assets"))];
	}
	return Group;
}

/** Change scope on click, preserving the current query and keyboard focus. */
TSharedRef<SWidget> SMDHarborReferencePicker::ScopeButton(EScope Value, const FText& Label)
{
	const FName ScopeTag = Value == EScope::Properties ? FName(TEXT("MDHarbor.Reference.Properties"))
		: Value == EScope::Functions ? FName(TEXT("MDHarbor.Reference.Functions")) : NAME_None;
	return SNew(SMDHarborButton).Tag(ScopeTag).Text(Label).ToolTipText(Label).ContentPadding(FMargin(10.f, 5.f)).IsFocusable(false)
		.Selected_Lambda([this, Value]() { return Value == (Owner ? MemberScope : OwnerScope); })
		.OnClicked_Lambda([this, Value]()
		{
			EScope& Scope = Owner ? MemberScope : OwnerScope;
			if (Scope != Value)
			{
				Scope = Value;
				Refresh();
			}
			return FReply::Handled().SetUserFocus(Search.ToSharedRef());
		});
}

/** Keep the display name and signature readable, with the complete declaration in a tooltip. */
TSharedRef<ITableRow> SMDHarborReferencePicker::BuildRow(FItem Item, const TSharedRef<STableViewBase>& OwnerTable)
{
	using namespace MDHarborReferenceView;
	const bool bObject = Item->Reference.Kind == EMDHarborReferenceKind::Object;
	const FText TitleText = Item->Title();
	const FText Subtitle = FText::FromString(bObject ? Item->Reference.Path : Item->Signature);
	const FText Context = FText::FromString(bObject ? Item->Signature : Item->Category);
	TSharedRef<SWidget> PinsButton = SNullWidget::NullWidget;
	if (Item->ParameterCount > 0)
	{
		PinsButton = SNew(SMDHarborButton).Icon(EMDHarborIcon::Right).Tone(EMDHarborTone::Neutral)
			.Text(FText::Format(LOCTEXT("PinCount", "Pins ({0})"), FText::AsNumber(Item->ParameterCount)))
			.ToolTipText(LOCTEXT("BrowsePins", "Choose an input, output or return value"))
			.OnClicked(this, &SMDHarborReferencePicker::ShowParameters, Item);
	}
	TArray<FText> Lines{TitleText};
	if (!Item->Signature.IsEmpty())
	{
		Lines.Add(FText::FromString(Item->Signature));
	}
	if (!Item->Category.IsEmpty())
	{
		Lines.Add(FText::FromString(Item->Category));
	}
	if (!Item->DeclaringClass.IsEmpty())
	{
		Lines.Add(FText::FromString(Item->DeclaringClass));
	}
	const FText Flags = Exposure(*Item);
	if (!Flags.IsEmpty())
	{
		Lines.Add(Flags);
	}
	Lines.Add(FText::FromString(Item->Reference.Target()));
	return SNew(STableRow<FItem>, OwnerTable).Style(MDHarborStyle::Row()).Padding(FMargin(9.f, 7.f))
		.ToolTipText(FText::Join(INVTEXT("\n"), Lines))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
			[
				SNew(SMDHarborIcon).Icon(Glyph(*Item)).ColorAndOpacity(Ink(*Item)).Size(18.f)
			]
			+ SHorizontalBox::Slot().FillWidth(.70f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(TitleText).Font(MDHarborStyle::Font(11, true))
					.ColorAndOpacity(MDHarborStyle::Text).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)
				[
					SNew(STextBlock).Text(Subtitle).Font(MDHarborStyle::Font(10))
					.ColorAndOpacity(MDHarborStyle::Muted).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
			]
			+ SHorizontalBox::Slot().FillWidth(.30f).VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Badge(Kind(*Item), Ink(*Item))]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 2.f, 0.f, 0.f)
				[
					SNew(STextBlock).Text(Context).Font(MDHarborStyle::Font(9)).ColorAndOpacity(MDHarborStyle::Muted)
					.Visibility(Context.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible)
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Item->ParameterCount > 0 ? 8.f : 0.f, 0.f)
			[PinsButton]
		];
}

#undef LOCTEXT_NAMESPACE
