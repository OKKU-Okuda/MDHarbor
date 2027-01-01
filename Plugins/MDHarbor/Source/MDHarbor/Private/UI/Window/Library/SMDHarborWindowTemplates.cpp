/** @file Reusable sheet and document templates in the library and inspector. */
#include "UI/Window/SMDHarborWindow.h"

#include "Misc/MessageDialog.h"
#include "Storage/Sheets/MDHarborSheetLanguage.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Input/SEditableTextBox.h"

#define LOCTEXT_NAMESPACE "SMDHarborWindow"

namespace MDHarborWindowTemplatesPrivate
{
	/** Disambiguate adjacent identical titles and share each immutable snapshot with its command. */
	static void AddTemplates(FMDHarborMenu& Menu, TArray<FMDHarborTemplate>& Templates,
		TFunctionRef<FUIAction(TSharedRef<const FMDHarborTemplate>)> MakeAction)
	{
		if (Templates.IsEmpty())
		{
			return;
		}
		Menu.AddSection(LOCTEXT("TemplateHelpTitle", "Templates"));
		bool bSameAsPrevious = false;
		for (int32 Index = 0; Index < Templates.Num(); ++Index)
		{
			const TSharedRef<FMDHarborTemplate> Item = MakeShared<FMDHarborTemplate>(MoveTemp(Templates[Index]));
			const bool bSameAsNext = Templates.IsValidIndex(Index + 1) && Item->Title == Templates[Index + 1].Title;
			FString Label = Item->Title.IsEmpty() ? Item->Id : Item->Title;
			if ((bSameAsPrevious || bSameAsNext) && !Item->Title.IsEmpty())
			{
				Label += TEXT("   ·   ") + Item->Id;
			}
			Menu.Add(EMDHarborIcon::Template, FText::FromString(Label), FText::FromString(Item->Description), MakeAction(Item));
			bSameAsPrevious = bSameAsNext;
		}
	}
}

/** Offer blank documents, folders and stored templates in a single creation menu. */
TSharedRef<SWidget> SMDHarborWindow::BuildSpecTemplateMenu()
{
	FMDHarborMenu Menu;
	Menu.Add(EMDHarborIcon::Document, LOCTEXT("CreateBlankSpec", "Blank document"),
		LOCTEXT("CreateBlankSpecTooltip", "Create a document with a single sheet."),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { CreateNewSpec(); })));
	Menu.Add(EMDHarborIcon::Type, NSLOCTEXT("MDHarborWindowAssets", "CreateFromReference", "Create from Unreal reference…"),
		NSLOCTEXT("MDHarborWindowAssets", "CreateFromReferenceHint", "Start a document with a link to a class, property or function."),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { PickLibraryReference(true); })));
	Menu.Add(EMDHarborIcon::FolderPlus, LOCTEXT("NewFolder", "New folder"), FText(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { CreateNewFolder(); })));

	TArray<FMDHarborTemplate> Templates;
	if (Service)
	{
		Service->LoadSpecTemplates(Templates);
	}
	MDHarborWindowTemplatesPrivate::AddTemplates(Menu, Templates, [this](TSharedRef<const FMDHarborTemplate> Template)
	{
		return FUIAction(FExecuteAction::CreateSPLambda(this, [this, Template]()
		{
			ShowDocumentForm(GetSelectedFolderForCreation(), Template, {});
		}));
	});
	if (bHasCurrentSpec && !bSheetLoadFailed)
	{
		Menu.AddSeparator();
		Menu.Add(EMDHarborIcon::Save, LOCTEXT("SaveSpecTemplateButton", "Save document as template"),
			LOCTEXT("SaveSpecTemplateTooltip", "Save the entire document as a template."),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { SaveCurrentSpecAsTemplate(); }),
				FCanExecuteAction::CreateSPLambda(this, [this, SpecId = CurrentSpec.Id]()
				{
					return bHasCurrentSpec && CurrentSpec.Id == SpecId && !bSheetLoadFailed;
				})));
	}
	return Menu.MakeWidget();
}

