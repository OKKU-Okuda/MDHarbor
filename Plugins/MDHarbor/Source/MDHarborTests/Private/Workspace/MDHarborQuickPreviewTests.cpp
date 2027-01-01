/** @file Verify independent navigation, cancellation and draft protection in detached sheet readers. */
#if WITH_DEV_AUTOMATION_TESTS

#include "GenericPlatform/ITextInputMethodSystem.h"
#include "InputCoreTypes.h"
#include "Integrations/References/MDHarborReference.h"
#include "Misc/AutomationTest.h"
#include "Support/MDHarborSessionStorage.h"
#include "Support/MDHarborTestControls.h"
#include "Support/MDHarborTestReads.h"
#include "UI/Preview/SMDHarborQuickPreview.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

/** Test the actual reader and background queue without opening any desktop windows. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborQuickPreviewTest, "MDHarbor.Slate.IndependentPreviews",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** A draft snapshot and an independent saved sheet must survive navigation and failed refreshes. */
bool FMDHarborQuickPreviewTest::RunTest(const FString& Parameters)
{
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Page;
	FMDHarborSheet Other;
	if (!Service->CreateSpec(FString(), TEXT("Readers"), Page) || Page.Sheets.IsEmpty()
		|| !Service->AddSheet(Page.Id, TEXT("Second"), Other) || !Service->LoadSpec(TEXT("Readers"), Page))
	{
		return false;
	}
	const FMDHarborSheet First = Page.Sheets[0];
	const FString Saved = TEXT("# Published\n\nFrom disk");
	const FString Snapshot = TEXT("# Changes\n\nPrivate text");
	const FString Second = TEXT("# Second page\n\nOther text");
	if (!Service->SaveSheetText(Page.Id, First, Saved) || !Service->SaveSheetText(Page.Id, Other, Second)
		|| !Service->SaveDraft(Page.Id, First.Id, Saved, Snapshot, {}))
	{
		return false;
	}

	const TSharedRef<SMDHarborQuickPreview> A = SNew(SMDHarborQuickPreview, Service);
	const TSharedRef<SMDHarborQuickPreview> B = SNew(SMDHarborQuickPreview, Service);
	const auto WaitForRead = &FMDHarborTestReads::Preview;
	// Capture the actual Slate actions without launching an editor, browser or external application.
	FString Opened;
	FString Located;
	FString Inspected;
	TWeakPtr<SMDHarborQuickPreview> Source;
	const TSharedRef<SMDHarborQuickPreview> Links = SNew(SMDHarborQuickPreview, Service)
		.OnOpenTarget_Lambda([&Opened](const FString& Target) { Opened = Target; })
		.OnBrowseTarget_Lambda([&Located](const FString& Target) { Located = Target; })
		.OnInspect_Lambda([&Inspected, &Source](const FMDHarborReference& Reference, TSharedPtr<SMDHarborQuickPreview> Reader)
		{
			Inspected = Reference.Target();
			Source = Reader;
		});
	const FString Member = TEXT("ueasset:/Script/Engine.Actor#property/Tags");
	const FString Asset = TEXT("ueasset:/Engine/EngineResources/DefaultTexture.DefaultTexture");
	Links->Snapshot(Page, First.Id, TEXT("[Tags](") + Member + TEXT(")"), false, 0);
	const TSharedPtr<SButton> InspectButton = MDHarborTestControls::FindButton(Links, TEXT("MDHarbor.Reference.Open"));
	if (!TestTrue(TEXT("A standalone reference has an open action"), InspectButton.IsValid()))
	{
		return false;
	}
	InspectButton->SimulateClick();
	TestTrue(TEXT("Inspect a reflected member over the originating reader without opening the owner"),
		Inspected == Member && Source.Pin() == Links && Opened.IsEmpty() && Located.IsEmpty());
	Links->Snapshot(Page, First.Id, TEXT("[Texture](") + Asset + TEXT(")"), false, 0);
	Inspected.Reset();
	InspectButton->SimulateClick();
	TestTrue(TEXT("A retired reader button cannot inspect a target on the next sheet"), Inspected.IsEmpty());
	const TSharedPtr<SButton> LocateButton = MDHarborTestControls::FindButton(Links, TEXT("MDHarbor.Reference.Locate"));
	if (!TestTrue(TEXT("Content links have a locate action"), LocateButton.IsValid()))
	{
		return false;
	}
	LocateButton->SimulateClick();
	TestTrue(TEXT("Locate does not open the asset editor"), Located == Asset && Opened.IsEmpty());
	Links->OpenTarget(Asset);
	TestTrue(TEXT("A separate open request still works"), Opened == Asset);
	Links->BrowseTarget(Member);
	Links->OpenTarget(TEXT("ueasset:/Script/Engine.Actor#invalid"));
	TestTrue(TEXT("Malformed or non-browsable targets cannot reach the wrong handler"),
		Located == Asset && Opened == Asset && Inspected.IsEmpty());
	Links->Shutdown();
	TestFalse(TEXT("A closed reader releases all link delegates"),
		Links->OpenApplicationLink.IsBound() || Links->BrowseApplicationLink.IsBound() || Links->Inspect.IsBound());
	// A synthetic name exercises the lifetime of the image resolver without reading a desktop file.
	const FString Key = TEXT("./.mdharbor_drafts/images/preview.png");
	const FOnMDHarborResolveDraftImage Images = FOnMDHarborResolveDraftImage::CreateLambda([Key](const FString& Target)
	{
		return Target == Key ? FString(TEXT("private snapshot")) : FString();
	});
	A->Snapshot(Page, First.Id, Snapshot, true, INDEX_NONE, Images);
	A->RefreshAppearance();
	TestTrue(TEXT("Only the draft reader retains its image mapping across a restyle"),
		A->ResolveSnapshotImage(Key) == TEXT("private snapshot") && B->ResolveSnapshotImage(Key).IsEmpty());
	A->Reader->InsertMarkdown(TEXT("Not writable"));
	A->Reader->OpenFind(false);
	const FKeyEvent Cancel(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0);
	const FKeyEvent RepeatedCancel(EKeys::Escape, FModifierKeysState(), 0, true, 0, 0);
	const TSharedRef<ITextInputMethodContext> QueryInput = A->Reader->FindBox->GetInputContext();
	QueryInput->BeginComposition();
	TestTrue(TEXT("A preview delegates Escape to the composing query in both keyboard routes"),
		!A->Reader->OnPreviewKeyDown(FGeometry(), Cancel).IsEventHandled()
		&& !A->OnKeyDown(FGeometry(), Cancel).IsEventHandled() && A->Reader->IsFinding());
	TestFalse(TEXT("A composing query cannot trigger a saved-copy reload"),
		A->OnKeyDown(FGeometry(), FKeyEvent(EKeys::F5, FModifierKeysState(), 0, false, 0, 0)).IsEventHandled());
	QueryInput->EndComposition();
	TestTrue(TEXT("Holding Escape after cancelling a candidate keeps search open"),
		A->Reader->OnPreviewKeyDown(FGeometry(), RepeatedCancel).IsEventHandled()
		&& A->OnKeyDown(FGeometry(), RepeatedCancel).IsEventHandled() && A->Reader->IsFinding());
	TestTrue(TEXT("A new Escape closes only search and leaves the draft snapshot untouched"),
		A->OnKeyDown(FGeometry(), Cancel).IsEventHandled() && !A->Reader->IsFinding()
		&& !A->bReadingSaved && A->bDraftSnapshot && A->Reader->GetMarkdownText() == Snapshot);
	B->Snapshot(Page, First.Id, Snapshot, true, INDEX_NONE, Images);
	B->Read(Page.Id, First.Id);
	B->OpenTarget(TEXT("mdharbor-sheet:") + Page.Id + TEXT("/") + Other.Id);
	if (!TestTrue(TEXT("Wait for the latest page"), WaitForRead(*B)))
	{
		return false;
	}
	TestEqual(TEXT("The second window wins its own race"), B->Reader->GetMarkdownText(), Second);
	TestTrue(TEXT("Changing sheets releases the old draft image mapping"),
		B->ResolveSnapshotImage(Key).IsEmpty() && !A->ResolveSnapshotImage(Key).IsEmpty());
	TestEqual(TEXT("The first window is immutable"), A->Reader->GetMarkdownText(), Snapshot);
	A->Reload();
	if (!TestTrue(TEXT("Explicitly reload a published copy"), WaitForRead(*A)))
	{
		return false;
	}
	TestEqual(TEXT("Saved copy ignores the private draft"), A->Reader->GetMarkdownText(), Saved);
	TestTrue(TEXT("Switching to the saved version revokes access to draft images"), A->ResolveSnapshotImage(Key).IsEmpty());
	FMDHarborDraft Draft;
	TestTrue(TEXT("The underlying draft is unchanged"), Service->LoadDraft(Page.Id, First.Id, Draft) && Draft.DraftText == Snapshot);
	B->Read(Page.Id, TEXT("missing"));
	TestTrue(TEXT("Missing targets report a failure"), WaitForRead(*B) && B->bFailed);
	TestEqual(TEXT("Failed navigation preserves the page"), B->Reader->GetMarkdownText(), Second);
	FMDHarborSpec Legacy, Duplicate;
	if (!TestTrue(TEXT("Create a legacy title in a nested document"), Service->CreateSpec(TEXT("Group"), TEXT("Legacy"), Legacy)))
	{
		return false;
	}
	B->Read(Legacy.Title);
	TestTrue(TEXT("An explicit missing ID stays unresolved"), WaitForRead(*B) && B->bFailed);
	B->Reload();
	TestTrue(TEXT("F5 never redirects a missing ID to a document with the same title"), WaitForRead(*B) && B->bFailed);
	B->OpenTarget(TEXT("mdharbor-spec:") + Legacy.Title);
	TestTrue(TEXT("A legacy document link can resolve a unique title"), WaitForRead(*B) && !B->bFailed && B->Spec == Legacy.Id);
	if (!TestTrue(TEXT("Create a second document with the same title"), Service->CreateSpec(TEXT("Other"), TEXT("Legacy"), Duplicate)))
	{
		return false;
	}
	B->OpenTarget(TEXT("mdharbor-spec:") + Legacy.Title);
	TestTrue(TEXT("Ambiguous links preserve the visible page"), WaitForRead(*B) && B->bFailed && B->Spec == Legacy.Id);
	B->OpenTarget(TEXT("mdharbor-spec:") + Duplicate.Id);
	TestTrue(TEXT("A stable ID still selects the intended document"), WaitForRead(*B) && !B->bFailed && B->Spec == Duplicate.Id);
	B->Snapshot(Page, First.Id, Snapshot, true, INDEX_NONE, Images);
	B->Read(Page.Id, First.Id);
	B->Shutdown();
	B->Read(Page.Id, First.Id);
	TestFalse(TEXT("No callbacks survive shutdown"), B->Queue.HasWork());
	TestTrue(TEXT("Shutdown also releases the active image mapping"), B->ResolveSnapshotImage(Key).IsEmpty() && !B->SnapshotImages.IsBound());

	// Connect real parent callbacks without creating native windows. A difference must never advance a frozen copy.
	using EDifference = SMDHarborQuickPreview::EEditorDifference;
	const TSharedRef<SMDHarborWindow> Hub = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	Hub->SelectSpecById(Page.Id);
	Hub->EnterEditMode();
	const TSharedRef<SMDHarborQuickPreview> Live = Hub->CreatePreviewReader();
	const TSharedRef<SMDHarborQuickPreview> Pinned = Hub->CreatePreviewReader();
	if (!TestTrue(TEXT("Both readers start with the currently open draft"), Hub->SheetEditor && Hub->bIsEditing
		&& Live->CaptureEditor(Page.Id, First.Id, 0) && Pinned->CaptureEditor(Page.Id, First.Id, 0)
		&& Live->Reader->GetMarkdownText() == Snapshot && Live->bDraftSnapshot && Live->Difference == EDifference::None))
	{
		return false;
	}

	// A change in case alone has the same length. Neither text identity nor state may rely on the length alone.
	Live->Snapshot(Page, First.Id, Snapshot.ToUpper(), true, INDEX_NONE, Images);
	TestTrue(TEXT("A same-length replacement is detected"), Live->Difference == EDifference::Unsaved
		&& !Live->ResolveSnapshotImage(Key).IsEmpty());
	Live->ShowEditorCopy();
	TestTrue(TEXT("Updating resets the earlier permissions, leaving only this draft's attachments"),
		Live->Difference == EDifference::None && Live->ResolveSnapshotImage(Key).IsEmpty());

	Hub->AppendToCurrentSheet(TEXT("A new paragraph"));
	const FString Changed = Hub->CurrentSheetMarkdown;
	if (!TestTrue(TEXT("An accepted edit changes both notices but neither body"), Changed.Contains(TEXT("A new paragraph"))
		&& Live->Difference == EDifference::Unsaved && Pinned->Difference == EDifference::Unsaved
		&& Live->Reader->GetMarkdownText() == Snapshot && Pinned->Reader->GetMarkdownText() == Snapshot))
	{
		return false;
	}
	Live->ShowEditorCopy();
	TestTrue(TEXT("Only the requested copy changes, without writing or ending the edit"),
		Live->Reader->GetMarkdownText() == Changed && Live->Difference == EDifference::None
		&& Pinned->Reader->GetMarkdownText() == Snapshot && Pinned->Difference == EDifference::Unsaved
		&& Hub->bIsEditing && Hub->bDraftPending && Service->LoadDraft(Page.Id, First.Id, Draft) && Draft.DraftText == Snapshot);
	Pinned->OpenTarget(TEXT("mdharbor-sheet:") + Page.Id + TEXT("/") + Other.Id);
	TestTrue(TEXT("An independent visit uses the published destination"), WaitForRead(*Pinned)
		&& Pinned->Sheet == Other.Id && Pinned->Reader->GetMarkdownText() == Second);
	Pinned->NavigateHistory(false);
	TestTrue(TEXT("Back restores the original draft without accepting another reader's more recent edit"),
		Pinned->Reader->GetMarkdownText() == Snapshot && Pinned->Difference == EDifference::Unsaved
		&& Live->Reader->GetMarkdownText() == Changed && Live->BackPages.IsEmpty() && Hub->CurrentSheetMarkdown == Changed
		&& Hub->bIsEditing && Hub->bDraftPending && Service->LoadDraft(Page.Id, First.Id, Draft) && Draft.DraftText == Snapshot);
	const FModifierKeysState Control(false, false, true, false, false, false, false, false, false);
	Hub->SheetEditor->OnPreviewKeyDown(FGeometry(), FKeyEvent(EKeys::Z, Control, 0, false, 0, 0));
	TestTrue(TEXT("Undo still belongs to the editor and clears a matching notice"),
		Hub->CurrentSheetMarkdown == Snapshot && Pinned->Difference == EDifference::None && Live->Difference == EDifference::Unsaved);
	Hub->SheetEditor->OnPreviewKeyDown(FGeometry(), FKeyEvent(EKeys::Y, Control, 0, false, 0, 0));
	TestTrue(TEXT("Redo restores the comparison"), Hub->CurrentSheetMarkdown == Changed
		&& Live->Difference == EDifference::None && Pinned->Difference == EDifference::Unsaved);

	// Reload is an explicit, unmodified F5. A pending disk request cannot hand its authority to an old notice.
	TestFalse(TEXT("Modified F5 does not discard the displayed copy"),
		Pinned->OnKeyDown(FGeometry(), FKeyEvent(EKeys::F5, Control, 0, false, 0, 0)).IsEventHandled());
	if (!TestTrue(TEXT("F5 reads the saved sheet and suppresses a competing draft update"),
		Pinned->OnKeyDown(FGeometry(), FKeyEvent(EKeys::F5, FModifierKeysState(), 0, false, 0, 0)).IsEventHandled()
		&& Pinned->bReadingSaved && !Pinned->CaptureEditor(Page.Id, First.Id, 0) && WaitForRead(*Pinned)))
	{
		return false;
	}
	TestTrue(TEXT("The saved copy distinguishes the current unsaved body without publishing it"),
		!Pinned->bDraftSnapshot && Pinned->Reader->GetMarkdownText() == Saved && Pinned->Difference == EDifference::Unsaved
		&& Hub->CurrentSheetMarkdown == Changed && Hub->bIsEditing);
	Hub->SaveDraftAndReturnToPreview();
	TestTrue(TEXT("A reading view distinguishes a different saved copy"), Live->Difference == EDifference::Saved
		&& Pinned->Difference == EDifference::None && !Hub->bIsEditing);
	Hub->HandleSheetTabClicked(Other.Id);
	TestTrue(TEXT("A stale click cannot copy another sheet into either window"), Hub->CurrentSheetId == Other.Id
		&& Live->Difference == EDifference::None && !Live->CaptureEditor(Page.Id, First.Id, 0)
		&& !Live->CaptureEditor(Page.Id, Other.Id, 0) && Live->Reader->GetMarkdownText() == Changed);
	Hub->CloseQuickPreviews();
	TestTrue(TEXT("Closing detaches both editor callbacks even if a caller retains a reader"),
		!Live->CompareEditor.IsBound() && !Live->CaptureFromEditor.IsBound() && !Pinned->CaptureEditor(Page.Id, First.Id, 0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborQuickPreviewReferenceTest, "MDHarbor.Slate.PreviewReferenceNavigation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Follow distinct published occurrences without retaining a jump across navigation or replacing a draft. */
bool FMDHarborQuickPreviewReferenceTest::RunTest(const FString&)
{
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Page;
	FMDHarborSheet English;
	FMDHarborSheet Japanese;
	const FString Target = TEXT("ueasset:/Script/Engine.Actor#property/Tags");
	const FString Link = TEXT("[Tags](") + Target + TEXT(")");
	const FString Saved = TEXT("# Reader\n\nFirst ") + Link + TEXT("\n\nSecond ") + Link;
	const FString Translation = TEXT("# 翻訳\n\n参照 ") + Link;
	const FString Draft = TEXT("[Private](") + Target + TEXT(")");
	if (!Service->CreateSpec(FString(), TEXT("PreviewReferences"), Page)
		|| !Service->AddLanguagePair(Page.Id, TEXT("Reference"), English, Japanese)
		|| !Service->SaveSheetText(Page.Id, English, Saved) || !Service->SaveSheetText(Page.Id, Japanese, Translation)
		|| !Service->SaveDraft(Page.Id, English.Id, Saved, Draft, {}) || !Service->LoadSpec(Page.Id, Page, false))
	{
		AddError(TEXT("Could not create the bilingual reference fixture."));
		return false;
	}

	const FMDHarborEditingSheet Live{Page.Id, English.Id, TEXT("[Unsaved](") + Target + TEXT(")")};
	const TArray<FMDHarborAssetHit> Hits = Service->FindAssetReferences({Target}, FString(), &Live, false);
	const FMDHarborAssetHit* First = Hits.FindByPredicate([&English](const FMDHarborAssetHit& Hit)
	{
		return Hit.SheetId == English.Id && Hit.Line == 3;
	});
	const FMDHarborAssetHit* Second = Hits.FindByPredicate([&English](const FMDHarborAssetHit& Hit)
	{
		return Hit.SheetId == English.Id && Hit.Line == 5;
	});
	if (!TestTrue(TEXT("Only the three published references are visible to preview search"),
		!Page.bHasDraft && Hits.Num() == 3 && First && Second
		&& !Hits.ContainsByPredicate([](const FMDHarborAssetHit& Hit) { return Hit.bDraft || Hit.Label != TEXT("Tags"); })))
	{
		return false;
	}

	const TSharedRef<SMDHarborQuickPreview> Preview = SNew(SMDHarborQuickPreview, Service);
	Preview->Snapshot(Page, English.Id, Saved, false, 0);
	const TSharedPtr<SMDHarborMarkdownEditor> Blocks = MDHarborTestControls::FindControl<SMDHarborMarkdownEditor>(
		Preview, NAME_None, TEXT("SMDHarborMarkdownEditor"));
	if (!TestTrue(TEXT("The preview has a rendered document"), Blocks.IsValid()))
	{
		return false;
	}
	const auto Wait = [&Preview]() { return FMDHarborTestReads::Preview(*Preview); };

	// With no native window GetViewOffset returns the source caret. Verify both the label and the block highlight.
	const int32 SecondLabel = Saved.Find(TEXT("[Tags]"), ESearchCase::CaseSensitive, ESearchDir::FromEnd) + 1;
	Preview->ReadAssetReference(*First);
	TestTrue(TEXT("The first hit selects the first label"), Wait() && Blocks->GetSearchHitLine() == 3
		&& Preview->Reader->GetViewOffset() == Saved.Find(TEXT("[Tags]")) + 1);
	Preview->ReadAssetReference(*Second);
	TestTrue(TEXT("A second hit on the same sheet replaces the previous position"), Wait()
		&& Blocks->GetSearchHitLine() == 5 && Preview->Reader->GetViewOffset() == SecondLabel);
	Preview->NavigateHistory(false);
	TestTrue(TEXT("Back on the same sheet restores the first occurrence and its highlight"),
		Blocks->GetSearchHitLine() == 3 && Preview->Reader->GetViewOffset() == Saved.Find(TEXT("[Tags]")) + 1);
	Preview->NavigateHistory(true);
	TestTrue(TEXT("Forward returns to the second occurrence"),
		Blocks->GetSearchHitLine() == 5 && Preview->Reader->GetViewOffset() == SecondLabel);
	const int32 Visits = Preview->BackPages.Num();
	Preview->ReadAssetReference(*Second);
	TestTrue(TEXT("The identical hit does not consume another visit"), Wait() && Preview->BackPages.Num() == Visits);
	Preview->ReadAssetReference(*First);
	Preview->Reload();
	TestTrue(TEXT("F5 supersedes a pending hit and retains the actual reading position"), Wait()
		&& Blocks->GetSearchHitLine() == INDEX_NONE && Preview->Reader->GetViewOffset() == SecondLabel
		&& Preview->BackPages.Num() == Visits);

	const TSharedPtr<SButton> Switch = MDHarborTestControls::FindButton(Preview, TEXT("MDHarbor.Language.Japanese"));
	if (!TestTrue(TEXT("The saved translation is available"), Switch.IsValid()))
	{
		return false;
	}
	Preview->ReadAssetReference(*First);
	Switch->SimulateClick();
	TestTrue(TEXT("Changing language never selects a matching reference from the previous language"), Wait()
		&& Preview->Sheet == Japanese.Id && Preview->Reader->GetMarkdownText() == Translation
		&& Blocks->GetSearchHitLine() == INDEX_NONE && Preview->Reader->GetViewOffset() == 0);
	Preview->NavigateHistory(false);
	TestTrue(TEXT("Back returns to the exact offset before a language change"),
		Preview->Sheet == English.Id && Preview->Reader->GetViewOffset() == SecondLabel);
	Preview->NavigateHistory(true);
	TestTrue(TEXT("Forward restores the language that won the request"), Preview->Sheet == Japanese.Id);

	FMDHarborAssetHit Missing = *Second;
	Missing.SheetId = TEXT("missing");
	Preview->ReadAssetReference(Missing);
	TestTrue(TEXT("Failed navigation preserves the translation"), Wait() && Preview->bFailed
		&& Preview->Sheet == Japanese.Id && Preview->Reader->GetMarkdownText() == Translation);
	FMDHarborAssetHit Removed = *Second;
	Removed.Label = TEXT("No longer on this page");
	Preview->ReadAssetReference(Removed);
	TestTrue(TEXT("An obsolete reference result cannot silently replace the visible copy with an unrelated page"),
		Wait() && Preview->bFailed && Preview->Sheet == Japanese.Id && Preview->BackPages.Num() == Visits + 1);
	Preview->Read(Page.Id, English.Id);
	TestTrue(TEXT("A normal read cannot inherit a failed hit"), Wait() && !Preview->bFailed
		&& Preview->Sheet == English.Id && Blocks->GetSearchHitLine() == INDEX_NONE && Preview->Reader->GetViewOffset() == 0);

	const FString Revised = TEXT("Preface\n") + Saved;
	if (!TestTrue(TEXT("An external edit shifts the indexed occurrences"), Service->SaveSheetText(Page.Id, English, Revised)))
	{
		return false;
	}
	Preview->ReadAssetReference(*First);
	Preview->ReadAssetReference(*Second);
	TestTrue(TEXT("The last click resolves against the new body and wins even before polling"), Wait()
		&& Preview->Reader->GetMarkdownText() == Revised && Blocks->GetSearchHitLine() == 6
		&& Preview->Reader->GetViewOffset() == SecondLabel + FString(TEXT("Preface\n")).Len());
	Preview->ReadAssetReference(*First);
	Preview->Snapshot(Page, English.Id, Draft, true, 0);
	FMDHarborDraft Preserved;
	TestTrue(TEXT("A fresh snapshot cancels the jump and leaves the stored draft unchanged"), Wait()
		&& Preview->Reader->GetMarkdownText() == Draft && Blocks->GetSearchHitLine() == INDEX_NONE
		&& Service->LoadDraft(Page.Id, English.Id, Preserved) && Preserved.DraftText == Draft);
	Preview->Shutdown();
	return !HasAnyErrors();
}

/** Exercise back, forward, cancellation and bounded snapshot retention without desktop input. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborPreviewHistoryTest, "MDHarbor.Slate.PreviewHistory",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Keep successful visits local to one reader, including a private attachment resolver and reading position. */
bool FMDHarborPreviewHistoryTest::RunTest(const FString&)
{
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Source;
	FMDHarborSpec Destination;
	const FString Saved = TEXT("# Published target");
	if (!Service->CreateSpec({}, TEXT("Start"), Source) || Source.Sheets.IsEmpty()
		|| !Service->CreateSpec({}, TEXT("Target"), Destination) || Destination.Sheets.IsEmpty()
		|| !Service->SaveSheetText(Destination.Id, Destination.Sheets[0], Saved))
	{
		AddError(TEXT("Could not create a preview history fixture."));
		return false;
	}
	const TSharedRef<SMDHarborQuickPreview> Preview = SNew(SMDHarborQuickPreview, Service);
	const auto Wait = [&Preview]() { return FMDHarborTestReads::Preview(*Preview); };
	const FString Draft = TEXT("# Unpublished\n\nReturn here");
	const int32 Offset = Draft.Find(TEXT("Return"));
	const FString Key = TEXT("./.mdharbor_drafts/images/preview.png");
	TWeakPtr<FString> Permission;
	{
		const TSharedRef<FString> File = MakeShared<FString>(TEXT("Private image"));
		Permission = File;
		const FOnMDHarborResolveDraftImage Images = FOnMDHarborResolveDraftImage::CreateLambda(
			[File, Key](const FString& Path) { return Path == Key ? *File : FString(); });
		Preview->Snapshot(Source, Source.Sheets[0].Id, Draft, true, Offset, Images);
	}
	const TSharedPtr<SButton> Back = MDHarborTestControls::FindButton(Preview, TEXT("MDHarbor.Preview.Back"));
	const TSharedPtr<SButton> Forward = MDHarborTestControls::FindButton(Preview, TEXT("MDHarbor.Preview.Forward"));
	const auto CheckButtons = [&Preview, &Back, &Forward](bool bCanGoBack, bool bCanGoForward)
	{
		// IsEnabled reads Slate's cached attributes. Only a layout pass updates the button bindings.
		Preview->SlatePrepass(1.f);
		return Back && Forward && Back->IsEnabled() == bCanGoBack && Forward->IsEnabled() == bCanGoForward;
	};
	if (!TestTrue(TEXT("New windows have no visited destinations"), CheckButtons(false, false)))
	{
		return false;
	}
	Preview->OpenTarget(TEXT("mdharbor-spec:") + Destination.Id);
	Preview->Read(Source.Id, TEXT("Missing"));
	TestTrue(TEXT("A rejected replacement cannot record its superseded request"),
		Wait() && Preview->bFailed && CheckButtons(false, false) && Preview->Reader->GetMarkdownText() == Draft);
	Preview->OpenTarget(TEXT("mdharbor-sheet:") + Source.Id + TEXT("/") + Source.Sheets[0].Id);
	TestTrue(TEXT("A link to the published version of the same sheet retains the draft origin"),
		Wait() && CheckButtons(true, false) && !Preview->bDraftSnapshot && Preview->Reader->GetMarkdownText() != Draft);
	Back->SimulateClick();
	TestTrue(TEXT("The same-sheet return preserves private attachment permissions"),
		Preview->Reader->GetMarkdownText() == Draft && Preview->ResolveSnapshotImage(Key) == TEXT("Private image"));
	Preview->OpenTarget(TEXT("mdharbor-spec:") + Destination.Id);
	TestTrue(TEXT("Only a successful document link enables Back"),
		Wait() && CheckButtons(true, false) && Preview->Reader->GetMarkdownText() == Saved
		&& Preview->ResolveSnapshotImage(Key).IsEmpty());
	Preview->Read(Source.Id);
	Back->SimulateClick();
	TestTrue(TEXT("Back cancels an in-flight navigation and restores the exact private copy"),
		Wait() && !Preview->bFailed && Preview->Reader->GetMarkdownText() == Draft && Preview->bDraftSnapshot
		&& Preview->Reader->GetViewOffset() == Offset && Preview->ResolveSnapshotImage(Key) == TEXT("Private image")
		&& CheckButtons(false, true));
	Preview->Read(Destination.Id, TEXT("Missing"));
	TestTrue(TEXT("Failed visits retain the forward branch"), Wait() && Preview->bFailed && CheckButtons(false, true));
	const FString Revised = TEXT("# Published later");
	if (!Service->SaveSheetText(Destination.Id, Destination.Sheets[0], Revised))
	{
		return false;
	}
	const FModifierKeysState Alt(false, false, false, false, true, false, false, false, false);
	Preview->OnKeyDown(FGeometry(), FKeyEvent(EKeys::Right, Alt, 0, false, 0, 0));
	TestTrue(TEXT("Forward preserves the published text as read, even after an external edit"),
		!Preview->bFailed && Preview->Reader->GetMarkdownText() == Saved && CheckButtons(true, false));
	Preview->OnKeyDown(FGeometry(), FKeyEvent(EKeys::Left, Alt, 0, true, 0, 0));
	TestTrue(TEXT("A repeating key cannot skip an entire history"), Preview->Reader->GetMarkdownText() == Saved);
	Preview->OnKeyDown(FGeometry(), FKeyEvent(EKeys::Left, Alt, 0, false, 0, 0));
	Preview->OpenTarget(TEXT("mdharbor-spec:") + Destination.Id);
	TestTrue(TEXT("A new successful visit discards the abandoned forward branch"),
		Wait() && Preview->Reader->GetMarkdownText() == Revised && CheckButtons(true, false) && Permission.IsValid());
	for (int32 Index = 0; Index < SMDHarborQuickPreview::MaxVisits; ++Index)
	{
		Preview->Read(Index % 2 == 0 ? Source.Id : Destination.Id);
		if (!Wait() || Preview->bFailed)
		{
			AddError(TEXT("Could not fill this reader's history."));
			return false;
		}
	}
	TestTrue(TEXT("Eviction releases old attachment permissions and bounds the total history"),
		Preview->BackPages.Num() == SMDHarborQuickPreview::MaxVisits && !Permission.IsValid());
	Back->SimulateClick();
	TestTrue(TEXT("Both directions are available inside the retained range"), CheckButtons(true, true));
	Preview->Shutdown();
	TestTrue(TEXT("Closing releases both branches even when another caller still owns the widget"),
		Preview->BackPages.IsEmpty() && Preview->ForwardPages.IsEmpty());
	return !HasAnyErrors();
}

#endif
