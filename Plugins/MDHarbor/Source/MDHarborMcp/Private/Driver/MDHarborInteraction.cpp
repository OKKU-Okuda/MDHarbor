/** @file MDHarborInteraction.cpp
 * Create a self-contained real document window and expose JSON state for assertions.
 */
#include "Driver/MDHarborInteraction.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Text/SlateTextLayout.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Storage/MDHarborService.h"
#include "Toolset/MDHarborMcpContext.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SWindow.h"

namespace MDHarborFixturesPrivate
{
	/** Use fixed examples so a fixture cannot resolve a user-supplied path or link. */
	static const TMap<FString, FString>& Examples()
	{
		static const TMap<FString, FString> Items = {
			{TEXT("blank"), FString()},
			{TEXT("paragraph"), TEXT("Production notes\n\nDeliver a crate.")},
			{TEXT("table"), TEXT("| Part | Input | Output | Time |\n| --- | --- | --- | --- |\n| Box | Cut | Board | 2 |\n| Cart | Fit | Wheel | 4 |\n| Paint | Mix | Coat | 6 |\n|  |  |  |  |")},
			{TEXT("bullets"), TEXT("- Frame\n- Panel\n- Handle\n- Seal")},
			{TEXT("numbered"), TEXT("1. Gather\n2. Build\n3. Deliver")},
			{TEXT("tasks"), TEXT("- [ ] Gather\n- [x] Build\n- [ ] Deliver")},
			{TEXT("mermaid"), TEXT("```mermaid\nflowchart LR\n  A[Gather] --> B[Build]\n  B --> C[Deliver]\n```")},
			{TEXT("mixed"), TEXT("# Assembly\n\nOperations\n\n- Gather\n- Build\n- Deliver\n\n| Part | Units |\n| --- | --- |\n| Panel | 2 |\n| Wheel | 4 |")}
		};
		return Items;
	}
}

/** Create an isolated editor interaction session. */
FMDHarborInteraction::FMDHarborInteraction()
	: Token(FGuid::NewGuid().ToString(EGuidFormats::Digits))
	, ScratchParent(FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("MDHarborChecks")))
	, Root(ScratchParent / Token)
{
}

/** Release pending input and widgets before removing this session's private folder. */
FMDHarborInteraction::~FMDHarborInteraction()
{
	if (Preedit && FSlateApplication::IsInitialized())
	{
		FString Ignored;
		ContinuePreedit(TEXT("imecancel"), FString(), Ignored);
	}
	if (Host && FSlateApplication::IsInitialized())
	{
		Host->SetContent(SNullWidget::NullWidget);
		if (Host->GetNativeWindow())
		{
			Host->RequestDestroyWindow();
		}
	}
	Host.Reset();
	Window.Reset();
	if (bOwnsRoot && FPaths::GetCleanFilename(Root) == Token && FPaths::IsUnderDirectory(Root, ScratchParent))
	{
		IFileManager::Get().DeleteDirectory(*Root, false, true);
	}
}

/** Mirror normal selection and edit entry. A visible host is optional for visual inspection. */
bool FMDHarborInteraction::Start(const FString& Fixture, bool bShowWindow, FString& Error)
{
	const FString* Body = Fixture.Len() <= 32 ? MDHarborFixturesPrivate::Examples().Find(Fixture.ToLower()) : nullptr;
	if (!Body || !FSlateApplication::IsInitialized())
	{
		Error = Body ? TEXT("Slate is not running.") : TEXT("Unknown fixture. Call Describe for the list.");
		return false;
	}

	IFileManager& Files = IFileManager::Get();
	if (Files.DirectoryExists(*Root) || !Files.MakeDirectory(*Root, true))
	{
		Error = TEXT("Could not reserve private storage.");
		return false;
	}
	bOwnsRoot = true;
	const TSharedRef<FMDHarborService> Service = MakeShared<FMDHarborService>(Root);
	FMDHarborSpec Spec;
	if (!Service->EnsureStorage() || !Service->CreateSpec(FString(), TEXT("Interaction check"), Spec)
		|| Spec.Sheets.IsEmpty() || !Service->SaveSheetText(Spec.Id, Spec.Sheets[0], *Body))
	{
		Error = TEXT("Could not create the verification document.");
		return false;
	}
	// The next action can inspect a newly opened sheet within the same synchronous MCP batch.
	Window = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	Window->SelectSpecById(Spec.Id);
	Window->EnterEditMode();
	if (!Window->SheetEditor || !Window->bIsEditing || Window->bSheetLoadFailed)
	{
		Error = TEXT("Could not enter edit mode.");
		return false;
	}
	Window->SheetEditor->Switch(SMDHarborWorkspace::EMode::Blocks);
	ConstrainCallbacks();

	// Normal automation has no native host and never drives the physical mouse.
	if (bShowWindow)
	{
		Host = SNew(SWindow)
			.Title(NSLOCTEXT("MDHarborVerification", "Window", "MDHarbor | Verification"))
			.AutoCenter(EAutoCenter::PrimaryWorkArea)
			.ClientSize(FVector2D(1120.f, 740.f))
			.ActivationPolicy(EWindowActivationPolicy::Never)
			.FocusWhenFirstShown(false)
			.SupportsMinimize(false)
			[ Window.ToSharedRef() ];
		// The host exists to paint a preview. All interactions still arrive via the driver.
		Host->SetAcceptsInput(false);
		FSlateApplication::Get().AddWindow(Host.ToSharedRef(), true);
		bVisible = true;
	}
	return true;
}