/** Keep template actions scoped to the document that opened the menu. */
TSharedRef<SWidget> SMDHarborWindow::BuildSheetTemplateMenu()
{
	FMDHarborMenu Menu;
	const FCanExecuteAction Enabled = FCanExecuteAction::CreateSPLambda(this, [this, SpecId = CurrentSpec.Id]()
	{
		return bIsEditing && CurrentSpec.Id == SpecId && !bSheetLoadFailed;
	});
	Menu.Add(EMDHarborIcon::Plus, LOCTEXT("CreateBlankSheet", "Blank sheet"),
		LOCTEXT("CreateBlankSheetTooltip", "Add a new sheet."),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { AddSheet(); }), Enabled));
	const FText Pair = LOCTEXT("CreateLanguagePair", "Japanese and English sheets");
	Menu.Add(EMDHarborIcon::Plus, Pair,
		LOCTEXT("CreateLanguagePairHint", "Create two blank sheets with a shared filename stem and separate drafts."),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this, Pair, SpecId = CurrentSpec.Id]()
	{
		const FString Topic = PromptForText(Pair, NSLOCTEXT("MDHarborWindowSheets", "Name", "Sheet name"),
			NSLOCTEXT("MDHarbor", "NewSheet", "New sheet").ToString());
		if (Topic.IsEmpty() || !Service || !bHasCurrentSpec || !bIsEditing || bSheetLoadFailed
			|| CurrentSpec.Id != SpecId || !CanChangeSheet())
		{
			return;
		}
		FMDHarborSheet English, Japanese;
		if (!Service->AddLanguagePair(SpecId, Topic, English, Japanese))
		{
			FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("SheetNotCreated", "Could not add the sheet. Check write permissions and look for files or drafts with the same name."));
			return;
		}
		const FString& Id = MDHarborSheetLanguage::EditorLanguage() == MDHarborSheetLanguage::ELanguage::Japanese
			? Japanese.Id : English.Id;
		LoadSheet(Id);
		if (CurrentSheetId != Id || bSheetLoadFailed)
		{
			FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("SheetNotOpened", "The sheet was added but could not be opened. Reload the document."));
		}
	}), Enabled));

	TArray<FMDHarborTemplate> Templates;
	if (Service)
	{
		Service->LoadSheetTemplates(Templates);
	}
	MDHarborWindowTemplatesPrivate::AddTemplates(Menu, Templates, [this, Enabled](TSharedRef<const FMDHarborTemplate> Template)
	{
		return FUIAction(FExecuteAction::CreateSPLambda(this, [this, Template]() { AddSheet(&Template.Get()); }), Enabled);
	});
	Menu.AddSeparator();
	Menu.Add(EMDHarborIcon::Save, LOCTEXT("SaveSheetTemplateButton", "Save sheet as template"),
		LOCTEXT("SaveSheetTemplateTooltip", "Save only the current sheet as a template."),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { SaveCurrentSheetAsTemplate(); }), Enabled));
	return Menu.MakeWidget();
}

