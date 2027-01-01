/** @file MDHarborSheetIdentityTests.cpp
 * Keep active sheets and historical link labels stable through tab renames and creation.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Support/MDHarborSessionStorage.h"
#include "Support/MDHarborTestControls.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"

/** Renaming active and inactive tabs. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSheetRenameTest, "MDHarbor.Slate.SheetRename", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Validate duplicate rejection, focus and conflict handling during inline renames. */
bool FMDHarborSheetRenameTest::RunTest(const FString& Parameters)
{
	using EAction = SMDHarborWindow::ESheetNameAction;
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Spec;
	FMDHarborSheet Second;
	const FString Draft = TEXT("未公開の手順を先に編集");
	const FString Published = TEXT("公開中の手順");
	const FString Link = TEXT("[別紙](mdharbor-sheet:設備/手順)");
	if (!Service->CreateSpec(FString(), TEXT("設備"), Spec) || Spec.Sheets.IsEmpty()
		|| !Service->AddSheet(Spec.Id, TEXT("手順"), Second) || !Service->SaveSheetText(Spec.Id, Second, Published)
		|| !Service->SaveDraft(Spec.Id, Second.Id, Published, Draft, {})
		|| !Service->SaveSheetText(Spec.Id, Spec.Sheets[0], Link))
	{
		return false;
	}
	const FMDHarborSheet First = Spec.Sheets[0];
	const TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	Window->SelectSpecById(Spec.Id);
	if (!Window->SheetEditor)
	{
		return false;
	}
	const auto ReadTabs = [&Window]()
	{
		TArray<TSharedRef<SButton>> Tabs;
		const auto Visit = [&Tabs](auto& Self, const TSharedRef<SWidget>& Widget) -> void
		{
			if (Widget->GetTag() == TEXT("MDHarbor.SheetTab"))
			{
				Tabs.Add(StaticCastSharedRef<SButton>(Widget));
				return;
			}
			FChildren* Children = Widget->GetChildren();
			for (int32 I = 0; Children && I < Children->Num(); ++I)
			{
				Self(Self, Children->GetChildAt(I));
			}
		};
		Visit(Visit, Window->SheetEditor.ToSharedRef());
		return Tabs;
	};
	const auto CheckMenu = [this, &Window, &Second](int32 ExpectedCommands)
	{
		const TSharedRef<SWidget> Menu = Window->BuildSheetTabContextMenu(Second);
		const TSharedPtr<SButton> Preview = MDHarborTestControls::FindCommand(Menu,
			NSLOCTEXT("MDHarborPreview", "Title", "Quick preview"));
		const auto CountCommands = [](auto& Self, const TSharedRef<SWidget>& Widget) -> int32
		{
			if (Widget->GetType() == TEXT("SMDHarborButton"))
			{
				return 1;
			}
			int32 Count = 0;
			FChildren* Children = Widget->GetChildren();
			for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
			{
				Count += Self(Self, Children->GetChildAt(Index));
			}
			return Count;
		};
		TestTrue(TEXT("Quick preview is available on the other tab"), Preview && Preview->IsEnabled());
		TestEqual(TEXT("Only edit mode exposes rename, both moves and delete"), CountCommands(CountCommands, Menu), ExpectedCommands);
	};
	// Bubble a secondary click on the detached strip without opening a real desktop popup.
	{
		const TArray<TSharedRef<SButton>> ReadingTabs = ReadTabs();
		if (ReadingTabs.Num() != 2)
		{
			return false;
		}
		const TSet<FKey> Held{EKeys::RightMouseButton};
		const FPointerEvent RightClick(0, FVector2D::ZeroVector, FVector2D::ZeroVector, Held, EKeys::RightMouseButton, 0.f, FModifierKeysState());
		TSharedPtr<SWidget> Target = ReadingTabs[1];
		while (Target && Target != Window->SheetEditor && !Target->OnMouseButtonDown(FGeometry(), RightClick).IsEventHandled())
		{
			Target = Target->GetParentWidget();
		}
		TestTrue(TEXT("Right-clicking a different tab while reading leaves the original sheet in view"),
			Target && Target != Window->SheetEditor && Window->CurrentSheetId == First.Id && !Window->bIsEditing);
		CheckMenu(1);
	}
	Window->EnterEditMode();
	CheckMenu(5);
	if (!Window->SheetEditor || !Window->OwnerTextBox)
	{
		return false;
	}
	const auto Key = [&Window](FKey Code)
	{
		return Window->OnPreviewKeyDown(FGeometry(), FKeyEvent(Code, FModifierKeysState(), 0, false, 0, 0)).IsEventHandled();
	};

	// Renaming an inactive tab must preserve pending text, ownership and search results.
	const TSharedPtr<SMDHarborWorkspace> OriginalEditor = Window->SheetEditor;
	Window->OwnerTextBox->SetText(FText::FromString(TEXT("仮の担当者")));
	OriginalEditor->InsertMarkdown(TEXT("追記"));
	const FString Edited = Window->CurrentSheetMarkdown;
	Window->SetCurrentSpecSearchText(FText::FromString(TEXT("未公開")));
	Window->BeginSheetRename(Second.Id);
	TSharedPtr<SEditableTextBox> Field = Window->SheetNameField.Pin();
	if (!TestTrue(TEXT("An inactive tab opens with its title"), Field && Field->GetText().ToString() == Second.Title))
	{
		return false;
	}
	Field->SetText(FText::FromString(TEXT("  組立 A  ")));
	Window->FinishSheetRename(EAction::FocusLost);
	FMDHarborSpec Saved;
	FMDHarborDraft Stored;
	FString Body;
	if (!TestTrue(TEXT("Rename preserves both edits, the active editor, IDs, paths, order and draft"),
		Window->CurrentSheetId == First.Id && Window->SheetEditor == OriginalEditor && Window->CurrentSheetMarkdown == Edited
		&& Window->HasMetadataChanges() && Window->bDraftPending && !Window->CheckForExternalChanges()
		&& Window->CurrentSpecSearchResults.Num() == 1 && Window->CurrentSpecSearchResults[0].SheetTitle == TEXT("組立 A")
		&& Service->LoadSpec(Spec.Id, Saved) && Saved.Owner == Spec.Owner && Saved.Sheets.Num() == 2
		&& Saved.Sheets[1].Title == TEXT("組立 A") && Saved.Sheets[1].Id == Second.Id
		&& Saved.Sheets[1].Order == Second.Order && Saved.Sheets[1].Path == Second.Path
		&& Service->LoadSheetText(Spec.Id, Second, Body) && Body == Published
		&& Service->LoadDraft(Spec.Id, Second.Id, Stored) && Stored.BaseText == Published && Stored.DraftText == Draft))
	{
		return false;
	}
	TArray<FMDHarborLinkIssue> Issues;
	Service->ValidateSheetLinks(Spec.Id, First, Link, Issues);
	TestTrue(TEXT("Existing sheet URI still resolves"), Issues.IsEmpty());

	// Reject case-insensitive duplicates and blank titles. Esc restores the previous name.
	Window->BeginSheetRename(First.Id);
	Field = Window->SheetNameField.Pin();
	if (!Field)
	{
		return false;
	}
	for (const TCHAR* Value : {TEXT("組立 a"), TEXT("   "), TEXT("　　")})
	{
		Field->SetText(FText::FromString(Value));
		TestFalse(TEXT("A subsequent edit clears the previous warning immediately"), Field->HasError());
		TestFalse(TEXT("Invalid name is rejected"), Window->FinishSheetRename(EAction::Accept));
		TestTrue(TEXT("Invalid name stays editable"), Window->SheetNameField.Pin() == Field && Window->CurrentSpec.Sheets[0].Title == First.Title);
		TestTrue(TEXT("Invalid name shows a warning immediately"), Field->HasError());
	}
	Field->SetText(FText::FromString(TEXT("確定前")));
	TestTrue(TEXT("Enter reaches IME and Esc cancels only the name"), !Key(EKeys::Enter) && Key(EKeys::Escape)
		&& !Window->SheetNameField.IsValid() && Window->CurrentSpec.Sheets[0].Title == First.Title && Window->bDraftPending);
	Window->OwnerTextBox->SetText(FText::FromString(Spec.Owner));
	if (Window->HasMetadataChanges())
	{
		return false;
	}

	// The second click targets the chosen tab even if the first click rebuilt the workspace.
	TArray<TSharedRef<SButton>> Tabs = ReadTabs();
	if (Tabs.Num() != 2)
	{
		return false;
	}
	Tabs[1]->SimulateClick();
	Tabs = ReadTabs();
	if (Tabs.Num() != 2 || Window->CurrentSheetId != Second.Id)
	{
		return false;
	}
	const TSet<FKey> Buttons{EKeys::LeftMouseButton};
	const FPointerEvent Mouse(0, FVector2D::ZeroVector, FVector2D::ZeroVector, Buttons, EKeys::LeftMouseButton, 0.f, FModifierKeysState());
	Tabs[0]->OnMouseButtonDoubleClick(FGeometry(), Mouse);
	Field = Window->SheetNameField.Pin();
	if (!TestTrue(TEXT("Native double click targets the first click across reflow"), Field && Window->EditingSheetId == Second.Id
		&& Field->GetText().ToString() == TEXT("組立 A") && Window->CurrentSheetMarkdown == Draft))
	{
		return false;
	}
	Field->SetText(FText::FromString(TEXT("組立 a")));
	if (!TestTrue(TEXT("Case-only edit is persisted without a self-conflict"), Window->FinishSheetRename(EAction::Accept)
		&& Service->LoadSpec(Spec.Id, Saved) && Saved.Sheets[1].Title.Equals(TEXT("組立 a"), ESearchCase::CaseSensitive)
		&& !Window->CheckForExternalChanges()))
	{
		return false;
	}
	Window->BeginSheetRename(Second.Id);
	Field = Window->SheetNameField.Pin();
	if (!Field)
	{
		return false;
	}
	Field->SetText(FText::FromString(TEXT("詳細")));
	if (!TestTrue(TEXT("Navigation commits before reloading the same spec and preserves both drafts"),
		Window->NavigateToPage({Spec.Id, First.Id, INDEX_NONE, true}) && Window->CurrentSheetMarkdown == Edited
		&& Window->CurrentSpec.Sheets[1].Title == TEXT("詳細") && !Window->CheckForExternalChanges()
		&& Window->OpenSpecReference(Spec.Id, TEXT("組立 A")) && Window->CurrentSheetId == Second.Id
		&& Window->CurrentSheetMarkdown == Draft))
	{
		return false;
	}

	// Rename the empty sheet immediately. Recreating it needs a fresh ID and file.
	Window->AddSheet();
	Field = Window->SheetNameField.Pin();
	const FString BlankId = Window->CurrentSheetId;
	if (!TestTrue(TEXT("Plus opens a blank sheet and its name field"), Field && Window->CurrentSpec.Sheets.Num() == 3
		&& Window->EditingSheetId == BlankId && Window->CurrentSheetMarkdown.IsEmpty()))
	{
		return false;
	}
	Field->SetText(FText::FromString(TEXT("部品一覧")));
	if (!Window->FinishSheetRename(EAction::Accept))
	{
		return false;
	}
	Window->AddSheet();
	if (!TestTrue(TEXT("Escape retains the newly created sheet and distinct storage"), Key(EKeys::Escape)
		&& Window->CurrentSheetId != BlankId && Window->CurrentSheetMarkdown.IsEmpty() && Service->LoadSpec(Spec.Id, Saved)
		&& Saved.Sheets.Num() == 4 && Saved.Sheets[2].Title == TEXT("部品一覧") && Saved.Sheets[2].Path != Saved.Sheets[3].Path))
	{
		return false;
	}

	// A failed rename after an external change must preserve the original save baseline.
	const FString Baseline = Window->SavedSpecSnapshot;
	Saved.Owner = TEXT("外部の担当者");
	if (!Service->SaveSpec(Saved))
	{
		return false;
	}
	Window->BeginSheetRename(BlankId);
	Field = Window->SheetNameField.Pin();
	if (!Field)
	{
		return false;
	}
	Field->SetText(FText::FromString(TEXT("上書き不可")));
	TestFalse(TEXT("Concurrent changes reject the rename"), Window->FinishSheetRename(EAction::Accept));
	TestTrue(TEXT("Concurrency warning is visible before the next frame"), Field->HasError());
	TestTrue(TEXT("Both metadata versions survive a conflict"), Window->SavedSpecSnapshot.Equals(Baseline, ESearchCase::CaseSensitive) && Window->CheckForExternalChanges()
		&& Service->LoadSpec(Spec.Id, Saved) && Saved.Owner == TEXT("外部の担当者") && Saved.Sheets[2].Title == TEXT("部品一覧"));
	Key(EKeys::Escape);
	return true;
}

