/** @file Exercise reference selection through detached editors and real reflected test metadata. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Integrations/MDHarborAssetLinks.h"
#include "Integrations/References/MDHarborReflection.h"
#include "Misc/AutomationTest.h"
#include "References/MDHarborReflectionTests.h"
#include "Support/MDHarborTestStorage.h"
#include "Support/MDHarborTestText.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Input/SEditableTextBox.h"

/** Route reference commands without pushing desktop popups or invoking any reflected function. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborReferencePickerTest, "MDHarbor.References.Picker",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Complete, cancel and delay real editor picker delegates for classes, properties and functions. */
bool FMDHarborReferencePickerTest::RunTest(const FString& Parameters)
{
	using MDHarborTests::Exact;
	using EKind = EMDHarborReferenceKind;
	const FString Path = UMDHarborReflectionTestAsset::StaticClass()->GetPathName();
	const FMDHarborReference Owner{Path, EKind::Object, FString()};
	const FMDHarborReference Property{Path, EKind::Property, TEXT("Samples")};
	const FMDHarborReference Function{Path, EKind::Function, TEXT("AddSample")};
	FText Error;
	TArray<FMDHarborReferenceInfo> Members;
	if (!TestTrue(TEXT("Find the reflected fixture's exposed members"), FMDHarborReflection::ListMembers(Path, Members, Error)))
	{
		return false;
	}

	FString Mode;
	FMDHarborReferencePicked Picked;
	int32 AssetRequests = 0;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor)
		.OnReferencePicker(FOnMDHarborReferencePicker::CreateLambda([&](const FString& Requested, FMDHarborReferencePicked Callback)
		{
			Mode = Requested;
			Picked = MoveTemp(Callback);
		}))
		.OnAssetPicker(FOnMDHarborAssetPicker::CreateLambda([&](FMDHarborAssetsPicked, bool) { ++AssetRequests; }));

	// Use the same snapshot and Markdown payload as the picker, without opening a native window.
	const auto Choose = [&](const FString& Command, const FMDHarborReference& Destination)
	{
		Picked.Unbind();
		Mode.Reset();
		const FString Before = TEXT("First\n\n") + Command + TEXT("\n\nLast");
		Editor->SetMarkdownText(Before);
		if (!TestTrue(TEXT("The slash command starts a picker"), Editor->TryApplySlashCommand(1, Command) && Picked.IsBound()))
		{
			return false;
		}
		TestTrue(TEXT("Pass the exact requested mode without a slash"), Exact(Mode, Command.Mid(1)));
		TestTrue(TEXT("Leave the query intact until confirmation"), Exact(Editor->GetMarkdownText(), Before));
		const FMDHarborReferenceInfo* Member = Members.FindByPredicate([&](const auto& Item)
		{
			return Item.Reference.Matches(Destination);
		});
		if (Destination.Kind != EKind::Object && !TestNotNull(TEXT("The requested member appears in the picker"), Member))
		{
			return false;
		}
		Picked.ExecuteIfBound(Member ? Member->Reference.Markdown() : Owner.Markdown());
		const FString Expected = TEXT("First\n\n") + Destination.Markdown() + TEXT("\n\nLast");
		TestTrue(TEXT("Only the query is replaced"), Exact(Editor->GetMarkdownText(), Expected));
		TestTrue(TEXT("The block keeps the full owner and member target"), Editor->Blocks.Num() == 3
			&& Editor->Blocks[1].Type == EMDHarborMarkdownBlockType::AssetLink
			&& Exact(Editor->Blocks[1].LinkTarget, Destination.Target()));
		Picked.ExecuteIfBound(Owner.Markdown());
		return TestTrue(TEXT("A second completion cannot replace the inserted link"), Exact(Editor->GetMarkdownText(), Expected));
	};
	FMDHarborReferenceInfo FunctionInfo;
	TArray<FMDHarborReferenceInfo> Pins;
	if (!TestTrue(TEXT("Discover the input pin"), FMDHarborReflection::Resolve(Function, FunctionInfo, Error, &Pins)
		&& Pins.Num() == 1))
	{
		return false;
	}
	Members.Append(Pins);
	if (!Choose(TEXT("/parameter"), Pins[0].Reference))
	{
		return false;
	}
	if (!Choose(TEXT("/class"), Owner) || !Choose(TEXT("/property"), Property)
		|| !Choose(TEXT("/function"), Function) || !Choose(TEXT("/reference"), Property))
	{
		return false;
	}
	TestEqual(TEXT("Reference commands bypass the ordinary asset picker"), AssetRequests, 0);

	Editor->SetMarkdownText(TEXT("/property"));
	Editor->TryApplySlashCommand(0, TEXT("/property"));
	Picked.Unbind();
	TestTrue(TEXT("Cancellation preserves the authored query"), Exact(Editor->GetMarkdownText(), TEXT("/property")));
	Editor->TryApplySlashCommand(0, TEXT("/property"));
	Editor->SetMarkdownText(TEXT("A different sheet"));
	Picked.ExecuteIfBound(Property.Markdown());
	TestTrue(TEXT("A stale callback cannot overwrite a new sheet"), Exact(Editor->GetMarkdownText(), TEXT("A different sheet")));

	Editor->SetMarkdownText(TEXT("Read these samples."));
	Editor->MarkEditingBlock(0);
	const TSharedPtr<SMDHarborTextBox> Box = Editor->ProseBox({0, INDEX_NONE});
	if (!TestTrue(TEXT("An inline target exists"), Box.IsValid()))
	{
		return false;
	}
	Box->SelectText(FTextLocation(0, 5), FTextLocation(0, 18));
	Editor->PickReference(TEXT("property"));
	Picked.ExecuteIfBound(Property.Markdown());
	TestTrue(TEXT("An inline choice preserves the selected label"),
		Exact(Editor->GetMarkdownText(), TEXT("Read [these samples](") + Property.Target() + TEXT(").")));

	Editor->SetMarkdownText(FString());
	Editor->InsertAssetBlocks({Property.Target(), Function.Target(), Property.Target(), Owner.Path});
	const TArray<FMDHarborAssetReference> Links = FMDHarborAssetLinks::Parse(Editor->GetMarkdownText());
	TestTrue(TEXT("Batch insertion deduplicates an exact member while retaining its owner and sibling"),
		Links.Num() == 3 && Exact(Links[0].Target, Property.Target()) && Exact(Links[1].Target, Function.Target())
		&& Exact(Links[2].Target, Owner.Target()));

	Editor->SetMarkdownText(TEXT("/asset"));
	Editor->TryApplySlashCommand(0, TEXT("/asset"));
	TestEqual(TEXT("Plain assets still use the multi-select picker"), AssetRequests, 1);
	Editor->SetMarkdownText(TEXT("/function"), true);
	Picked.Unbind();
	TestFalse(TEXT("Preview refuses picker commands"), Editor->TryApplySlashCommand(0, TEXT("/function")) || Picked.IsBound());

	// Exercise the same destination path used after selecting a member in the Content Browser.
	MDHarborTests::FStorage Storage;
	const TSharedRef<FMDHarborService> Service = MakeShared<FMDHarborService>(Storage.Root);
	const TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	FMDHarborSpec Spec;
	FMDHarborSheet Other;
	if (!Service->CreateSpec(FString(), TEXT("Member destinations"), Spec, {Property.Target()}) || Spec.Sheets.IsEmpty()
		|| !Service->AddSheet(Spec.Id, TEXT("Alternate page"), Other))
	{
		return false;
	}
	const FMDHarborSheet Sheet = Spec.Sheets[0];
	Window->NotifyLibraryChanged(Spec.Id);
	if (!TestTrue(TEXT("A new document appears in the library without being opened"),
		Window->SpecTreeNodes.Contains(Spec.Id) && !Window->bHasCurrentSpec))
	{
		return false;
	}
	if (!TestTrue(TEXT("An explicit page request opens a published sheet"), Window->OpenPublishedPage(Spec.Id, Sheet.Id)
		&& Window->CurrentSheetId == Sheet.Id && Window->CurrentSheetMarkdown.Contains(Property.Target())))
	{
		return false;
	}
	const TSharedPtr<SMDHarborWorkspace> OriginalEditor = Window->SheetEditor;
	TestTrue(TEXT("Reopening a clean page preserves the workspace"), Window->OpenPublishedPage(Spec.Id, Sheet.Id)
		&& Window->SheetEditor == OriginalEditor && !Window->IsEditingDocument(FString()));
	TestFalse(TEXT("A missing sheet cannot implicitly select the first page"), Window->OpenPublishedPage(Spec.Id, TEXT("Missing sheet")));
	const FString Published = TEXT("Original\n\n") + Property.Markdown();
	if (!Service->SaveSheetText(Spec.Id, Sheet, Published))
	{
		return false;
	}
	Window->NotifyLibraryChanged(Spec.Id);
	TestTrue(TEXT("A new published version refreshes the same preview"), Window->CurrentSheetId == Sheet.Id
		&& Exact(Window->CurrentSheetMarkdown, Published) && !Window->bIsEditing);

	FMDHarborSheetChoice Choice{Spec.Id, Spec.Title, Sheet.Id, Sheet.Title, true};
	Choice.Destination = Window->DescribeAssetDestination(Spec, Sheet, {Property.Target()});
	TestTrue(TEXT("The existing destination points to the precise property"), Choice.Destination->Existing
		&& Exact(Choice.Destination->Existing->Target, Property.Target()));
	Choice.Destination = Window->DescribeAssetDestination(Spec, Sheet, {Function.Target(), Function.Target()});
	if (!TestTrue(TEXT("A function is distinct from a property on the same owner"),
		!Choice.Destination->Existing && Choice.Destination->Missing == TArray<FString>{Function.Target()}))
	{
		return false;
	}
	Window->ApplyAssetDestination(Choice);
	const FString Working = Window->CurrentSheetMarkdown;
	const TArray<FMDHarborAssetHit> Hits = Window->FindAssetReferences({Function.Target()});
	if (!TestTrue(TEXT("The draft contains both distinct links and provides an exact reverse lookup"),
		Hits.Num() == 1 && Hits[0].bDraft && Exact(Hits[0].Target, Function.Target())
		&& Working.Contains(Property.Target()) && Working.Contains(Function.Target())))
	{
		return false;
	}

	const auto AppearsUnderFilter = [&Window, &Spec](const FString& Query)
	{
		Window->SetAssetFilterText(FText::FromString(Query));
		return Window->SpecTreeNodes.Contains(Spec.Id);
	};
	TestTrue(TEXT("Asset filters accept copied Markdown, owner paths and partial names in the working draft"),
		AppearsUnderFilter(Function.Markdown()) && AppearsUnderFilter(Owner.Path) && AppearsUnderFilter(TEXT("AddSam")));
	TestFalse(TEXT("A qualified name must match the complete member"), AppearsUnderFilter(Property.Target().LeftChop(1)));
	TestFalse(TEXT("Malformed member targets do not expand to owner results"), AppearsUnderFilter(Owner.Target() + TEXT("#property/")));
	TestFalse(TEXT("Ordinary body text does not match an asset-only query"), AppearsUnderFilter(TEXT("Original")));
	Window->SetAssetFilterText(FText::GetEmpty());

	const TSharedPtr<SMDHarborWorkspace> WorkingEditor = Window->SheetEditor;
	TestFalse(TEXT("Text edits do not dirty document fields"), Window->HasMetadataChanges());
	Window->OwnerTextBox->SetText(FText::FromString(TEXT("Working owner")));
	TestTrue(TEXT("A programmatic field update invalidates the clean comparison"), Window->HasMetadataChanges());
	TestTrue(TEXT("Only the active document is busy"), Window->IsEditingDocument(FString())
		&& Window->IsEditingDocument(Spec.Id) && !Window->IsEditingDocument(TEXT("Unrelated document")));
	TestFalse(TEXT("An unattended request cannot interrupt editing"), Window->OpenPublishedPage(Spec.Id, Other.Id));
	Window->NotifyLibraryChanged(Spec.Id);
	TestTrue(TEXT("A library notification preserves the active editor, text and field values"),
		Window->SheetEditor == WorkingEditor && Exact(Window->CurrentSheetMarkdown, Working)
		&& Exact(Window->OwnerTextBox->GetText().ToString(), TEXT("Working owner")));
	Window->OwnerTextBox->SetText(FText::FromString(Window->CurrentSpec.Owner));
	if (!TestFalse(TEXT("Restoring a field clears its cached change"), Window->HasMetadataChanges()))
	{
		return false;
	}
	Window->SaveDraftAndReturnToPreview();
	TestTrue(TEXT("A persisted draft never takes over a published page request"), Window->OpenPublishedPage(Spec.Id, Sheet.Id)
		&& !Window->bIsEditing && Exact(Window->CurrentSheetMarkdown, Published));
	Window->OpenAssetReference(Hits[0]);
	TestTrue(TEXT("A deliberate reverse lookup can still reach its working draft"),
		Window->bIsEditing && Exact(Window->CurrentSheetMarkdown, Working));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
