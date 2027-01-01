/** @file Test reference title editing through the real text field, without injecting desktop input. */
#if WITH_DEV_AUTOMATION_TESTS

#include "GenericPlatform/ITextInputMethodSystem.h"
#include "InputCoreTypes.h"
#include "Integrations/References/MDHarborReflection.h"
#include "Misc/AutomationTest.h"
#include "Support/MDHarborTestControls.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Input/SEditableTextBox.h"

/** A rename preserves Markdown targets and uses the plugin's text commands. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborReferenceLabelTest, "MDHarbor.Assets.ReferenceLabel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise both pointer and keyboard entry, Escape, unchanged text, delayed commits and preview mode. */
bool FMDHarborReferenceLabelTest::RunTest(const FString&)
{
	using namespace MDHarborTestControls;
	int32 Changes = 0;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&Changes](const FString&) { ++Changes; }));
	const auto Label = [&]()
	{
		return FindControl<SWidget>(Editor, TEXT("MDHarbor.Reference.Label"), TEXT("SMDHarborReferenceLabel"));
	};
	const auto Entry = [&]()
	{
		return FindControl<SMDHarborEntry>(Editor, TEXT("MDHarbor.Reference.Entry"), TEXT("SMDHarborEntry"));
	};
	const auto Input = [&]() -> TSharedPtr<SEditableText>
	{
		const TSharedPtr<SMDHarborEntry> Box = Entry();
		return Box ? FindControl<SEditableText>(Box.ToSharedRef(), NAME_None, TEXT("SEditableText")) : nullptr;
	};
	const auto Commit = [](const TSharedPtr<SEditableText>& Field, const FString& Value, ETextCommit::Type Why)
	{
		const FText Text = FText::FromString(Value);
		Field->SetText(Text);
		static_cast<ISlateEditableTextWidget&>(*Field).OnTextCommitted(Text, Why);
	};
	const FKeyEvent Rename(EKeys::F2, FModifierKeysState(), 0, false, 0, 0);
	const TSet<FKey> Buttons{EKeys::LeftMouseButton};
	const FPointerEvent Click(0, FVector2D::ZeroVector, FVector2D::ZeroVector, Buttons, EKeys::LeftMouseButton, 0.f, FModifierKeysState());
	const FString Destination = TEXT("(ueasset:/Script/Engine.Actor#property/Tags)");
	const FString Original = TEXT("[元の名前]") + Destination;
	Editor->SetMarkdownText(Original);
	Changes = 0;
	const TSharedPtr<SWidget> Title = Label();
	if (!TestTrue(TEXT("A resting reference does not allocate an input"), Title && !Entry()))
	{
		return false;
	}
	TestTrue(TEXT("Double-click enters rename"), Title->OnMouseButtonDoubleClick(FGeometry(), Click).IsEventHandled());
	const TSharedPtr<SEditableText> First = Input();
	if (!TestTrue(TEXT("The real field starts at the current caption"), First && First->GetText().ToString() == TEXT("元の名前")))
	{
		return false;
	}
	const TSharedPtr<SWidget> Menu = static_cast<ISlateEditableTextWidget&>(*First).BuildContextMenuContent();
	TestTrue(TEXT("The input opens the plugin text menu"), Menu && Menu->GetType() == TEXT("SMDHarborMenu"));
	Commit(First, TEXT("変更しない"), ETextCommit::OnCleared);
	TestTrue(TEXT("A canceled edit returns to the label with no history"),
		Changes == 0 && !Entry() && Editor->GetMarkdownText() == Original);

	if (!TestTrue(TEXT("F2 enters rename on the focused label"), Title->OnKeyDown(FGeometry(), Rename).IsEventHandled()))
	{
		return false;
	}
	const TSharedPtr<SEditableText> Second = Input();
	if (!Second)
	{
		return false;
	}
	Commit(First, TEXT("遅延した入力"), ETextCommit::OnUserMovedFocus);
	TestTrue(TEXT("A retired field cannot commit the next session"), Changes == 0 && Input() == Second);
	Commit(Second, TEXT("  装置 [入力]  "), ETextCommit::OnEnter);
	Commit(Second, TEXT("二重確定"), ETextCommit::OnUserMovedFocus);
	const FString Renamed = TEXT("[装置 \\[入力\\]]") + Destination;
	const TSharedPtr<SMDHarborTextBox> RenamedChip = FindControl<SMDHarborTextBox>(Editor,
		TEXT("MDHarbor.Reference.Inline"), TEXT("SMDHarborTextBox"));
	TestTrue(TEXT("Renaming refreshes the inline caption immediately without exposing Markdown escapes"),
		RenamedChip && RenamedChip->GetText().ToString() == TEXT("装置 [入力]"));
	TestTrue(TEXT("Enter and focus loss commit exactly once with escaped Markdown and the original member"),
		!Entry() && Changes == 1 && Editor->GetMarkdownText() == Renamed);
	if (!Title->OnKeyDown(FGeometry(), Rename).IsEventHandled())
	{
		return false;
	}
	const TSharedPtr<SEditableText> Third = Input();
	if (!TestTrue(TEXT("The new name is visible immediately without Markdown escapes"),
		Third && Third->GetText().ToString() == TEXT("装置 [入力]")))
	{
		return false;
	}
	Commit(Third, TEXT(" "), ETextCommit::OnUserMovedFocus);
	TestTrue(TEXT("Clearing the caption restores the native member's readable name"),
		Changes == 2 && Editor->GetMarkdownText() == TEXT("[Actor.Tags]") + Destination);

	// A document shortcut reaches the outer editor before the text field receives a focus change.
	const FModifierKeysState Control(false, false, true, false, false, false, false, false, false);
	const FKeyEvent Save(EKeys::S, Control, 0, false, 0, 0);
	const FKeyEvent Copy(EKeys::C, Control, 0, false, 0, 0);
	if (!Title->OnKeyDown(FGeometry(), Rename).IsEventHandled())
	{
		return false;
	}
	const TSharedPtr<SMDHarborEntry> Editing = Entry();
	if (!Editing)
	{
		return false;
	}
	Editing->SetText(FText::FromString(TEXT("保存前")));
	TestTrue(TEXT("A local shortcut leaves the caption in its own input"),
		!Editor->PrepareForEditorCommand(&Copy) && Entry() == Editing && Changes == 2);
	TestTrue(TEXT("Ctrl+S flushes the displayed name before focus loss"),
		Editor->PrepareForEditorCommand(&Save) && !Entry() && Changes == 3
		&& Editor->GetMarkdownText() == TEXT("[保存前]") + Destination);
	if (!Title->OnKeyDown(FGeometry(), Rename).IsEventHandled())
	{
		return false;
	}
	const TSharedPtr<SMDHarborEntry> Composing = Entry();
	if (!Composing)
	{
		return false;
	}
	const TSharedRef<ITextInputMethodContext> Ime = Composing->GetInputContext();
	Ime->BeginComposition();
	Ime->SetTextInRange(0, Ime->GetTextLength(), TEXT("せつび"));
	Ime->UpdateCompositionRange(0, 3);
	TestTrue(TEXT("Save and mouse commands leave a Japanese composition intact"),
		!Editor->PrepareForEditorCommand(&Save) && !Editor->PrepareForEditorCommand()
		&& Ime->IsComposing() && Entry() == Composing && Changes == 3
		&& Editor->GetMarkdownText() == TEXT("[保存前]") + Destination);
	Ime->SetTextInRange(0, 3, TEXT("設備"));
	Ime->UpdateCompositionRange(0, 2);
	Ime->EndComposition();
	TestTrue(TEXT("The next save receives the accepted candidate once"),
		Editor->PrepareForEditorCommand(&Save) && !Entry() && Changes == 4
		&& Editor->GetMarkdownText() == TEXT("[設備]") + Destination);

	if (!Title->OnKeyDown(FGeometry(), Rename).IsEventHandled())
	{
		return false;
	}
	const TSharedPtr<SEditableText> Pending = Input();
	if (!Pending)
	{
		return false;
	}
	Editor->SetMarkdownText(Original, true);
	Changes = 0;
	Commit(Pending, TEXT("遅延した変更"), ETextCommit::OnEnter);
	const TSharedPtr<SWidget> Preview = Label();
	TestTrue(TEXT("A replaced caption cannot edit the preview or start another rename"),
		Changes == 0 && Editor->GetMarkdownText() == Original && !Entry()
		&& (!Preview || (!Preview->OnMouseButtonDoubleClick(FGeometry(), Click).IsEventHandled()
			&& !Preview->OnKeyDown(FGeometry(), Rename).IsEventHandled())));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborReferenceCardTest, "MDHarbor.Assets.ReferenceCard",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise both rendering modes with the same stable member identity and an authored caption. */
