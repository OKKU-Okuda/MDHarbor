/** @file Exercise complete code-language edits without changing desktop focus or opening a native menu. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Documents/MDHarborDocument.h"
#include "Extensions/MDHarborExtensions.h"
#include "InputCoreTypes.h"
#include "Markdown/MDHarborCodeBlockTypes.h"
#include "Misc/AutomationTest.h"
#include "Support/MDHarborTestControls.h"
#include "UI/Controls/SMDHarborTextBox.h"
#include "UI/Editor/Input/MDHarborCodeLanguageInput.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Layout/SBox.h"

namespace MDHarborCodeLanguageTestsPrivate
{
	/** Locate the actual editable control while treating renderer subtrees as opaque. */
	static TSharedPtr<SEditableTextBox> FindField(const TSharedRef<SWidget>& Widget)
	{
		if (Widget->GetTag() == TEXT("MDHarbor.CodeLanguage"))
		{
			return StaticCastSharedRef<SEditableTextBox>(Widget);
		}
		if (Widget->GetMetaData<FMDHarborPreviewMetadata>())
		{
			return {};
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			if (const TSharedPtr<SEditableTextBox> Field = FindField(Children->GetChildAt(Index)))
			{
				return Field;
			}
		}
		return {};
	}

	/** Model a command shortcut without pressing keys on a user's computer. */
	static FKeyEvent Shortcut(FKey Key)
	{
		return FKeyEvent(Key, FModifierKeysState(false, false, true, false, false, false, false, false, false), 0, false, 0, 0);
	}
}