/** Library integration tests must never fall back to real project storage on a bad token. */
TSharedPtr<FMDHarborService> FMDHarborInteraction::GetService() const
{
	return Window ? Window->Service : nullptr;
}

/** Neutralize launchers in both the document and the current child before any preview-key handler runs. */
void FMDHarborInteraction::ConstrainCallbacks() const
{
	const auto Restrict = [](const TSharedPtr<SMDHarborMarkdownEditor>& Editor)
	{
		if (!Editor)
		{
			return;
		}
		Editor->OnAssetPicker.Unbind();
		Editor->OnReferencePicker.Unbind();
		Editor->OnSheetPicker.Unbind();
		Editor->OnImageInsertRequested.Unbind();
		Editor->OnLinkOpenRequested.Unbind();
		Editor->OnLinkBrowseRequested.Unbind();
	};
	const TSharedPtr<SMDHarborMarkdownEditor>& Editor = Window->SheetEditor->Blocks;
	Restrict(Editor);
	Restrict(Editor->ActiveCellEditor.Pin());
}

/** Keep nested cell text routing independent of table selection commands. */
TSharedPtr<SMDHarborMarkdownEditor> FMDHarborInteraction::GetInputEditor() const
{
	const TSharedPtr<SMDHarborMarkdownEditor>& Editor = Window->SheetEditor->Blocks;
	if (const TSharedPtr<SMDHarborMarkdownEditor> Child = Editor->ActiveCellEditor.Pin())
	{
		return Child;
	}
	return Editor;
}

/** Present stable attachment targets while preserving the original in-memory document. */
FString FMDHarborInteraction::PublicText(const FString& Text) const
{
	if (!ImageDrops || Root.IsEmpty())
	{
		return Text;
	}
	FString Result = Text.Replace(*Root, TEXT("fixture:"), ESearchCase::IgnoreCase);
	const FString NativeRoot = Root.Replace(TEXT("/"), TEXT("\\"));
	Result.ReplaceInline(*NativeRoot, TEXT("fixture:"), ESearchCase::IgnoreCase);
	return Result;
}

