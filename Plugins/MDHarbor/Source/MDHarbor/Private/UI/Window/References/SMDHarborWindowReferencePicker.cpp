/** @file Present the reflected reference picker over the current document. */
#include "UI/Window/SMDHarborWindow.h"

#include "Integrations/MDHarborAssetLinks.h"
#include "Integrations/References/MDHarborReference.h"
#include "UI/Window/References/SMDHarborReferencePicker.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

/** Share the same picker across slash commands, the source editor and the asset menu. */
void SMDHarborWindow::ChooseReference(const FString& Mode, FMDHarborReferencePicked Picked)
{
	if (!Service || !Picked.IsBound())
	{
		return;
	}
	const TSharedRef<SMDHarborReferencePicker> Picker = SNew(SMDHarborReferencePicker).Mode(Mode).OnPicked(Picked);
	ShowPicker(Picker, FVector2D(684.f, 534.f), Picker->InitialFocus());
}

/** Preserve the reading view on cancellation and reject a picker opened for a different page. */
FReply SMDHarborWindow::PickAndInsertReference()
{
	if (!bHasCurrentSpec || bSheetLoadFailed || !SheetEditor)
	{
		return FReply::Handled();
	}
	if (bIsEditing)
	{
		return SheetEditor->PickReference(TEXT("reference"));
	}

	const int32 Offset = SheetEditor->GetViewOffset();
	ChooseReference(TEXT("reference"), FMDHarborReferencePicked::CreateSPLambda(this,
		[this, Spec = CurrentSpec.Id, Sheet = CurrentSheetId, Offset](const FString& Markdown)
	{
		if (!bHasCurrentSpec || bSheetLoadFailed || bIsEditing || CurrentSpec.Id != Spec || CurrentSheetId != Sheet)
		{
			return;
		}
		EnterEditMode(Offset);
		if (bIsEditing && SheetEditor && !bSheetLoadFailed && !CheckForExternalChanges())
		{
			SheetEditor->InsertMarkdown(Markdown);
		}
	}));
	return FReply::Handled();
}


/** Reuse the selector before any document is open, capturing the original creation folder. */
FReply SMDHarborWindow::PickLibraryReference(bool bCreateDocument)
{
	ChooseReference(TEXT("library"), FMDHarborReferencePicked::CreateSPLambda(this,
		[this, bCreateDocument, Folder = GetSelectedFolderForCreation()](const FString& Markdown)
	{
		const TArray<FMDHarborAssetReference> Links = FMDHarborAssetLinks::Parse(Markdown);
		if (Links.Num() != 1)
		{
			return;
		}
		const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Links[0].Target);
		if (!Reference)
		{
			return;
		}
		if (bCreateDocument)
		{
			CreateSpecForTargets({Reference->Target()}, Folder);
		}
		else
		{
			ShowReferenceUsages(*Reference);
		}
	}));
	return FReply::Handled();
}

/** Keep the current page untouched until the user chooses a member and then a destination. */
void SMDHarborWindow::ChooseMemberDestination(const FString& OwnerPath)
{
	const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(OwnerPath);
	if (!Service || !Reference || Reference->Kind != EMDHarborReferenceKind::Object)
	{
		return;
	}
	const TSharedRef<SMDHarborReferencePicker> Picker = SNew(SMDHarborReferencePicker).Mode(TEXT("library")).InitialOwner(Reference->Path)
		.OnPicked(FMDHarborReferencePicked::CreateSPLambda(this, [this, Expected = Reference->Path](const FString& Markdown)
		{
			const TArray<FMDHarborAssetReference> Links = FMDHarborAssetLinks::Parse(Markdown);
			if (Links.Num() != 1 || Links[0].Path != Expected)
			{
				return;
			}
			const TOptional<FMDHarborReference> Member = FMDHarborReference::Parse(Links[0].Target);
			if (Member && Member->Kind != EMDHarborReferenceKind::Object)
			{
				ChooseTargetDestination({Member->Target()});
			}
		}));
	ShowPicker(Picker, FVector2D(684.f, 534.f), Picker->InitialFocus());
}