/** Use the live text of the current sheet when building a reusable document template. */
FReply SMDHarborWindow::SaveCurrentSpecAsTemplate() const
{
	if (!bHasCurrentSpec || bSheetLoadFailed || !Service.IsValid())
	{
		return FReply::Handled();
	}

	const FString TemplateTitle = PromptForText(
		LOCTEXT("SaveSpecTemplateDialogTitle", "Create document template"),
		LOCTEXT("SaveTemplateNameLabel", "Template name"),
		CurrentSpec.Title);
	if (TemplateTitle.IsEmpty())
	{
		return FReply::Handled();
	}

	FMDHarborTemplate Template;
	Template.Title = TemplateTitle;
	Template.Description = FText::Format(NSLOCTEXT("MDHarbor", "CreatedFrom", "Created from {0}"), FText::FromString(CurrentSpec.Title)).ToString();
	Template.Status = bIsEditing && SelectedStatusOption ? *SelectedStatusOption : CurrentSpec.Status;
	Template.Tags = bIsEditing && TagsTextBox ? ParseTagsText() : CurrentSpec.Tags;
	Template.Sheets.Reserve(CurrentSpec.Sheets.Num());
	for (const FMDHarborSheet& Sheet : CurrentSpec.Sheets)
	{
		FString Body;
		if (Sheet.Id == CurrentSheetId)
		{
			Body = SheetEditor.IsValid() ? SheetEditor->GetMarkdownText() : CurrentSheetMarkdown;
		}
		else if (!Service->LoadSheetText(CurrentSpec.Id, Sheet, Body))
		{
			// A partial template would silently turn unreadable sheets into blank pages.
			FMessageDialog::Open(EAppMsgType::Ok, FText::Format(
				LOCTEXT("TemplateReadFailed", "Could not read sheet “{0}”. The template was not saved."), FText::FromString(Sheet.Title)));
			return FReply::Handled();
		}

		FMDHarborTemplateSheet TemplateSheet;
		TemplateSheet.Title = Sheet.Title;
		TemplateSheet.Body = MoveTemp(Body);
		Template.Sheets.Add(MoveTemp(TemplateSheet));
	}

	FString TemplatePath;
	if (!Service->SaveSpecTemplate(Template, TemplatePath))
	{
		FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("SaveSpecTemplateFailed", "Could not save the document template."));
		return FReply::Handled();
	}

	FMessageDialog::Open(EAppMsgType::Ok, FText::Format(
		LOCTEXT("SaveSpecTemplateSucceeded", "Document template saved.\n{0}"),
		FText::FromString(TemplatePath)));
	return FReply::Handled();
}

/** Store the active sheet as a named template. */
FReply SMDHarborWindow::SaveCurrentSheetAsTemplate() const
{
	if (!bHasCurrentSpec || bSheetLoadFailed || !Service.IsValid() || CurrentSheetId.IsEmpty())
	{
		return FReply::Handled();
	}

	const FMDHarborSheet* CurrentSheet = FindSheetById(CurrentSheetId);
	const FString DefaultName = CurrentSheet != nullptr ? CurrentSheet->Title : CurrentSheetId;
	const FString TemplateTitle = PromptForText(
		LOCTEXT("SaveSheetTemplateDialogTitle", "Create sheet template"),
		LOCTEXT("SaveTemplateNameLabel", "Template name"),
		DefaultName);
	if (TemplateTitle.IsEmpty())
	{
		return FReply::Handled();
	}

	FMDHarborTemplate Template;
	Template.Title = TemplateTitle;
	Template.Description = FText::Format(NSLOCTEXT("MDHarbor", "CreatedFrom", "Created from {0}"), FText::FromString(DefaultName)).ToString();
	Template.Status = bIsEditing && SelectedStatusOption ? *SelectedStatusOption : CurrentSpec.Status;

	FMDHarborTemplateSheet TemplateSheet;
	TemplateSheet.Title = TemplateTitle;
	TemplateSheet.Body = SheetEditor.IsValid() ? SheetEditor->GetMarkdownText() : CurrentSheetMarkdown;
	Template.Sheets.Add(MoveTemp(TemplateSheet));

	FString TemplatePath;
	if (!Service->SaveSheetTemplate(Template, TemplatePath))
	{
		FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("SaveSheetTemplateFailed", "Could not save the sheet template."));
		return FReply::Handled();
	}

	FMessageDialog::Open(EAppMsgType::Ok, FText::Format(
		LOCTEXT("SaveSheetTemplateSucceeded", "Sheet template saved.\n{0}"),
		FText::FromString(TemplatePath)));
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
