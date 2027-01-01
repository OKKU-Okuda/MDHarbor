/** @file Shared document creation form for blank pages, templates and Unreal references. */
#include "UI/Window/SMDHarborWindow.h"
#include "Misc/Paths.h"

#include "Framework/Application/SlateApplication.h"
#include "Integrations/References/MDHarborReflection.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborWindowAssets"

/** Keep the selected folder fixed while the author names a new blank document. */
FReply SMDHarborWindow::CreateNewSpec()
{
	ShowDocumentForm(GetSelectedFolderForCreation(), nullptr, {});
	return FReply::Handled();
}

/** Validate before leaving the current page and keep the form editable after a write failure. */
void SMDHarborWindow::ShowDocumentForm(const FString& Folder, TSharedPtr<const FMDHarborTemplate> Template, TArray<FString> Paths)
{
	if (!Service)
	{
		return;
	}
	FText Heading = Template ? NSLOCTEXT("SMDHarborWindow", "CreateSpecFromTemplateDialogTitle", "Create document from template")
		: NSLOCTEXT("SMDHarborWindow", "CreateSpecDialogTitle", "New document");
	FString ProposedName = Template && !Template->Title.IsEmpty()
		? Template->Title : NSLOCTEXT("MDHarbor", "NewDocument", "New document").ToString();
	if (!Paths.IsEmpty())
	{
		const TOptional<FMDHarborReference> First = FMDHarborReference::Parse(Paths[0]);
		if (!First)
		{
			return;
		}
		const FText Display = FMDHarborReflection::DescribeForDisplay(*First).Title();
		ProposedName = Service->IsValidDocumentName(Display.ToString(), nullptr) ? Display.ToString() : First->Label();
		const bool bReference = First->IsNative() || First->Kind != EMDHarborReferenceKind::Object;
		Heading = bReference
			? FText::Format(LOCTEXT("CreateWithReference", "Create document for {0}"), Display)
			: FText::Format(LOCTEXT("FromAssets", "Create document from selected assets ({0})"), FText::AsNumber(Paths.Num()));
	}

	TSharedRef<FString> Name = MakeShared<FString>(ProposedName.TrimStartAndEnd());
	TSharedRef<FText> Error = MakeShared<FText>();
	Service->IsValidDocumentName(*Name, &Error.Get());
	const TWeakPtr<SMDHarborWindow> Weak = SharedThis(this);
	const TSharedRef<TArray<FString>> Targets = MakeShared<TArray<FString>>(MoveTemp(Paths));
	const auto Create = [Weak, Targets, Template, Name, Error, Folder]()
	{
		TSharedPtr<SMDHarborWindow> Owner = Weak.Pin();
		if (!Owner || !Owner->Service || !Owner->Service->IsValidDocumentName(*Name, &Error.Get()) || !Owner->CanChangeSheet())
		{
			return;
		}
		FMDHarborSpec Created;
		const bool bCreated = Template
			? Owner->Service->CreateSpecFromTemplate(Folder, *Name, *Template, Created)
			: Owner->Service->CreateSpec(Folder, *Name, Created, *Targets);
		if (!bCreated)
		{
			*Error = LOCTEXT("CreateFailed", "Cannot create the document. Check the name and save location.");
			return;
		}
		FSlateApplication::Get().DismissAllMenus();
		// CanChangeSheet already flushed the draft and confirmed any metadata discard.
		const bool bWasEditing = Owner->bIsEditing;
		Owner->bIsEditing = false;
		Owner->RefreshSpecList();
		if (!Owner->NavigateToPage({Created.Id, FString()}))
		{
			Owner->bIsEditing = bWasEditing;
			return;
		}
		if (!Targets->IsEmpty() && !Owner->bSheetLoadFailed)
		{
			Owner->EnterEditMode();
		}
	};
	TSharedPtr<SEditableTextBox> Input;
	const FString Library = FPaths::GetCleanFilename(Service->GetRootDir());
	const FText Location = FText::FromString(Folder.IsEmpty() ? Library : Library / Folder);
	TSharedRef<SVerticalBox> Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Text(Heading).ToolTipText(Heading)
			.Font(MDHarborStyle::Font(12, true)).ColorAndOpacity(MDHarborStyle::Text).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)
		[
			SNew(STextBlock).Text(Location)
			.ToolTipText(Location)
			.OverflowPolicy(ETextOverflowPolicy::Ellipsis).ColorAndOpacity(MDHarborStyle::Muted).Font(MDHarborStyle::Font(9))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SAssignNew(Input, SMDHarborEntry).Style(MDHarborStyle::Field()).Font(MDHarborStyle::Font(11))
			.Text(FText::FromString(*Name)).SelectAllTextWhenFocused(true)
			.HintText(LOCTEXT("SpecName", "Document name"))
			.OnTextChanged_Lambda([Name, Error, Weak](const FText& Text)
			{
				*Name = Text.ToString().TrimStartAndEnd();
				*Error = FText();
				if (TSharedPtr<SMDHarborWindow> Owner = Weak.Pin(); Owner && Owner->Service)
				{
					Owner->Service->IsValidDocumentName(*Name, &Error.Get());
				}
			})
			.OnTextCommitted_Lambda([Create](const FText&, ETextCommit::Type Type)
			{
				if (Type == ETextCommit::OnEnter)
				{
					Create();
				}
			})
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 4.f)
		[
			SNew(STextBlock).Text_Lambda([Error]() { return *Error; }).AutoWrapText(true)
			.ColorAndOpacity(MDHarborStyle::Danger).Font(MDHarborStyle::Font(10))
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)
			[
				SNew(SMDHarborButton).Text(LOCTEXT("CancelPicker", "Cancel"))
				.OnClicked_Lambda([]() { FSlateApplication::Get().DismissAllMenus(); return FReply::Handled(); })
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SMDHarborButton).Icon(EMDHarborIcon::Plus).Tone(EMDHarborTone::Primary)
				.ContentPadding(FMargin(13.f, 7.f)).Text(LOCTEXT("Create", "Create"))
				.IsEnabled_Lambda([Name, Error]() { return !Name->IsEmpty() && Error->IsEmpty(); })
				.OnClicked_Lambda([Create]() { Create(); return FReply::Handled(); })
			]
		];
	ShowPicker(Content, FVector2D(480.f, 214.f), Input);
}

#undef LOCTEXT_NAMESPACE
