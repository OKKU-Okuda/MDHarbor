/** @file Read-only link details and explicit navigation to a native declaration or asset editor. */
#include "UI/Window/SMDHarborWindow.h"

#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "Engine/Blueprint.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Integrations/MDHarborAssetLinks.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "SourceCodeNavigation.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Preview/SMDHarborQuickPreview.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Window/Assets/MDHarborAssetActions.h"
#include "UI/Window/References/MDHarborReferenceNavigation.h"
#include "UI/Window/References/MDHarborReferenceView.h"
#include "UI/Window/References/SMDHarborReferencePicker.h"
#include "UObject/UnrealType.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborReferences"

namespace MDHarborReferenceView
{
	/** Prefer the declaration, including inherited members, over the owner used by a link. */
	static FString NativeOwner(const FMDHarborReferenceInfo& Info)
	{
		if (Info.Reference.Kind != EMDHarborReferenceKind::Object && Info.DeclaringClass.StartsWith(TEXT("/Script/")))
		{
			return Info.DeclaringClass;
		}
		return Info.Reference.IsNative() ? Info.Reference.Path : FString();
	}

	/** Navigate only on a direct button click. Resolving a reference never launches an IDE. */
	static bool NavigateToDefinition(const FMDHarborReferenceInfo& Info)
	{
		const FString Path = NativeOwner(Info);
		if (Path.IsEmpty())
		{
			return false;
		}
		const UStruct* OwnerType = Cast<UStruct>(FSoftObjectPath(Path).ResolveObject());
		if (!OwnerType)
		{
			return false;
		}
		if (Info.Reference.Kind == EMDHarborReferenceKind::Property)
		{
			const FProperty* Property = FindFProperty<FProperty>(OwnerType, FName(*Info.Reference.Member));
			if (Property && FSourceCodeNavigation::CanNavigateToProperty(Property)
				&& FSourceCodeNavigation::NavigateToProperty(Property))
			{
				return true;
			}
		}
		if (const UClass* Class = Cast<UClass>(OwnerType))
		{
			if (Info.Reference.IsFunctionMember())
			{
				const UFunction* Function = Class->FindFunctionByName(FName(*Info.Reference.Member));
				if (Function && FSourceCodeNavigation::CanNavigateToFunction(Function)
					&& FSourceCodeNavigation::NavigateToFunction(Function))
				{
					return true;
				}
			}
			return FSourceCodeNavigation::CanNavigateToClass(Class) && FSourceCodeNavigation::NavigateToClass(Class);
		}
		const UScriptStruct* Struct = Cast<UScriptStruct>(OwnerType);
		return Struct && FSourceCodeNavigation::CanNavigateToStruct(Struct) && FSourceCodeNavigation::NavigateToStruct(Struct);
	}

	/** Reveal a matching function graph without invoking the function or reading object values. */
	static bool ShowBlueprintGraph(const FMDHarborReferenceInfo& Info)
	{
		if (Info.OwnerType != TEXT("Blueprint") || !Info.Reference.IsFunctionMember() || Info.bInherited)
		{
			return false;
		}
		const FAssetData Data = MDHarborWindowAssets::Lookup(Info.Reference.Path);
		const UBlueprint* Blueprint = Data.IsValid() ? Cast<UBlueprint>(Data.GetAsset()) : nullptr;
		if (!Blueprint || Blueprint->bBeingCompiled || Blueprint->Status == BS_Error || !IsValid(Blueprint->GeneratedClass.Get())
			|| Blueprint->GeneratedClass->GetPathName() != Info.DeclaringClass)
		{
			return false;
		}
		TArray<UEdGraph*> Graphs;
		Blueprint->GetAllGraphs(Graphs);
		for (const UEdGraph* Graph : Graphs)
		{
			if (Graph && Graph->GetName() == Info.Reference.Member)
			{
				if (Info.Reference.Kind == EMDHarborReferenceKind::Parameter)
				{
					// The call's inputs are output pins on the entry node. Results consume output arguments.
					const bool bInput = Info.Direction == EMDHarborParameterDirection::Input;
					const FName Name(*Info.Reference.Parameter, FNAME_Find);
					for (const UEdGraphNode* Node : Graph->Nodes)
					{
						if (!IsValid(Node) || !(bInput ? Node->IsA<UK2Node_FunctionEntry>() : Node->IsA<UK2Node_FunctionResult>()))
						{
							continue;
						}
						const UEdGraphPin* Pin = Node->FindPin(Name, bInput ? EGPD_Output : EGPD_Input);
						if (!Pin || Pin->bHidden || Pin->bOrphanedPin)
						{
							continue;
						}
						FKismetEditorUtilities::BringKismetToFocusAttentionOnObject(Node);
						return true;
					}
				}
				FKismetEditorUtilities::BringKismetToFocusAttentionOnObject(Graph);
				return true;
			}
		}
		return false;
	}