/** Historical sheet names in links. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSheetAliasesTest, "MDHarbor.Slate.SheetAliases", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Resolve stable IDs before aliases and reject ambiguous old labels. */
bool FMDHarborSheetAliasesTest::RunTest(const FString& Parameters)
{
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Spec;
	FMDHarborSheet Second;
	FString Snapshot;
	if (!Service->CreateSpec(FString(), TEXT("旧名"), Spec) || Spec.Sheets.IsEmpty()
		|| !Service->AddSheet(Spec.Id, TEXT("手順"), Second) || !Service->LoadSpec(Spec.Id, Spec)
		|| !Service->ReadSpecSnapshot(Spec.Id, Snapshot))
	{
		return false;
	}
	const FString FirstId = Spec.Sheets[0].Id;
	const auto Rename = [&](const FString& Id, const FString& Name)
	{
		FText Error;
		return Service->RenameSheet(Spec, Id, Name, Snapshot, Error) && Service->LoadSpec(Spec.Id, Spec);
	};
	const auto Resolve = [&](const FString& Name, bool bAllowTitle = true)
	{
		const FMDHarborSheet* Sheet = FMDHarborService::ResolveSheetReference(Spec, Name, bAllowTitle);
		return Sheet ? Sheet->Id : FString();
	};
	const FString Manual = TEXT("[旧名](mdharbor-sheet:旧名/配置)");
	if (!Rename(FirstId, TEXT("配置")) || !Rename(FirstId, TEXT("レイアウト")))
	{
		return false;
	}
	TArray<FMDHarborLinkIssue> Issues;
	Service->ValidateSheetLinks(Spec.Id, Second, Manual, Issues);
	TestTrue(TEXT("Old labels are link aliases only"), Resolve(TEXT("配置")) == FirstId
		&& Resolve(TEXT("配置"), false).IsEmpty() && Issues.IsEmpty());
	TestTrue(TEXT("Current label wins against a previous label"), Rename(Second.Id, TEXT("配置")) && Resolve(TEXT("配置")) == Second.Id);
	if (!Rename(Second.Id, FirstId))
	{
		return false;
	}
	TestTrue(TEXT("A stable ID wins against a current label"), Resolve(FirstId) == FirstId);
	Issues.Reset();
	Service->ValidateSheetLinks(Spec.Id, Second, Manual, Issues);
	TestTrue(TEXT("Ambiguous old labels do not navigate silently"), Resolve(TEXT("配置")).IsEmpty() && Issues.Num() == 1);
	return true;
}

