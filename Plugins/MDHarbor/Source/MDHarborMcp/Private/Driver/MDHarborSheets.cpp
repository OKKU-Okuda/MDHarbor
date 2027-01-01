/** @file MDHarborSheets.cpp
 * Exercise in-place sheet naming, publication, draft recovery and navigation on a private fixture.
 */
#include "Driver/MDHarborInteraction.h"

#include "Library/MDHarborLocalLinks.h"
#include "Storage/MDHarborService.h"
#include "Toolset/MDHarborMcpContext.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Input/SEditableTextBox.h"

/** Allow a reviewed scratch import to be edited with the same Slate widgets as the built-in fixtures. */
bool FMDHarborInteraction::OpenFixtureSheet(const FMDHarborAction& Action, FString& Error)
{
	Error = TEXT("Enter preview before opening a sheet from this verification session.");
	if (Window->IsEditingDocument(FString()))
	{
		return false;
	}
	const TSharedPtr<FMDHarborService> Service = GetService();
	FMDHarborSpec Spec;
	Error = TEXT("Unknown or oversized verification document. Use at most 12 sheets of 65536 characters each.");
	if (!Service || !MDHarborMcp::LoadDocument(*Service, Action.Target, Spec) || Spec.Sheets.Num() > 12
		|| !Spec.Sheets.ContainsByPredicate([&](const FMDHarborSheet& Sheet)
		{
			return Action.Text.Equals(Sheet.Id, ESearchCase::CaseSensitive);
		}))
	{
		return false;
	}

	// The sheet strip can navigate to any sibling. Validate every reachable body before switching windows.
	for (const FMDHarborSheet& Sheet : Spec.Sheets)
	{
		FString Body, Reason;
		if (!Service->LoadSheetText(Spec.Id, Sheet, Body) || Body.Len() > 65536)
		{
			return false;
		}
		if (!MDHarborMcpLibrary::CheckLocalLinks(Body, Reason))
		{
			Error = Reason;
			return false;
		}
	}
	if (!Window->OpenPublishedPage(Spec.Id, Action.Text))
	{
		Error = TEXT("Could not open that sheet in the verification editor.");
		return false;
	}
	ConstrainCallbacks();
	return true;
}

/** Commit and reload via the same handlers as the save button and sheet strip. */
bool FMDHarborInteraction::Sheet(const FMDHarborAction& Action, FString& Error)
{
	const FString Op = Action.Op.ToLower();
	Error = TEXT("Sheet action unavailable in the current state.");
	if (Op == TEXT("edit"))
	{
		Window->EnterEditMode();
		Window->SheetEditor->Switch(SMDHarborWorkspace::EMode::Blocks);
		return Window->bIsEditing;
	}
	if (Window->HasMetadataChanges())
	{
		Error = TEXT("Finish document metadata edits before leaving this fixture sheet.");
		return false;
	}
	// Normal sheet transitions report a failed draft write in a modal dialog.
	// Preflight the same write silently so the driver can return a diagnostic instead.
	const auto PersistDraft = [this, &Error]()
	{
		if (Window->FlushDraft(false))
		{
			return true;
		}
		Error = TEXT("Could not persist the fixture draft. Check the workspace permissions and free disk space.");
		return false;
	};
	if (Op == TEXT("sheet"))
	{
		if (!Window->CurrentSpec.Sheets.IsValidIndex(Action.Index) || !PersistDraft())
		{
			return false;
		}
		const FString Id = Window->CurrentSpec.Sheets[Action.Index].Id;
		Window->HandleSheetTabClicked(Id);
		return Window->CurrentSheetId == Id;
	}
	if (!Window->bIsEditing)
	{
		return false;
	}
	if (Op == TEXT("draft"))
	{
		return PersistDraft();
	}
	if (Op == TEXT("movesheet"))
	{
		const FString Direction = Action.Target.ToLower();
		const int32 Step = Direction == TEXT("left") ? -1 : Direction == TEXT("right") ? 1 : 0;
		const FString Id = Window->CurrentSheetId;
		const TArray<FMDHarborSheet>& Sheets = Window->CurrentSpec.Sheets;
		const int32 Index = Sheets.IndexOfByPredicate([&](const auto& Sheet) { return Sheet.Id == Id; });
		Error = TEXT("Choose left or right with a neighbouring sheet.");
		if (Step == 0 || Index == INDEX_NONE || !Sheets.IsValidIndex(Index + Step))
		{
			return false;
		}
		if (!PersistDraft())
		{
			return false;
		}
		Window->MoveSheet(Id, Step);
		return Window->CurrentSheetId == Id && Sheets.IsValidIndex(Index + Step) && Sheets[Index + Step].Id == Id;
	}
	if (Op == TEXT("preview"))
	{
		if (!PersistDraft())
		{
			return false;
		}
		Window->SaveDraftAndReturnToPreview();
		return !Window->bIsEditing;
	}
	if (Op == TEXT("save"))
	{
		// A link validation failure normally opens a dialog. Keep the fixture available for inspection.
		Window->RefreshSheetIssues();
		if (!Window->CurrentLinkIssues.IsEmpty())
		{
			Error = TEXT("Resolve the fixture's broken links before saving.");
			return false;
		}
		if (!Window->CanSaveCurrentSpec() || Window->CheckForExternalChanges() || !PersistDraft())
		{
			return false;
		}
		Window->SaveCurrentSpec();
		return !Window->bIsEditing && !Window->bCurrentSheetHasDraft;
	}
	if (Op == TEXT("addsheet"))
	{
		const int32 Count = Window->CurrentSpec.Sheets.Num();
		if (Count >= 12 || !PersistDraft())
		{
			return false;
		}
		Window->AddSheet();
		if (Window->CurrentSpec.Sheets.Num() != Count + 1)
		{
			return false;
		}
		if (Action.Text.IsEmpty())
		{
			return Window->FinishSheetRename(SMDHarborWindow::ESheetNameAction::Cancel);
		}
	}
	else if (Op == TEXT("rename"))
	{
		Window->BeginSheetRename(Window->CurrentSheetId);
	}
	else
	{
		return false;
	}
	const TSharedPtr<SEditableTextBox> Field = Window->SheetNameField.Pin();
	if (!Field)
	{
		return false;
	}
	Field->SetText(FText::FromString(Action.Text));
	if (Window->FinishSheetRename(SMDHarborWindow::ESheetNameAction::Accept))
	{
		return true;
	}
	Window->FinishSheetRename(SMDHarborWindow::ESheetNameAction::Cancel);
	Error = TEXT("The sheet name was rejected.");
	return false;
}