/** Report the post-action state and cursor owner without reading any other specification. */
TSharedRef<FJsonObject> FMDHarborInteraction::Inspect() const
{
	const TSharedRef<FJsonObject> State = MakeShared<FJsonObject>();
	const TSharedPtr<SMDHarborWorkspace>& Workspace = Window->SheetEditor;
	const TSharedPtr<SMDHarborMarkdownEditor>& Editor = Workspace->Blocks;
	const TSharedPtr<SMDHarborMarkdownEditor> Input = GetInputEditor();
	const FMDHarborSheet* Sheet = Window->FindSheetById(Window->CurrentSheetId);
	const FString& Markdown = Workspace->GetMarkdownText();
	constexpr int32 ResponseLimit = 65536;
	State->SetBoolField(TEXT("ok"), true);
	State->SetStringField(TEXT("session"), Token);
	State->SetNumberField(TEXT("actions"), OperationCount);
	State->SetBoolField(TEXT("visible"), bVisible && Host && Host->IsVisible());
	State->SetBoolField(TEXT("editing"), Window->bIsEditing);
	State->SetBoolField(TEXT("dirty"), Window->HasEditableChanges());
	State->SetBoolField(TEXT("draft"), Window->bCurrentSheetHasDraft || Window->bDraftPending);
	const FString Exposed = PublicText(Markdown);
	State->SetStringField(TEXT("markdown"), MDHarborMcp::BoundedPrefix(Exposed, ResponseLimit));
	State->SetBoolField(TEXT("truncated"), Exposed.Len() > ResponseLimit);
	State->SetNumberField(TEXT("characters"), Markdown.Len());
	State->SetStringField(TEXT("documentId"), Window->CurrentSpec.Id);
	State->SetStringField(TEXT("sheetId"), Window->CurrentSheetId);
	State->SetStringField(TEXT("sheet"), Sheet ? Sheet->Title : FString());
	State->SetNumberField(TEXT("sheets"), Window->CurrentSpec.Sheets.Num());
	State->SetNumberField(TEXT("blocks"), Editor->Blocks.Num());
	State->SetNumberField(TEXT("block"), Editor->ActiveBlockIndex);
	State->SetNumberField(TEXT("item"), Input->ActiveLineIndex);
	State->SetNumberField(TEXT("inputBlock"), Input->ActiveBlockIndex);
	State->SetNumberField(TEXT("imageDrops"), ImageDrops);
	State->SetNumberField(TEXT("draftAttachments"), Window->CurrentDraftAttachments.Num());
	State->SetNumberField(TEXT("sheetIndex"), Window->CurrentSpec.Sheets.IndexOfByPredicate(
		[this](const auto& Entry) { return Entry.Id == Window->CurrentSheetId; }));
	TArray<TSharedPtr<FJsonValue>> Titles;
	for (const FMDHarborSheet& Entry : Window->CurrentSpec.Sheets)
	{
		Titles.Add(MakeShared<FJsonValueString>(Entry.Title));
	}
	State->SetArrayField(TEXT("sheetTitles"), Titles);
	State->SetBoolField(TEXT("imeActive"), Preedit.IsSet());
	State->SetStringField(TEXT("imeCandidate"), Preedit ? Preedit->Candidate : FString());
	State->SetBoolField(TEXT("imeIsolated"), !Preedit || Preedit->Document.Equals(Markdown, ESearchCase::CaseSensitive));
	// Compare the visible input buffers with serialized Markdown. A pending slash query lives only in Slate.
	// Limit the sample to two blocks so a long document never triggers a whole-page layout pass.
	TArray<TSharedPtr<FJsonValue>> Prose;
	for (int32 Index = 0; Index < FMath::Min(2, Input->Blocks.Num()); ++Index)
	{
		const TSharedPtr<SMDHarborTextBox> Field = Input->ProseBox({Index, INDEX_NONE});
		if (!Field || !Field->EditableText)
		{
			continue;
		}
		const TSharedPtr<FSlateTextLayout> Layout = Field->VisualLayout.Pin();
		if (!Layout)
		{
			continue;
		}

		const TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
		Row->SetNumberField(TEXT("block"), Index);
		Row->SetNumberField(TEXT("characters"), Field->GetText().ToString().Len());
		Row->SetNumberField(TEXT("initialFontSize"), Layout->GetDefaultTextStyle().Font.Size);
		// A hidden field never gets a window prepass. Measure just this leaf at unit scale, outside IME.
		if (!bVisible && !Preedit)
		{
			Field->EditableText->SlatePrepass(1.f);
		}
		Row->SetNumberField(TEXT("fontSize"), Layout->GetDefaultTextStyle().Font.Size);
		Row->SetNumberField(TEXT("lineHeight"), Layout->GetLineHeightPercentage());
		const TArray<FTextLayout::FLineView>& Views = Layout->GetLineViews();
		Row->SetNumberField(TEXT("firstLineHeight"), Views.IsEmpty() ? 0.f : Views[0].Size.Y);
		Prose.Add(MakeShared<FJsonValueObject>(Row));
	}
	State->SetArrayField(TEXT("prose"), Prose);
	State->SetNumberField(TEXT("zoomPercent"), Workspace->GetZoomPercent());
	InspectTable(State);
	State->SetBoolField(TEXT("cellEditing"), Input != Editor);
	State->SetBoolField(TEXT("slashOpen"), Input->bSlashCommandMenuOpen);
	State->SetNumberField(TEXT("slashOptions"), Input->SlashCommandOptions.Num());
	const int32 Selected = Input->SlashCommandSelectedIndex;
	State->SetStringField(TEXT("slashCommand"), Input->bSlashCommandMenuOpen && Input->SlashCommandOptions.IsValidIndex(Selected)
		? Input->SlashCommandOptions[Selected].Command : FString());
	State->SetBoolField(TEXT("canUndo"), Workspace->Document.CanUndo());
	State->SetBoolField(TEXT("canRedo"), Workspace->Document.CanRedo());
	State->SetNumberField(TEXT("matches"), Workspace->Matches.Num());
	if (Editor->Blocks.ContainsByPredicate([](const auto& Block)
	{
		return Block.Type == EMDHarborMarkdownBlockType::CodeBlock;
	}))
	{
		InspectDiagrams(State);
	}
	return State;
}
