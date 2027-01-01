/** @file Navigation and restoration of matching edit sessions across documents and sheets. */
#include "UI/Window/SMDHarborWindow.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Storage/Sheets/MDHarborSheetLanguage.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "UI/Controls/SMDHarborButton.h"

#define LOCTEXT_NAMESPACE "MDHarborNavigation"

/** Record the outgoing position and retain a bounded set of recent editing sessions. */
void SMDHarborWindow::RememberPage(const FPage& Next)
{
	if (!SheetEditor || VisiblePage.Spec.IsEmpty() || VisiblePage.Sheet.IsEmpty())
	{
		return;
	}
	VisiblePage.Offset = SheetEditor->GetViewOffset();
	if (!bHistoryNavigation && !Next.IsSame(VisiblePage))
	{
		BackPages.Add(VisiblePage);
		if (BackPages.Num() > 64)
		{
			BackPages.RemoveAt(0);
		}
		ForwardPages.Reset();
	}

	if (!VisiblePage.bEdit)
	{
		return;
	}
	RecentSessions.RemoveAll([this](const FSession& Prior) { return Prior.Page.IsSame(VisiblePage); });
	// Keep temporary attachments with this page and validate references against the text on reload.
	if (bExternalChanges || bSheetLoadFailed)
	{
		return;
	}
	if (SheetEditor->GetMarkdownText().Len() > 1024 * 1024)
	{
		return;
	}
	RecentSessions.Add({VisiblePage, SheetEditor->ReleaseSession(VisiblePage.Offset), MoveTemp(AttachmentHistory)});
	if (RecentSessions.Num() > 8)
	{
		RecentSessions.RemoveAt(0);
	}
}

/** Remove navigation and edit state for a deleted sheet or document. */
void SMDHarborWindow::ForgetPage(const FString& SpecId, const FString& SheetId)
{
	const auto Matches = [&](const FPage& Page)
	{
		return Page.Spec == SpecId && (SheetId.IsEmpty() || Page.Sheet == SheetId);
	};
	if (Matches(VisiblePage))
	{
		VisiblePage = FPage();
	}
	RecentSessions.RemoveAll([&](const FSession& Prior) { return Matches(Prior.Page); });
	BackPages.RemoveAll(Matches);
	ForwardPages.RemoveAll(Matches);
}

/** Redirect existing page history after a library move, excluding stale destination sessions. */
void SMDHarborWindow::RemapPageHistory(const FString& OldId, const FString& NewId, bool bFolder)
{
	if (OldId.IsEmpty() || NewId.IsEmpty() || OldId == NewId)
	{
		return;
	}
	const FString OldPrefix = bFolder ? OldId + TEXT("/") : OldId;
	const FString NewPrefix = bFolder ? NewId + TEXT("/") : NewId;
	const auto IsDestination = [&](const FPage& Page)
	{
		return bFolder ? Page.Spec.StartsWith(NewPrefix) : Page.Spec == NewPrefix;
	};
	// A previously deleted destination must not donate history merely because its text matches.
	RecentSessions.RemoveAll([&](const FSession& Session) { return IsDestination(Session.Page); });
	BackPages.RemoveAll(IsDestination);
	ForwardPages.RemoveAll(IsDestination);

	// Update the visible identity before LoadSheet captures the outgoing editor.
	const auto Remap = [&](FPage& Page)
	{
		if (bFolder ? Page.Spec.StartsWith(OldPrefix) : Page.Spec == OldPrefix)
		{
			Page.Spec = NewPrefix + Page.Spec.Mid(OldPrefix.Len());
		}
	};
	Remap(VisiblePage);
	for (SMDHarborWindow::FSession& Session : RecentSessions)
	{
		Remap(Session.Page);
	}
	for (SMDHarborWindow::FPage& Page : BackPages)
	{
		Remap(Page);
	}
	for (SMDHarborWindow::FPage& Page : ForwardPages)
	{
		Remap(Page);
	}
}