/** Validate typing, cancellation and switching between a diagram and plain code. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborCodeLanguageTest, "MDHarbor.Slate.Input.CodeLanguage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Reuse the real editor, history model, preview slot and keyboard routing without synthesizing OS input. */
bool FMDHarborCodeLanguageTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborCodeLanguageTestsPrivate;
	// The picker and preview translate category names without translating the stored fence or specific dialects.
	TArray<MDHarborMarkdownEditor::FMDHarborCodeBlockLanguageOption> Languages;
	MDHarborMarkdownEditor::FMDHarborCodeBlockTypeRegistry::Get().GetLanguageOptions(Languages);
	const TSharedRef<SMDHarborMarkdownEditor> Reader = SNew(SMDHarborMarkdownEditor);
	const auto CheckLabel = [&](const FString& Token, const FText& Label, bool bInPicker)
	{
		if (bInPicker)
		{
			TestTrue(TEXT("The picker keeps its stable ID alongside the localized label"),
				Languages.ContainsByPredicate([&](const MDHarborMarkdownEditor::FMDHarborCodeBlockLanguageOption& Language)
				{
					return Language.LanguageId == Token && Language.DisplayName.EqualTo(Label);
				}));
		}
		const FString Fence = TEXT("~~~") + Token + TEXT("\nraw\n~~~");
		Reader->SetMarkdownText(Fence, true);
		const TSharedPtr<STextBlock> Header = MDHarborTestControls::FindControl<STextBlock>(
			Reader, TEXT("MDHarbor.Code.Header"), TEXT("STextBlock"));
		TestTrue(TEXT("The read-only header keeps the display label separate from the original Markdown"),
			Header && Header->GetText().ToString().Contains(Label.ToString(), ESearchCase::CaseSensitive)
			&& Reader->GetMarkdownText().Equals(Fence, ESearchCase::CaseSensitive));
	};
	CheckLabel(TEXT("text"), NSLOCTEXT("MDHarborCode", "PlainText", "Text"), true);
	CheckLabel(TEXT("shell"), NSLOCTEXT("MDHarborCode", "Shell", "Shell"), true);
	CheckLabel(TEXT("shader"), NSLOCTEXT("MDHarborCode", "Shader", "Shader"), true);
	CheckLabel(TEXT("bash"), INVTEXT("bash"), false);
	CheckLabel(TEXT("hlsl"), INVTEXT("hlsl"), false);
	CheckLabel(TEXT("custom-code"), INVTEXT("custom-code"), false);
	const FString Body = TEXT("flowchart LR\n    A[日本語] --> B");
	const FString Rest = TEXT(":Plan.mmd\n") + Body + TEXT("\n~~~");
	const FString Original = TEXT("~~~mermaid") + Rest;
	FMDHarborDocument History;
	History.Open(Original);
	int32 Changes = 0;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&](const FString& Value)
		{
			History.Edit(Value, double(++Changes), true);
		}));
	Editor->SetMarkdownText(Original, false, Original.Find(TEXT("flowchart")));
	const TSharedPtr<SEditableTextBox> Field = FindField(Editor);
	const TSharedPtr<SMDHarborTextBox> Source = Editor->ProseBox({0, INDEX_NONE});
	const uint32 Generation = Editor->WidgetGeneration;
	if (!TestTrue(TEXT("The focused block has two independent text boxes"), Field && Source))
	{
		return false;
	}

	// The first keystroke used to remove the language field and route subsequent text into the body.
	const FKeyEvent Undo = Shortcut(EKeys::Z);
	const FKeyEvent Save = Shortcut(EKeys::S);
	Field->SetText(FText::FromString(TEXT("p")));
	const TSharedPtr<FMDHarborCodeLanguageInput> Input = Editor->PendingCodeLanguage.Pin();
	if (!TestTrue(TEXT("The first letter keeps the current preview and field alive"),
		Input && Input->Field.Pin() == Field && Input->Preview.IsValid() && Input->OnSourceChanged.IsBound()))
	{
		return false;
	}
	Field->SetText(FText::FromString(TEXT("python")));
	TestTrue(TEXT("Local undo, drafts and Markdown remain independent during typing"),
		!Editor->PrepareForEditorCommand(&Undo) && History.GetText() == Original && !History.CanUndo()
		&& Editor->WidgetGeneration == Generation && Source->GetText().ToString() == Body && Changes == 0);
	Editor->CommitCodeLanguage(FText::GetEmpty(), ETextCommit::OnCleared, Input.ToSharedRef());
	TestTrue(TEXT("Escape restores the accepted name without creating history"),
		Field->GetText().ToString() == TEXT("mermaid") && Changes == 0 && !Editor->PendingCodeLanguage.IsValid());

	Field->SetText(FText::FromString(TEXT("python")));
	Editor->CommitCodeLanguage(Field->GetText(), ETextCommit::OnEnter, Input.ToSharedRef());
	Editor->CommitCodeLanguage(Field->GetText(), ETextCommit::OnUserMovedFocus, Input.ToSharedRef());
	const FString Python = TEXT("~~~python") + Rest;
	TestTrue(TEXT("Enter followed by focus loss commits one header and collapses only this preview"),
		Changes == 1 && History.GetText() == Python && !Input->OnSourceChanged.IsBound()
		&& Input->Preview.Pin()->GetVisibility() == EVisibility::Collapsed
		&& Editor->ProseBox({0, INDEX_NONE}) == Source && Editor->WidgetGeneration == Generation);
	int32 Offset = 0;
	TestTrue(TEXT("Undo and redo treat the entire language as a single history item"),
		History.Undo(Offset) && History.GetText() == Original && !History.CanUndo()
		&& History.Redo(Offset) && History.GetText() == Python);

	Field->SetText(FText::FromString(TEXT("m")));
	Field->SetText(FText::FromString(TEXT("mmd")));
	Editor->CommitCodeLanguage(Field->GetText(), ETextCommit::OnUserMovedFocus, Input.ToSharedRef());
	TestTrue(TEXT("Focus loss installs the alias without replacing the source editor"),
		Changes == 2 && History.GetText() == TEXT("~~~mmd") + Rest && Input->OnSourceChanged.IsBound()
		&& Input->Preview.Pin()->GetVisibility() == EVisibility::Visible && Editor->ProseBox({0, INDEX_NONE}) == Source);
	// A menu selects the complete name directly without an intermediate typing callback.
	Editor->CommitCodeLanguage(FText::FromString(TEXT("cpp")), ETextCommit::OnEnter, Input.ToSharedRef());
	TestTrue(TEXT("A direct choice synchronizes the text field and preview exactly once"),
		Changes == 3 && Field->GetText().ToString() == TEXT("cpp") && !Input->OnSourceChanged.IsBound());
	Field->SetText(FText::FromString(TEXT("mermaid")));
	TestTrue(TEXT("Save includes the pending name before the host reads the sheet"),
		Editor->PrepareForEditorCommand(&Save) && Editor->PrepareForEditorCommand()
		&& Changes == 4 && History.GetText() == Original && Input->OnSourceChanged.IsBound());
	Source->SetText(FText::FromString(Body + TEXT("\nB --> C")));
	TestTrue(TEXT("The original text field sends later edits through the current preview"),
		Changes == 5 && Editor->Blocks[0].Text == Body + TEXT("\nB --> C") && Editor->WidgetGeneration == Generation);

	// Emulate page navigation or history restoration while a delayed text callback is still held.
	Field->SetText(FText::FromString(TEXT("uncommitted")));
	Editor->SetMarkdownText(Python, false, Python.Find(TEXT("flowchart")));
	Field->SetText(FText::FromString(TEXT("stale")));
	Editor->CommitCodeLanguage(Field->GetText(), ETextCommit::OnEnter, Input.ToSharedRef());
	TestTrue(TEXT("An obsolete header can never change the replacement page"),
		Changes == 5 && !Editor->PendingCodeLanguage.IsValid() && Editor->GetMarkdownText() == Python);

	// Switching a non-focusable control may not send a focus-loss commit before the source is captured.
	const TSharedRef<SMDHarborWorkspace> Workspace = SNew(SMDHarborWorkspace);
	Workspace->Open(Original, FString(), false, Original.Find(TEXT("flowchart")));
	const TSharedPtr<SEditableTextBox> Header = FindField(Workspace);
	if (!TestTrue(TEXT("A focused header exists in the workspace"), Header.IsValid()))
	{
		return false;
	}
	Header->SetText(FText::FromString(TEXT("python")));
	Workspace->SetReadOnly(true);
	TestTrue(TEXT("Leaving editing mode accepts the pending language exactly once"), Workspace->GetMarkdownText() == Python);
	// A renderer can disappear before the author changes its language to another plain code type.
	const TSharedPtr<SEditableTextBox> CurrentField = FindField(Editor);
	if (!CurrentField)
	{
		return false;
	}
	FMDHarborExtension Extension;
	Extension.Id = TEXT("Tests.LanguageSwitch");
	FMDHarborFenceRenderer& Renderer = Extension.Renderers.AddDefaulted_GetRef();
	Renderer.Language = TEXT("mdh-transient");
	Renderer.CreatePreview = [](const TAttribute<FString>&) -> TSharedPtr<SWidget> { return SNew(SBox); };
	const FDelegateHandle Handle = FMDHarborExtensions::Register(MoveTemp(Extension));
	if (!Handle.IsValid())
	{
		return false;
	}
	CurrentField->SetText(INVTEXT("mdh-transient"));
	const TSharedPtr<FMDHarborCodeLanguageInput> Transient = Editor->PendingCodeLanguage.Pin();
	const bool bAttached = Transient && Editor->PrepareForEditorCommand() && Transient->OnSourceChanged.IsBound();
	const bool bRemoved = FMDHarborExtensions::Unregister(Handle);
	if (!TestTrue(TEXT("A temporary provider was attached then removed"), bAttached && bRemoved))
	{
		return false;
	}
	CurrentField->SetText(INVTEXT("python"));
	TestTrue(TEXT("Changing away from an unloaded language removes the duplicate fallback and keeps the source"),
		Editor->PrepareForEditorCommand() && !Transient->OnSourceChanged.IsBound() && Transient->Preview.IsValid()
		&& Transient->Preview.Pin()->GetVisibility() == EVisibility::Collapsed && Editor->GetMarkdownText() == Python);

	// A slash command queues focus. User input in the same frame supersedes that request.
	const TSharedRef<SMDHarborMarkdownEditor> NewFence = SNew(SMDHarborMarkdownEditor);
	NewFence->SetMarkdownText(Original, false, Original.Find(TEXT("flowchart")));
	const TSharedPtr<SMDHarborTextBox> Code = NewFence->ProseBox({0, INDEX_NONE});
	if (!TestTrue(TEXT("The new fence has a source field"), Code.IsValid()))
	{
		return false;
	}
	NewFence->PendingFocusBlockIndex = 0;
	NewFence->PendingFocusMultiLineTextBox = Code;
	Code->SelectAllText();
	Code->InsertTextAtCursor(TEXT("flowchart LR\n    A --> B"));
	TestFalse(TEXT("Early input supersedes the initial caret"), NewFence->PendingFocusMultiLineTextBox.IsValid());
	NewFence->FocusPendingTextBox(0., 0.f);
	Code->InsertTextAtCursor(TEXT("\n    B --> C"));
	TestTrue(TEXT("The next line is appended after the deferred tick"),
		NewFence->GetMarkdownText().Contains(TEXT("flowchart LR\n    A --> B\n    B --> C")));
	return true;
}

#endif