/** Creating sheets from templates. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSheetCreationTest, "MDHarbor.Slate.SheetCreation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Avoid collisions with unindexed files and detached drafts when allocating names. */
bool FMDHarborSheetCreationTest::RunTest(const FString& Parameters)
{
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Spec;
	FMDHarborSheet Loose, Created;
	Loose.Id = Loose.Title = TEXT("配置");
	Loose.Path = TEXT("Sheets/配置.md");
	const FString DraftId = TEXT("配置 2");
	const FString OldDraft = TEXT("未適用の原稿");
	const FString Original = TEXT("まだ一覧に取り込まれていない本文");
	if (!Service->CreateSpec(FString(), TEXT("競合するシート"), Spec)
		|| !Service->SaveDraft(Spec.Id, DraftId, FString(), OldDraft, {})
		|| !Service->SaveSheetText(Spec.Id, Loose, Original))
	{
		return false;
	}

	// An unindexed file and a detached draft already own the first two suffixes.
	FMDHarborTemplate Template;
	Template.Sheets.Add({Loose.Title, TEXT("テンプレートの本文")});
	FString Text;
	FMDHarborDraft Stored;
	TestTrue(TEXT("A template appends safely beside an unindexed file and a detached draft"),
		Service->AddSheetFromTemplate(Spec.Id, Template, Created) && Created.Id == TEXT("配置 3")
		&& Service->LoadSheetText(Spec.Id, Created, Text) && Text == Template.Sheets[0].Body
		&& Service->LoadSheetText(Spec.Id, Loose, Text) && Text == Original
		&& Service->LoadDraft(Spec.Id, DraftId, Stored) && Stored.DraftText == OldDraft);
	return true;
}

#endif