	/** Wrap long signatures, categories and package paths without truncating their contents. */
	static void AddField(const TSharedRef<SVerticalBox>& Fields, const FText& Label, const FText& Value, bool bCode = false)
	{
		if (Value.IsEmpty())
		{
			return;
		}
		Fields->AddSlot().AutoHeight().Padding(2.f, 6.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(Label).Font(MDHarborStyle::Font(9)).ColorAndOpacity(MDHarborStyle::Muted)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)
			[
				SNew(STextBlock).Text(Value).AutoWrapText(true).WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping)
				.Font(bCode ? FCoreStyle::GetDefaultFontStyle(TEXT("Mono"), 10) : MDHarborStyle::Font())
				.ColorAndOpacity(bCode ? MDHarborStyle::Accent : MDHarborStyle::Text)
			]
		];
	}
}

/** Display a snapshot of a reflected destination, retaining the link text even when resolution fails. */
void SMDHarborWindow::ShowReferenceDetails(const FMDHarborReference& Requested, TSharedPtr<SMDHarborQuickPreview> Reader)
{
	using namespace MDHarborReferenceView;
	FMDHarborReferenceInfo Info;
	FText Error;
	TArray<FMDHarborReferenceInfo> Pins;
	const bool bFound = FMDHarborReflection::Resolve(Requested, Info, Error, &Pins);
	if (!bFound)
	{
		Info.Reference = Requested;
		if (Error.IsEmpty())
		{
			Error = LOCTEXT("Unknown", "Reference unavailable");
		}
	}

	const TSharedRef<SVerticalBox> Fields = SNew(SVerticalBox);
	const TWeakPtr<SMDHarborWindow> Weak = SharedThis(this);
	const TWeakPtr<SMDHarborQuickPreview> WeakReader = Reader;
	// Navigation between metadata pages never starts editing or executes a reflected action.
	const auto Related = [Weak, WeakReader, Fields](FMDHarborReference Target, const FText& Label, EMDHarborIcon Icon)
	{
		Fields->AddSlot().AutoHeight().Padding(0.f, 2.f)
		[
			SNew(SMDHarborButton).HAlign(HAlign_Left).Icon(Icon).Text(Label)
			.ToolTipText(FText::FromString(Target.Markdown()))
			.OnClicked_Lambda([Weak, WeakReader, Target]()
			{
				const TSharedPtr<SMDHarborWindow> Window = Weak.Pin();
				const TSharedPtr<SMDHarborQuickPreview> Source = WeakReader.Pin();
				const FMDHarborReference Destination = Target;
				FSlateApplication::Get().DismissAllMenus();
				if (Window)
				{
					Window->ShowReferenceDetails(Destination, Source);
				}
				return FReply::Handled();
			})
		];
	};
	const FMDHarborReference& Reference = Info.Reference;
	const bool bMember = Reference.Kind != EMDHarborReferenceKind::Object;
	const FText Name = Info.Title();
	if (!bFound)
	{
		Fields->AddSlot().AutoHeight().Padding(0.f, 8.f)
		[
			SNew(STextBlock).Text(Error).AutoWrapText(true).Font(MDHarborStyle::Font())
			.ColorAndOpacity(MDHarborStyle::Danger)
		];
	}
	else
	{
		Fields->AddSlot().AutoHeight().Padding(0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Badge(Kind(Info), Ink(Info))]
			+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f, 0.f, 0.f)
			[
				SNew(SBox).Visibility(bMember ? EVisibility::Visible : EVisibility::Collapsed)
				[Badge(OwnerKind(Info.OwnerType), MDHarborStyle::Muted)]
			]
		];
		const bool bPin = Reference.Kind == EMDHarborReferenceKind::Parameter;
		AddField(Fields, LOCTEXT("CodeName", "Internal name"), FText::FromString(bPin ? Reference.Parameter : Reference.Member), true);
		AddField(Fields, Reference.Kind == EMDHarborReferenceKind::Function ? LOCTEXT("Signature", "Signature") : LOCTEXT("Type", "Type"),
			FText::FromString(Info.Signature), true);
		if (!Pins.IsEmpty())
		{
			Fields->AddSlot().AutoHeight().Padding(2.f, 7.f, 0.f, 2.f)
			[
				SNew(STextBlock).Text(LOCTEXT("Parameters", "Parameters")).Font(MDHarborStyle::Font(9))
				.ColorAndOpacity(MDHarborStyle::Muted)
			];
			for (const FMDHarborReferenceInfo& Pin : Pins)
			{
				Related(Pin.Reference, FText::Join(INVTEXT("  ·  "), TArray<FText>{
					Kind(Pin), Pin.Title(), FText::FromString(Pin.Signature)}), Glyph(Pin));
			}
		}
		AddField(Fields, LOCTEXT("Category", "Category"), FText::FromString(Info.Category));
		AddField(Fields, LOCTEXT("Exposure", "Exposure"), Exposure(Info));
	}
	if (Reference.Kind == EMDHarborReferenceKind::Parameter)
	{
		const FMDHarborReference Function = Reference.FunctionReference();
		Related(Function, FMDHarborReflection::DescribeForDisplay(Function).Title(), EMDHarborIcon::Function);
	}
	if (bMember)
	{
		FMDHarborReference Owner;
		Owner.Path = Reference.Path;
		Related(Owner, FMDHarborReflection::DescribeForDisplay(Owner).Title(), Owner.IsNative() ? EMDHarborIcon::Type : EMDHarborIcon::Asset);
	}
	else
	{
		AddField(Fields, LOCTEXT("Owner", "Owner"), FText::FromString(Reference.Path));
	}
	if (bMember && Info.DeclaringClass != Reference.Path)
	{
		AddField(Fields, LOCTEXT("DeclaredIn", "Declared in"), FText::FromString(Info.DeclaringClass));
	}
	AddField(Fields, LOCTEXT("Destination", "Link target"), FText::FromString(Reference.Target()), true);

	const TSharedRef<SWrapBox> Actions = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.f, 5.f));
	if (bFound && !bMember && Info.OwnerType != TEXT("Asset"))
	{
		Actions->AddSlot()
		[
			SNew(SMDHarborButton).Icon(EMDHarborIcon::Search).Text(LOCTEXT("BrowseMembers", "Browse members"))
			.OnClicked_Lambda([Weak, WeakReader, Path = Reference.Path]()
			{
				const TSharedPtr<SMDHarborWindow> Window = Weak.Pin();
				if (!Window)
				{
					return FReply::Handled();
				}
				const TSharedPtr<SMDHarborQuickPreview> Source = WeakReader.Pin();
				const TSharedRef<SMDHarborReferencePicker> Picker = SNew(SMDHarborReferencePicker).Mode(TEXT("library")).InitialOwner(Path)
					.OnPicked(FMDHarborReferencePicked::CreateLambda([Weak, WeakReader, Path](const FString& Markdown)
					{
						const TSharedPtr<SMDHarborWindow> OwnerWindow = Weak.Pin();
						const TArray<FMDHarborAssetReference> Links = FMDHarborAssetLinks::Parse(Markdown);
						if (!OwnerWindow || Links.Num() != 1 || Links[0].Path != Path)
						{
							return;
						}
						if (const TOptional<FMDHarborReference> Member = FMDHarborReference::Parse(Links[0].Target))
						{
							OwnerWindow->ShowReferenceDetails(*Member, WeakReader.Pin());
						}
					}));
				FSlateApplication::Get().DismissAllMenus();
				Window->ShowPicker(Picker, FVector2D(684.f, 534.f), Picker->InitialFocus(), Source);
				return FReply::Handled();
			})
		];
	}
	if (!Reference.IsNative())
	{
		const bool bOwnerFound = bFound || MDHarborWindowAssets::Lookup(Reference.Path).IsValid();
		Actions->AddSlot()
		[
			SNew(SMDHarborButton).Icon(EMDHarborIcon::Asset).Text(LOCTEXT("OpenAsset", "Open asset"))
			.Tone(EMDHarborTone::Primary).IsEnabled(bOwnerFound)
			.OnClicked_Lambda([Weak, Info]()
			{
				const TSharedPtr<SMDHarborWindow> Window = Weak.Pin();
				const FMDHarborReferenceInfo Destination = Info;
				FSlateApplication::Get().DismissAllMenus();
				if (Window && !ShowBlueprintGraph(Destination))
				{
					Window->OpenAsset(Destination.Reference.Path);
					MDHarborReferenceNavigation::SelectOpenBlueprintVariable(Destination);
				}
				return FReply::Handled();
			})
		];
		Actions->AddSlot()
		[
			SNew(SMDHarborButton).Icon(EMDHarborIcon::Folder).Text(LOCTEXT("Locate", "Locate"))
			.IsEnabled(bOwnerFound).OnClicked_Lambda([Weak, Path = Reference.Path]()
			{
				const TSharedPtr<SMDHarborWindow> Window = Weak.Pin();
				const FString Destination = Path;
				FSlateApplication::Get().DismissAllMenus();
				if (Window)
				{
					Window->BrowseAsset(Destination);
				}
				return FReply::Handled();
			})
		];
	}
	if (bFound && !NativeOwner(Info).IsEmpty())
	{
		Actions->AddSlot()
		[
			SNew(SMDHarborButton).Icon(EMDHarborIcon::Code).Text(LOCTEXT("GoToSource", "Open C++ definition"))
			.Tone(Reference.IsNative() ? EMDHarborTone::Primary : EMDHarborTone::Neutral)
			.OnClicked_Lambda([Info]()
			{
				const FMDHarborReferenceInfo Destination = Info;
				FSlateApplication::Get().DismissAllMenus();
				if (!NavigateToDefinition(Destination))
				{
					FNotificationInfo Notice(LOCTEXT("SourceUnavailable", "Source navigation is unavailable for this type."));
					Notice.ExpireDuration = 4.f;
					FSlateNotificationManager::Get().AddNotification(Notice);
				}
				return FReply::Handled();
			})
		];
	}
	Actions->AddSlot()
	[
		SNew(SMDHarborButton).Icon(EMDHarborIcon::Find).Text(LOCTEXT("FindUsages", "Find references"))
		.OnClicked_Lambda([Weak, WeakReader, Reference]()
		{
			const TSharedPtr<SMDHarborWindow> Window = Weak.Pin();
			const TSharedPtr<SMDHarborQuickPreview> Source = WeakReader.Pin();
			const FMDHarborReference Target = Reference;
			FSlateApplication::Get().DismissAllMenus();
			if (Window)
			{
				Window->ShowReferenceUsages(Target, Source);
			}
			return FReply::Handled();
		})
	];
	const TSharedRef<bool> Copied = MakeShared<bool>(false);
	Actions->AddSlot()
	[
		SNew(SMDHarborButton).Icon(EMDHarborIcon::Copy)
		.Text_Lambda([Copied]() { return *Copied ? LOCTEXT("Copied", "Copied") : LOCTEXT("Copy", "Copy link"); })
		.OnClicked_Lambda([Copied, Markdown = Reference.Markdown()]()
		{
			FPlatformApplicationMisc::ClipboardCopy(*Markdown);
			*Copied = true;
			return FReply::Handled();
		})
	];

	const TSharedRef<SVerticalBox> Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 9.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(LOCTEXT("Details", "Reference details")).Font(MDHarborStyle::Font(9))
					.ColorAndOpacity(MDHarborStyle::Muted)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(Name).ToolTipText(Name).Font(MDHarborStyle::Font(14, true))
					.ColorAndOpacity(MDHarborStyle::Text).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)
			[
				SNew(SMDHarborButton).Icon(EMDHarborIcon::Close).ToolTipText(LOCTEXT("Close", "Close"))
				.OnClicked_Lambda([]() { FSlateApplication::Get().DismissAllMenus(); return FReply::Handled(); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[MDHarborStyle::Rule()]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SScrollBox) + SScrollBox::Slot().Padding(0.f, 5.f, 8.f, 5.f)[Fields]
		]
		+ SVerticalBox::Slot().AutoHeight()[MDHarborStyle::Rule()]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)[Actions];
	ShowPicker(Content, FVector2D(600.f, !Pins.IsEmpty() ? 566.f : bMember ? 478.f : 348.f), nullptr, Reader);
}

#undef LOCTEXT_NAMESPACE
