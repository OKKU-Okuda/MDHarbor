/** @file Exercise inspector disclosure controls without opening a desktop window. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Storage/MDHarborFileBatch.h"
#include "Support/MDHarborSessionStorage.h"
#include "Support/MDHarborTestReads.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"

namespace MDHarborInspectorTestsPrivate
{
	/** Find the real disclosure button under a tagged section, independent of the UI language. */
	static TSharedPtr<SButton> FindDisclosure(const TSharedRef<SWidget>& Widget, FName Tag, bool bInside = false)
	{
		bInside |= Widget->GetTag() == Tag;
		if (bInside && Widget->GetType() == TEXT("SMDHarborButton"))
		{
			return StaticCastSharedRef<SButton>(Widget);
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			if (TSharedPtr<SButton> Button = FindDisclosure(Children->GetChildAt(Index), Tag, bInside))
			{
				return Button;
			}
		}
		return {};
	}
}

/** Project-wide work must never run implicitly when switching sheets or opening search. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborInspectorTest, "MDHarbor.Workspace.Inspector.OnDemandReports",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check lazy scans, live text, navigation and detached controls in a disposable library. */
bool FMDHarborInspectorTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborInspectorTestsPrivate;
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Spec;
	FMDHarborSheet Second;
	if (!Service->CreateSpec(FString(), TEXT("Inspector fixture"), Spec) || Spec.Sheets.IsEmpty()
		|| !Service->AddSheet(Spec.Id, TEXT("Second"), Second))
	{
		return false;
	}
	const FMDHarborSheet First = Spec.Sheets[0];
	const FString Published = TEXT("First sheet\n\n[Missing](mdharbor-sheet:UnknownDocument/UnknownSheet)");
	const FString File = Storage.Root / Spec.Id / TEXT("Attachments/notes.txt");
	if (!Service->SaveSheetText(Spec.Id, First, Published)
		|| !Service->SaveSheetText(Spec.Id, Second, TEXT("Second sheet\n\n`Source/InspectorSecond.cpp`"))
		|| !FMDHarborFileBatch::WriteText(File, TEXT("Example")))
	{
		return false;
	}

	const TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service).WatchFiles(false);
	Window->SelectSpecById(Spec.Id);
	Window->EnterEditMode();
	Window->OpenSpecSearch();
	const auto NoReports = [&]()
	{
		return Window->CurrentCoverage.ReferencedSourceFiles.IsEmpty() && Window->CurrentAttachmentInfo.IsEmpty();
	};
	if (!TestTrue(TEXT("Search displays only the active sheet's diagnostics without running either report"),
		Window->SheetEditor && Window->InspectorTabContentContainer && Window->CurrentSpec.AttachmentCount == 1
		&& Window->CurrentLinkIssues.Num() == 1 && Window->CurrentLinkIssues[0].SheetId == First.Id && NoReports()))
	{
		return false;
	}

	// Retain the old section deliberately so a late event can exercise the ownership guard.
	const TSharedRef<SWidget> Inspector = Window->InspectorTabContentContainer.ToSharedRef();
	if (!Inspector->GetChildren() || !Inspector->GetChildren()->Num())
	{
		return false;
	}
	const TSharedRef<SWidget> OldPanel = Inspector->GetChildren()->GetChildAt(0);
	const TSharedPtr<SButton> Attachments = FindDisclosure(OldPanel, TEXT("MDHarbor.Attachments"));
	const TSharedPtr<SButton> Coverage = FindDisclosure(OldPanel, TEXT("MDHarbor.Coverage"));
	if (!TestTrue(TEXT("Both reports have independent disclosure controls"), Attachments && Coverage))
	{
		return false;
	}
	Window->SheetEditor->InsertMarkdown(TEXT("notes.txt\n\n`Source/InspectorLive.cpp`\n\n"));
	if (!TestTrue(TEXT("Editing does not run an inspector scan"), Window->bDraftPending && NoReports()))
	{
		return false;
	}
	Attachments->SimulateClick();
	TestTrue(TEXT("Attachment usage includes the unsaved sheet without running source coverage"),
		Window->CurrentAttachmentInfo.Num() == 1 && Window->CurrentAttachmentInfo[0].ReferenceCount == 1
		&& Window->CurrentCoverage.ReferencedSourceFiles.IsEmpty());
	Attachments->SimulateClick();
	TestTrue(TEXT("Closing the section retires the reviewed file list"), NoReports());
	Coverage->SimulateClick();
	TestTrue(TEXT("Explicit coverage merges the live sheet with the published sibling without flushing edits"),
		Window->CurrentCoverage.ReferencedSourceFiles.Contains(TEXT("Source/InspectorLive.cpp"))
		&& Window->CurrentCoverage.ReferencedSourceFiles.Contains(TEXT("Source/InspectorSecond.cpp"))
		&& Window->CurrentAttachmentInfo.IsEmpty() && Window->bDraftPending && !Service->HasDraft(Spec.Id, First.Id));

	Window->HandleSheetTabClicked(Second.Id);
	TestTrue(TEXT("A pending read keeps the outgoing report intact"), Window->CurrentSheetId == First.Id
		&& Window->CurrentCoverage.ReferencedSourceFiles.Contains(TEXT("Source/InspectorLive.cpp")));
	// The isolated Slate tree has no desktop host to drive its active timer.
	if (!FMDHarborTestReads::Page(*Window, FPlatformTime::Seconds() + 8.))
	{
		AddError(TEXT("Timed out waiting for the second sheet."));
		return false;
	}
	if (!TestTrue(TEXT("Changing sheets retires reports and shows only the new sheet's issues"),
		Window->CurrentSheetId == Second.Id && Window->CurrentLinkIssues.IsEmpty() && NoReports()))
	{
		return false;
	}
	Attachments->SimulateClick();
	TestTrue(TEXT("A late click on the detached inspector cannot populate the new page"), NoReports());
	const TSharedPtr<SButton> Current = FindDisclosure(Window->InspectorTabContentContainer.ToSharedRef(), TEXT("MDHarbor.Attachments"));
	if (!TestTrue(TEXT("The new sheet owns a fresh report control"), Current && Current != Attachments))
	{
		return false;
	}
	Current->SimulateClick();
	TestTrue(TEXT("The next report accounts for the previous sheet's saved draft"),
		Window->CurrentAttachmentInfo.Num() == 1 && Window->CurrentAttachmentInfo[0].ReferenceCount == 1
		&& Service->HasDraft(Spec.Id, First.Id) && Window->CurrentCoverage.ReferencedSourceFiles.IsEmpty());
	const TSharedPtr<SButton> Links = FindDisclosure(Window->InspectorTabContentContainer.ToSharedRef(), TEXT("MDHarbor.LinkDiagnostics"));
	if (!TestTrue(TEXT("The active sheet offers an explicit link check"), Links.IsValid()))
	{
		return false;
	}
	const FString Missing = TEXT("ueasset:/Script/Engine.Actor#property/MDHarborMissingProperty");
	Window->SheetEditor->InsertMarkdown(TEXT("\n\n[Missing](") + Missing + TEXT(")\n\n"));
	Links->SimulateClick();
	TestTrue(TEXT("Opening diagnostics checks live links without saving the draft or opening a coverage report"),
		Window->CurrentLinkIssues.Num() == 1 && Window->CurrentLinkIssues[0].Target == Missing
		&& Window->bDraftPending && !Service->HasDraft(Spec.Id, Second.Id) && Window->CurrentCoverage.ReferencedSourceFiles.IsEmpty());
	return true;
}

#endif
