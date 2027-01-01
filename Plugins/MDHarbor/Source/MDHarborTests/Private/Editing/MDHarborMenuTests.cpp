/** @file Exercise document-aware keyboard menus with live Slate focus, selections and history. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Framework/Commands/GenericCommands.h"
#include "Framework/Commands/UICommandInfo.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Support/MDHarborRenderFixture.h"
#include "Support/MDHarborTestControls.h"
#include "UI/Controls/MDHarborTextActions.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Text/ISlateEditableTextWidget.h"
#include "Widgets/Text/SMultiLineEditableText.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborMenuTest, "MDHarbor.Slate.DocumentMenus",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

/** Drive the actual menu buttons without changing the user's system clipboard. */
bool FMDHarborMenuTest::RunTest(const FString&)
{
	using namespace MDHarborRenderTests;
	using namespace MDHarborTestControls;
	using EMode = SMDHarborWorkspace::EMode;
	FSlateApplication& Slate = FSlateApplication::Get();
	if (!Slate.IsRenderingOffScreen() || !FParse::Param(FCommandLine::Get(), TEXT("MDHarborTestRendering")))
	{
		AddInfo(TEXT("Pass -RenderOffscreen -MDHarborTestRendering to exercise field menus."));
		return true;
	}

	FString Folder;
	if (!BeginCapture(Folder, TEXT("menu gallery")))
	{
		return false;
	}
	const TSharedRef<SMDHarborWorkspace> Workspace = SNew(SMDHarborWorkspace);
	const TSharedRef<SWindow> Host = SNew(SWindow).ClientSize(FVector2f(940.f, 740.f))
		.AutoCenter(EAutoCenter::None).ScreenPosition(FVector2f(84.f, 68.f))
		.AdjustInitialSizeAndPositionForDPIScale(false).CreateTitleBar(false)[Workspace];
	Slate.AddWindow(Host);
	ON_SCOPE_EXIT
	{
		Slate.DismissAllMenus();
		Host->SetContent(SNullWidget::NullWidget);
		Slate.DestroyWindowImmediately(Host);
	};
	const FString Original = TEXT("Bridge plans\n\nDelivery date");
	Workspace->Open(Original, FString(), false);
	const FGenericCommands& Commands = FGenericCommands::Get();
	const auto Paint = [&]() { return Draw(Host, FString(), FString()); };
	const auto Key = [](FKey Code, bool bShift = false)
	{
		const FModifierKeysState Modifiers(bShift, false, false, false, false, false, false, false, false);
		return FKeyEvent(Code, Modifiers, 0, false, 0, 0);
	};
	const auto Open = [&](const TSharedPtr<SMDHarborTextBox>& Field, const TCHAR* Name) -> TSharedPtr<SWidget>
	{
		if (!Field)
		{
			return {};
		}
		Paint();
		Slate.SetKeyboardFocus(Field);
		Field->SelectText(FTextLocation(0, 0), FTextLocation(0, 6));
		Paint();
		if (!Field->OnPreviewKeyDown(Field->GetCachedGeometry(), Key(EKeys::F10, true)).IsEventHandled())
		{
			return {};
		}
		Paint();
		Paint();
		if (!Draw(Host, Folder, Name))
		{
			return {};
		}
		return FindControl<SWidget>(Host, NAME_None, TEXT("SMDHarborMenu"));
	};
	const auto Type = [&](FKey Code)
	{
		return Workspace->OnPreviewKeyDown(Workspace->GetCachedGeometry(), Key(Code)).IsEventHandled();
	};
	const auto GetBox = [&]()
	{
		Workspace->Blocks->MarkEditingBlock(0, INDEX_NONE);
		return Workspace->Blocks->ProseBox({0, INDEX_NONE});
	};

	// Keep the opening selection intact for navigation and ignore stale buttons.
	const TSharedPtr<SMDHarborTextBox> Initial = GetBox();
	if (!TestTrue(TEXT("Visual prose uses the workspace commands"), Initial && Initial->DocumentActions))
	{
		return false;
	}
	// Disabling the native context applies equally to the mouse and keyboard.
	Paint();
	Slate.SetKeyboardFocus(Initial);
	Initial->SetAllowContextMenu(false);
	Initial->OnPreviewKeyDown(Initial->GetCachedGeometry(), Key(EKeys::F10, true));
	TestFalse(TEXT("Shift+F10 respects the field's context menu policy"), Slate.AnyMenusVisible());
	Initial->SetAllowContextMenu(true);
	const TSharedPtr<SWidget> First = Open(Initial, TEXT("TextMenu"));
	if (!TestTrue(TEXT("Shift+F10 opens the custom menu in the document window"), First.IsValid()))
	{
		return false;
	}
	Workspace->Blocks->PositionSelectionTools(Workspace->Blocks->GetCachedGeometry());
	TestTrue(TEXT("Context menu replaces the floating text tools while open"), Initial->HasOpenTextMenu()
		&& !Workspace->Blocks->SelectionTools->GetVisibility().IsVisible());
	TestTrue(TEXT("Confirming without a row cannot insert a newline or commit a form"),
		Type(EKeys::Enter) && Slate.AnyMenusVisible() && Workspace->GetMarkdownText() == Original);
	const TSharedPtr<SButton> Remove = FindCommand(First.ToSharedRef(), Commands.Delete->GetLabel());
	const TSharedPtr<SButton> UndoEmpty = FindCommand(First.ToSharedRef(), Commands.Undo->GetLabel());
	TestTrue(TEXT("Visual menu has selection-dependent delete and document undo"), Remove && Remove->IsEnabled()
		&& UndoEmpty && !UndoEmpty->IsEnabled());
	TestTrue(TEXT("Menu navigation preserves the text selection"), Type(EKeys::Down) && Type(EKeys::End)
		&& Type(EKeys::Home) && Initial->GetSelectedText().ToString() == TEXT("Bridge"));
	Initial->SelectText(FTextLocation(0, 1), FTextLocation(0, 6));
	if (Remove)
	{
		Remove->SimulateClick();
	}
	TestEqual(TEXT("A changed selection start cannot retarget delete"), Workspace->GetMarkdownText(), Original);
	TestTrue(TEXT("Escape leaves text selected"), Type(EKeys::Escape) && !Slate.AnyMenusVisible()
		&& Initial->GetSelectedText().ToString() == TEXT("ridge"));

	// Inject a local link action instead of writing a URL into the OS clipboard.
	const TSharedRef<FMDHarborTextActions> Actions = MakeShared<FMDHarborTextActions>(*Initial->DocumentActions);
	Actions->HasMedia = FCanExecuteAction::CreateLambda([]() { return true; });
	Actions->Paste = FOnClicked::CreateLambda([Weak = Workspace->Blocks.ToWeakPtr()]()
	{
		if (const TSharedPtr<SMDHarborMarkdownEditor> Editor = Weak.Pin())
		{
			Editor->PasteLinkOverSelection(TEXT("https://example.invalid/bridge"));
		}
		return FReply::Handled();
	});
	Initial->DocumentActions = Actions;
	const TSharedPtr<SWidget> WithPaste = Open(Initial, TEXT("SelectionMenu"));
	if (!WithPaste)
	{
		return false;
	}
	const TSharedPtr<SButton> Paste = FindCommand(WithPaste.ToSharedRef(), Commands.Paste->GetLabel());
	if (!TestTrue(TEXT("A workspace paste command is available"), Paste && Paste->IsEnabled()))
	{
		return false;
	}
	Paste->SimulateClick();
	const FString Linked = Workspace->GetMarkdownText();
	TestTrue(TEXT("Context paste links the selected word in one change"),
		Linked.Contains(TEXT("[Bridge](")) && Linked.Contains(TEXT("example.invalid/bridge")) && Workspace->Document.CanUndo());

	// Undo from raw source and redo from a new visual field, crossing widget lifetimes.
	Workspace->Switch(EMode::Source);
	const TSharedPtr<SWidget> SourceMenu = Open(Workspace->SourceBox, TEXT("SourceMenu"));
	if (!TestTrue(TEXT("Source uses the custom menu"), SourceMenu.IsValid()))
	{
		return false;
	}
	const TSharedPtr<SButton> Undo = FindCommand(SourceMenu.ToSharedRef(), Commands.Undo->GetLabel());
	if (!TestTrue(TEXT("Source can undo a visual edit"), Undo && Undo->IsEnabled()))
	{
		return false;
	}
	Undo->SimulateClick();
	TestTrue(TEXT("Undo restores the exact source once"), Workspace->GetMarkdownText() == Original
		&& !Workspace->Document.CanUndo() && Workspace->Document.CanRedo());
	Workspace->Switch(EMode::Blocks);
	const TSharedPtr<SWidget> RedoMenu = Open(GetBox(), TEXT("HistoryMenu"));
	if (!RedoMenu)
	{
		return false;
	}
	const TSharedPtr<SButton> Redo = FindCommand(RedoMenu.ToSharedRef(), Commands.Redo->GetLabel());
	if (!TestTrue(TEXT("Redo is available on a new field"), Redo && Redo->IsEnabled()))
	{
		return false;
	}
	TestTrue(TEXT("End and Enter execute the last available history action"), Type(EKeys::End) && Type(EKeys::Enter)
		&& Workspace->GetMarkdownText() == Linked && !Workspace->Document.CanRedo());

	// An old source popup may still hold a valid text widget after a document switch.
	Workspace->Switch(EMode::Source);
	const TSharedPtr<SWidget> Stale = Open(Workspace->SourceBox, TEXT("BeforeSwitch"));
	if (!Stale)
	{
		return false;
	}
	const TSharedPtr<SButton> OldDelete = FindCommand(Stale.ToSharedRef(), Commands.Delete->GetLabel());
	Workspace->Open(Original, FString(), false);
	Workspace->Switch(EMode::Source);
	Workspace->SourceBox->SelectText(FTextLocation(0, 0), FTextLocation(0, 6));
	if (OldDelete)
	{
		OldDelete->SimulateClick();
	}
	TestTrue(TEXT("A menu cannot modify another document at the same offsets"),
		OldDelete && Workspace->GetMarkdownText() == Original && !Workspace->Document.CanUndo());
	Slate.DismissAllMenus();
	Workspace->SetReadOnly(true);
	Workspace->Switch(EMode::Source);
	const TSharedPtr<SWidget> Reading = Open(Workspace->SourceBox, TEXT("ReadOnlyMenu"));
	TestTrue(TEXT("Read-only source offers copy without write commands"), Reading
		&& FindCommand(Reading.ToSharedRef(), Commands.Copy->GetLabel())
		&& !FindCommand(Reading.ToSharedRef(), Commands.Cut->GetLabel())
		&& !FindCommand(Reading.ToSharedRef(), Commands.Delete->GetLabel())
		&& !FindCommand(Reading.ToSharedRef(), Commands.Paste->GetLabel()));
	Slate.DismissAllMenus();

	// Use the same Slate interface that a right click invokes. Both letters look identical.
	Workspace->Open(TEXT("A[A](https://example.invalid)"), FString(), false);
	Workspace->Switch(EMode::Blocks);
	const TSharedPtr<SMDHarborTextBox> Repeated = GetBox();
	if (!Repeated)
	{
		return false;
	}
	Paint();
	Slate.SetKeyboardFocus(Repeated);
	Repeated->SelectText(FTextLocation(0, 0), FTextLocation(0, 1));
	const TSharedPtr<SMultiLineEditableText> Control = FindControl<SMultiLineEditableText>(Repeated.ToSharedRef(), NAME_None, TEXT("SMultiLineEditableText"));
	if (!TestTrue(TEXT("Locate the field's Slate input"), Control.IsValid()))
	{
		return false;
	}
	const TSharedPtr<SWidget> MouseMenu = static_cast<const ISlateEditableTextWidget&>(*Control).BuildContextMenuContent();
	if (!TestTrue(TEXT("Native context callbacks yield plugin menus"), MouseMenu && MouseMenu->GetType() == TEXT("SMDHarborMenu")))
	{
		return false;
	}
	MouseMenu->SlatePrepass(1.f);
	const TSharedPtr<SButton> DeleteFirst = FindCommand(MouseMenu.ToSharedRef(), Commands.Delete->GetLabel());
	if (!DeleteFirst)
	{
		return false;
	}
	DeleteFirst->SimulateClick();
	TestTrue(TEXT("Deleting the first visible letter keeps the second letter's link"),
		Workspace->GetMarkdownText() == TEXT("[A](https://example.invalid)") && !Workspace->Blocks->PendingNativeEdit.Box.IsValid());
	return true;
}

#endif