bool FMDHarborReferenceCardTest::RunTest(const FString&)
{
	using namespace MDHarborTestControls;
	const FString Target = TEXT("ueasset:/Script/Engine.Actor#property/Tags");
	const TOptional<FMDHarborReference> Ref = FMDHarborReference::Parse(Target);
	if (!TestTrue(TEXT("Resolve the native property"), Ref.IsSet()))
	{
		return false;
	}
	const FMDHarborReferenceInfo Info = FMDHarborReflection::DescribeForDisplay(*Ref);
	const FString Original = TEXT("[識別子](<") + Target + TEXT("> \"Hint\")");
	const FString Card = Original + TEXT(" <!-- mdharbor:card -->");
	int32 Changes = 0;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&Changes](const FString&) { ++Changes; }));
	const FString Generated = TEXT("[Actor.Tags](") + Target + TEXT(")");
	Editor->SetMarkdownText(Generated, true);
	const TSharedPtr<SMDHarborTextBox> GeneratedChip = FindControl<SMDHarborTextBox>(Editor,
		TEXT("MDHarbor.Reference.Inline"), TEXT("SMDHarborTextBox"));
	TestTrue(TEXT("A single native reference uses the same display name and original mapping as prose"),
		GeneratedChip && GeneratedChip->GetText().ToString() == Info.DisplayName
		&& GeneratedChip->OriginalText() == TEXT("Actor.Tags") && Editor->GetMarkdownText() == Generated);
	Editor->SetMarkdownText(Original);
	const TSharedPtr<SButton> Toggle = FindButton(Editor, TEXT("MDHarbor.Reference.Display"));
	const TSharedPtr<STextBlock> Path = FindControl<STextBlock>(Editor, TEXT("MDHarbor.Reference.Path"), TEXT("STextBlock"));
	if (!TestTrue(TEXT("A standalone member link creates both actions and details"), Toggle && Path))
	{
		return false;
	}
	// Visibility attributes are cached until Slate's next prepass. This fixture has no host window.
	Path->UpdateAllAttributes();
	TestFalse(TEXT("A standalone link starts compact"), Path->GetVisibility().IsVisible());
	Changes = 0;
	Toggle->SimulateClick();
	Path->UpdateAllAttributes();
	TestTrue(TEXT("Expanding preserves the original link, title and quoting"),
		Changes == 1 && Path->GetVisibility().IsVisible() && Editor->GetMarkdownText() == Card);
	Editor->SetMarkdownText(Card, true);
	const TSharedPtr<SButton> ReaderToggle = FindButton(Editor, TEXT("MDHarbor.Reference.Display"));
	const TSharedPtr<STextBlock> Title = FindControl<STextBlock>(Editor, TEXT("MDHarbor.Reference.Title"), TEXT("STextBlock"));
	const TSharedPtr<STextBlock> Signature = FindControl<STextBlock>(Editor, TEXT("MDHarbor.Reference.Metadata"), TEXT("STextBlock"));
	if (Signature)
	{
		Signature->UpdateAllAttributes();
	}
	if (!TestTrue(TEXT("Reopening a card shows the reflected type and display name before the authored label"),
		ReaderToggle && Signature && Signature->GetVisibility().IsVisible() && Title && !Info.DisplayName.IsEmpty()
		&& Title->GetText().ToString().StartsWith(Info.DisplayName) && Title->GetText().ToString().EndsWith(TEXT("識別子"))))
	{
		return false;
	}
	Changes = 0;
	ReaderToggle->SimulateClick();
	Signature->UpdateAllAttributes();
	TestTrue(TEXT("Collapsing a reader card is local to the view"),
		!Signature->GetVisibility().IsVisible() && Editor->GetMarkdownText() == Card && Changes == 0);
	Editor->SetMarkdownText(Card);
	Changes = 0;
	Toggle->SimulateClick();
	ReaderToggle->SimulateClick();
	TestTrue(TEXT("Retired toggles never edit the replacement document"), Editor->GetMarkdownText() == Card && Changes == 0);
	const TSharedPtr<SButton> Collapse = FindButton(Editor, TEXT("MDHarbor.Reference.Display"));
	if (!Collapse)
	{
		return false;
	}
	Collapse->SimulateClick();
	TestTrue(TEXT("Restoring a compact link removes only the marker"), Changes == 1 && Editor->GetMarkdownText() == Original);
	Editor->SetMarkdownText(Card);
	const FString NewTarget = TEXT("ueasset:/Script/Engine.Actor#property/RootComponent");
	Editor->InsertAssetBlocks({NewTarget}, 0, 1);
	TestEqual(TEXT("Replacing a target retains card mode, original title, quotes and custom caption"),
		Editor->GetMarkdownText(), Card.Replace(*Target, *NewTarget, ESearchCase::CaseSensitive));
	Editor->SetMarkdownText(Card + TEXT(" prose"));
	TestFalse(TEXT("The card marker is recognized only at the end of a standalone link"),
		FindButton(Editor, TEXT("MDHarbor.Reference.Display")).IsValid());
	return true;
}

#endif