/** Resolve the target against current storage and switch only when leaving the editor succeeds. */
bool SMDHarborWindow::NavigateToPage(const FPage& Target, bool bAllowSheetTitle)
{
	CancelPageLoad();
	// Resolve the target from the revision containing the new sheet name, even within one document.
	if (bShuttingDown || !Service || Target.Spec.IsEmpty() || !FinishSheetRename(ESheetNameAction::Navigate))
	{
		return false;
	}
	FMDHarborSpec Loaded;
	if (!Service->LoadSpec(Target.Spec, Loaded))
	{
		return false;
	}
	if (Loaded.Sheets.IsEmpty())
	{
		return false;
	}
	const FMDHarborSheet* Sheet = Target.Sheet.IsEmpty()
		? MDHarborSheetLanguage::First(Loaded.Sheets, MDHarborSheetLanguage::EditorLanguage())
		: FMDHarborService::ResolveSheetReference(Loaded, Target.Sheet, bAllowSheetTitle);
	if (!Sheet)
	{
		return false;
	}
	const FString SheetId = Sheet->Id;
	if (bHasCurrentSpec && CurrentSpec.Id == Target.Spec && CurrentSheetId == SheetId)
	{
		if (Target.bEdit && !bIsEditing)
		{
			EnterEditMode(Target.Offset);
		}
		return true;
	}
	if (!CanChangeSheet() || bShuttingDown)
	{
		return false;
	}

	CurrentSpec = MoveTemp(Loaded);
	LoadedSpecStatus = CurrentSpec.Status;
	bHasCurrentSpec = true;
	RevealCurrentSpec();
	bIsEditing = Target.bEdit;
	CurrentRevisionState = FMDHarborRevisionState();
	SheetRevisionStates.Reset();
	CurrentSpecSearchResultIndex = INDEX_NONE;
	RefreshSpecLinkOptions();
	LoadSheet(SheetId, Target.Offset);
	QueueRevisionStateRefresh();
	return true;
}

/** Transfer one valid page between the back and forward stacks. */
FReply SMDHarborWindow::NavigateHistory(bool bForward)
{
	TArray<SMDHarborWindow::FPage>& From = bForward ? ForwardPages : BackPages;
	TArray<SMDHarborWindow::FPage>& To = bForward ? BackPages : ForwardPages;
	if (bAsyncNavigation)
	{
		while (!From.IsEmpty() && From.Last().IsSame(VisiblePage))
		{
			From.Pop();
		}
		if (!From.IsEmpty())
		{
			RequestPage(From.Last(), bForward ? EOpen::Forward : EOpen::Back);
		}
		return FReply::Handled();
	}
	while (!From.IsEmpty())
	{
		const FPage Target = From.Last();
		FMDHarborSpec Spec;
		if (Target.IsSame(VisiblePage) || !Service || !Service->LoadSpec(Target.Spec, Spec)
			|| !Spec.Sheets.ContainsByPredicate([&](const FMDHarborSheet& Sheet) { return Sheet.Id == Target.Sheet; }))
		{
			// Skip deleted pages. A failed draft flush must leave both history stacks intact.
			From.Pop();
			continue;
		}
		FPage Previous = VisiblePage;
		if (SheetEditor)
		{
			Previous.Offset = SheetEditor->GetViewOffset();
		}
		TGuardValue<bool> Guard(bHistoryNavigation, true);
		if (!NavigateToPage(Target))
		{
			break;
		}
		From.Pop();
		if (!Previous.Spec.IsEmpty())
		{
			To.Add(MoveTemp(Previous));
		}
		break;
	}
	return FReply::Handled();
}

/** Offer the destination and shortcut while keeping the editor selection intact. */
TSharedRef<SWidget> SMDHarborWindow::BuildHistoryButton(bool bForward)
{
	return SNew(SMDHarborButton).Icon(bForward ? EMDHarborIcon::Forward : EMDHarborIcon::Back)
		.IsFocusable(false)
		.IsEnabled_Lambda([this, bForward]() { return !(bForward ? ForwardPages : BackPages).IsEmpty(); })
		.ToolTipText_Lambda([this, bForward]()
		{
			const TArray<SMDHarborWindow::FPage>& Pages = bForward ? ForwardPages : BackPages;
			const FText Help = MDHarborKeys::Tip(bForward ? MDHarborKeys::EAction::Forward : MDHarborKeys::EAction::Back);
			if (Pages.IsEmpty())
			{
				return Help;
			}
			const SMDHarborWindow::FPage& Page = Pages.Last();
			return FText::FromString(Help.ToString() + TEXT("\n") + Page.Spec + TEXT(" / ") + Page.Sheet);
		})
		.OnClicked(this, &SMDHarborWindow::NavigateHistory, bForward);
}

#undef LOCTEXT_NAMESPACE
