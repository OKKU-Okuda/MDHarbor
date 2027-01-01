/** @file Verify scoped list formatting, shared command menus and branch-aware keyboard editing. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Documents/MDHarborDocument.h"
#include "InputCoreTypes.h"
#include "Markdown/MDHarborListEdits.h"
#include "Misc/AutomationTest.h"
#include "Support/MDHarborTestControls.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "Widgets/Layout/SBorder.h"

/** Exercise actual Slate controls without pointer injection or a project document. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborListEditingTest, "MDHarbor.Slate.ListItemEditing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Compare the menu, toolbar and keyboard entry points and verify the resulting Markdown after reload. */
bool FMDHarborListEditingTest::RunTest(const FString&)
{
	using namespace MDHarborTestControls;
	using EType = EMDHarborMarkdownBlockType;
	using EEdit = MDHarborList::EEdit;
	FMDHarborDocument Document;
	int32 Changes = 0;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&](const FString& Markdown)
		{
			Document.Edit(Markdown, 1., true);
			++Changes;
		}));
	const auto Open = [&](const FString& Markdown, int32 Line, int32 Block = 0)
	{
		Document.Open(Markdown);
		Editor->SetMarkdownText(Markdown);
		Changes = 0;
		return Editor->SelectProse({Block, Line, 0}, {Block, Line, 0});
	};
	const auto Key = [&](FKey Code, bool bCtrl, bool bAlt)
	{
		const FModifierKeysState Mods(false, false, bCtrl, false, bAlt, false, false, false, false);
		return Editor->OnPreviewKeyDown(FGeometry(), FKeyEvent(Code, Mods, 0, false, 0, 0)).IsEventHandled();
	};
	const auto Click = [&](const TSharedRef<SWidget>& Menu, FText Label)
	{
		const TSharedPtr<SButton> Button = FindCommand(Menu, Label);
		if (!Button || !Button->IsEnabled())
		{
			return false;
		}
		Button->SimulateClick();
		return true;
	};
	// Inspect the actual painted row without relying on a transient keyboard focus path.
	const auto Highlighted = [&](int32 Line)
	{
		TSharedPtr<SWidget> Widget = Editor->ProseBox({0, Line});
		while (Widget && Widget->GetTag() != TEXT("MDHarbor.List.Row"))
		{
			Widget = Widget->GetParentWidget();
		}
		if (!Widget || Widget->GetType() != TEXT("SBorder"))
		{
			return false;
		}
		Widget->UpdateAllAttributes();
		return StaticCastSharedPtr<SBorder>(Widget)->GetBorderBackgroundColor().GetColor(FWidgetStyle()).A > 0.f;
	};
	const FText Numbered = NSLOCTEXT("SMDHarborMarkdownEditor", "LayoutNumber", "Numbered list");
	const FText Outdent = NSLOCTEXT("MDHarborListMenu", "Outdent", "Outdent");
	const FText Insert = NSLOCTEXT("MDHarborListMenu", "Insert", "Add item below");

	// The narrow toolbar uses the layout menu. This route used to reset the whole list.
	const FString Tasks = TEXT("前\r\n\r\n* [X] 親\r\n\t+ **子**\r\n\t\t- [x] 葉\r\n\t+ 兄弟\r\n* [X] 終\r\n\r\n後\r\n");
	const FString OrderedChild = Tasks.Replace(TEXT("+ **子**"), TEXT("1. **子**"));
	if (!Open(Tasks, 1, 1) || !Editor->SelectProse({1, 1, 1}, {1, 1, 0}))
	{
		return false;
	}
	TestTrue(TEXT("The list has a visible marker and an item target"),
		FindControl<SWidget>(Editor, TEXT("MDHarbor.List.Marker"), TEXT("SMDHarborListMarker")).IsValid()
		&& Editor->HasListTarget());
	if (!TestTrue(TEXT("Choose a marker from the actual paragraph menu"),
		Click(Editor->BuildLayoutMenu(), Numbered)))
	{
		return false;
	}
	TestTrue(TEXT("No changes to surrounding tabs, uppercase checks, formatting, line endings or blank lines"),
		Editor->GetMarkdownText().Equals(OrderedChild, ESearchCase::CaseSensitive) && Changes == 1);
	const TSharedPtr<SMDHarborTextBox> Box = Editor->ProseBox({1, 1});
	TestTrue(TEXT("Native reverse selection remains on the marker-edited row"),
		Box && Box->AnyTextSelected() && Box->GetSelectedText().ToString() == TEXT("子")
		&& Box->GetCursorLocation() == Box->GetSelection().GetBeginning());
	TestTrue(TEXT("Choosing the current marker does not toggle or create history"),
		Click(Editor->BuildListMenu(), Numbered) && Changes == 1);
	int32 Offset = 0;
	TestTrue(TEXT("A single undo recovers the entire source and redo recovers the edit"),
		Document.Undo(Offset) && Document.GetText().Equals(Tasks, ESearchCase::CaseSensitive)
		&& !Document.CanUndo() && Document.Redo(Offset) && Document.GetText().Equals(OrderedChild, ESearchCase::CaseSensitive));
	if (!Open(OrderedChild, 1, 1))
	{
		return false;
	}
	Editor->ToggleList(EType::CheckList);
	TestTrue(TEXT("A child can switch back to its parent's marker without clearing other checks"),
		Changes == 1 && Editor->GetMarkdownText().Equals(Tasks.Replace(TEXT("+ **子**"), TEXT("- [ ] **子**")), ESearchCase::CaseSensitive));

	// The last item starts its own numbered group when the middle marker changes.
	const FString Series = TEXT("7. A\n8. B\n9. C");
	if (!Open(Series, 1))
	{
		return false;
	}
	Editor->ApplyBlockLayoutToActiveBlock(EType::CheckList);
	TestTrue(TEXT("Preserve the original ordinal after splitting the list"),
		Editor->GetMarkdownText() == TEXT("7. A\n- [ ] B\n9. C") && Changes == 1);
	Editor->ApplyBlockLayoutToActiveBlock(EType::NumberedList);
	TestTrue(TEXT("Rejoining a numbered group restores the sequence"), Editor->GetMarkdownText() == Series && Changes == 2);
	if (!Open(Series, 0))
	{
		return false;
	}
	Editor->ToggleList(EType::BulletList);
	TestTrue(TEXT("The first item is not a whole-list command"), Editor->GetMarkdownText() == TEXT("- A\n8. B\n9. C"));
	Editor->ApplyBlockLayoutToActiveBlock(EType::NumberedList);
	TestTrue(TEXT("The neighboring group anchors a newly inserted first number"), Editor->GetMarkdownText() == Series);
	Editor->SetHeadingLevel(2);
	TestTrue(TEXT("Converting just one list item keeps the remainder and its start"),
		Editor->GetMarkdownText() == TEXT("## A\n\n8. B\n9. C"));
	if (!Open(TEXT("7. A\n1. B\n1. C\n1. D"), 1))
	{
		return false;
	}
	Editor->ApplyBlockLayoutToActiveBlock(EType::CheckList);
	const FString Split = Editor->GetMarkdownText();
	TestEqual(TEXT("Only a newly exposed start replaces a repeated marker"),
		Split, FString(TEXT("7. A\n- [ ] B\n9. C\n1. D")));
	if (!Open(Split, 2))
	{
		return false;
	}
	TestEqual(TEXT("The new group still starts at nine after reloading"),
		FMDHarborMarkdown::ComposeBlock(Editor->Blocks[0]), FString(TEXT("7. A\n- [ ] B\n9. C\n10. D")));

	// The leading and trailing list fragments must each keep the inherited prose metrics.
	const FString Layout = TEXT("<!-- mdharbor-text:line=160;after=10 -->\n");
	const FString Styled = TEXT("Before\n\n") + Layout + TEXT("- A\n- B\n- C\n\nAfter");
	if (!Open(Styled, 1, 1))
	{
		return false;
	}
	Editor->SetHeadingLevel(2);
	const FString Converted = TEXT("Before\n\n") + Layout + TEXT("- A\n\n") + Layout + TEXT("## B\n\n")
		+ Layout + TEXT("- C\n\nAfter");
	TestEqual(TEXT("Heading conversion preserves spacing on each fragment and the surrounding gaps"),
		Editor->GetMarkdownText(), Converted);
	TestTrue(TEXT("The split undoes in one step"), Changes == 1 && Document.Undo(Offset) && Document.GetText() == Styled);
	if (!Open(Converted, 0, 3))
	{
		return false;
	}
	TestTrue(TEXT("All three fragments retain the same line height and spacing after reload"),
		Editor->Blocks.Num() == 5 && Editor->Blocks[1].TextLayout.LinePercent == 160
		&& Editor->Blocks[1].TextLayout.After == 10 && Editor->Blocks[1].TextLayout == Editor->Blocks[2].TextLayout
		&& Editor->Blocks[2].TextLayout == Editor->Blocks[3].TextLayout);

	// Metadata changes must not normalize a list's tabs, other marker styles or mixed line endings.
	const FString Prefix = TEXT("<!-- mdharbor-text:line=160;after=10 -->\r\n");
	const FString Raw = TEXT("* [X] Top\r\n\t+ Child  \n* Last");
	if (!Open(Prefix + Raw, 1))
	{
		return false;
	}
	Editor->ApplyBlockLayoutToActiveBlock(EType::NumberedList);
	const FString Changed = Raw.Replace(TEXT("+ Child"), TEXT("1. Child"));
	TestTrue(TEXT("A styled list can update one child while keeping its original syntax"),
		Editor->GetMarkdownText().Equals(Prefix + Changed, ESearchCase::CaseSensitive));
	FMDHarborMarkdownBlock Restyled = Editor->Blocks[0];
	Restyled.TextLayout.After = 18;
	FString Updated;
	TestTrue(TEXT("Changing the gap updates the existing comment without duplicating it"),
		FMDHarborMarkdown::TryUpdateList(Restyled, Updated)
		&& Updated.Equals(Prefix.Replace(TEXT("after=10"), TEXT("after=18")) + Changed, ESearchCase::CaseSensitive));
	Restyled.TextLayout = {};
	TestTrue(TEXT("Removing the layout leaves only the edited list"),
		FMDHarborMarkdown::TryUpdateList(Restyled, Updated) && Updated.Equals(Changed, ESearchCase::CaseSensitive));
	if (!Open(Raw, 1))
	{
		return false;
	}
	Restyled = Editor->Blocks[0];
	Restyled.TextLayout.LinePercent = 160;
	Restyled.TextLayout.After = 10;
	TestTrue(TEXT("Adding layout adopts the list's first line ending"),
		FMDHarborMarkdown::TryUpdateList(Restyled, Updated) && Updated.Equals(Prefix + Raw, ESearchCase::CaseSensitive));

	// Unequal branch sizes previously caused a custom nested start to follow the moved body.
	const FString Tree = TEXT("- Parent\n    7. A\n        - [x] a\n    8. B\n    9. C\n- End");
	const FString Swapped = TEXT("- Parent\n    7. B\n    8. A\n        - [x] a\n    9. C\n- End");
	if (!Open(Tree, 3))
	{
		return false;
	}
	TestTrue(TEXT("Alt+Up exchanges siblings without resetting 7,8,9 or losing the grandchild"),
		Key(EKeys::Up, false, true) && Editor->GetMarkdownText() == Swapped && Changes == 1 && Editor->ActiveLineIndex == 1);
	TestTrue(TEXT("No move across the parent boundary"), Key(EKeys::Up, false, true) && Changes == 1);
	if (!Open(Swapped, 1))
	{
		return false;
	}
	TestTrue(TEXT("The menu restores the original branch order after reopening"),
		Click(Editor->BuildListMenu(), NSLOCTEXT("MDHarborTableBands", "MoveDown", "Move down"))
		&& Editor->GetMarkdownText() == Tree && Changes == 1 && Editor->ActiveLineIndex == 3);
	if (!Open(Tree, 1))
	{
		return false;
	}
	TestTrue(TEXT("Duplicate preserves the child check and moves the caret to the copy"),
		Key(EKeys::D, true, false) && Changes == 1 && Editor->ActiveLineIndex == 3
		&& Editor->GetMarkdownText() == TEXT("- Parent\n    7. A\n        - [x] a\n    8. A\n        - [x] a\n    9. B\n    10. C\n- End"));
	TestTrue(TEXT("Insertion after a copied branch leaves the child on its parent"),
		Click(Editor->BuildListMenu(), Insert) && Changes == 2 && Editor->ActiveLineIndex == 5
		&& Editor->GetMarkdownText().Contains(TEXT("8. A\n        - [x] a\n    9. \n    10. B")));

	const FString Branch = TEXT("- A\n- B\n    - [x] b\n- C");
	if (!Open(Branch, 1))
	{
		return false;
	}
	const TSharedRef<SWidget> Stale = Editor->BuildListMenu();
	const FText Indent = NSLOCTEXT("MDHarborListMenu", "Indent", "Indent");
	TestTrue(TEXT("Shift the parent and its descendants in one change"),
		Click(Editor->BuildListMenu(), Indent) && Changes == 1
		&& Editor->GetMarkdownText() == TEXT("- A\n    - B\n        - [x] b\n- C"));
	TestTrue(TEXT("Outdent restores both levels"), Click(Editor->BuildListMenu(), Outdent)
		&& Editor->GetMarkdownText() == Branch && Changes == 2);
	const FString Tabs = TEXT("* Root\n\t- A\n\t- B\n\t- C\n* Other\n  + [X] Done");
	if (!Open(Tabs, 2))
	{
		return false;
	}
	TestTrue(TEXT("A new tabbed child leaves the other parent's two spaces and uppercase check untouched"),
		Click(Editor->BuildListMenu(), Indent)
		&& Editor->GetMarkdownText().Equals(Tabs.Replace(TEXT("\t- B"), TEXT("\t\t- B")), ESearchCase::CaseSensitive));
	TestTrue(TEXT("Rejoining tabbed siblings restores the exact source"), Click(Editor->BuildListMenu(), Outdent)
		&& Editor->GetMarkdownText().Equals(Tabs, ESearchCase::CaseSensitive));
	if (!Open(Branch, 1))
	{
		return false;
	}
	Click(Stale, Indent);
	TestTrue(TEXT("A detached menu cannot change a replacement document with matching indices"), Changes == 0);
	TestTrue(TEXT("Only the current item is highlighted, without its subtree"),
		!Highlighted(0) && Highlighted(1) && !Highlighted(2) && !Highlighted(3));
	const TSharedPtr<SBorder> FirstRow = FindControl<SBorder>(Editor, TEXT("MDHarbor.List.Row"), TEXT("SBorder"));
	if (!TestTrue(TEXT("The list has a row surface"), FirstRow.IsValid()))
	{
		return false;
	}
	const FPointerEvent Mouse;
	FirstRow->GetContent()->OnMouseEnter(FGeometry(), Mouse);
	TestTrue(TEXT("Hover previews another row without retargeting the selected item"),
		Highlighted(0) && Highlighted(1) && Editor->ActiveLineIndex == 1 && Changes == 0);
	FirstRow->GetContent()->OnMouseLeave(Mouse);
	TestTrue(TEXT("Leaving clears only the hover feedback"), !Highlighted(0) && Highlighted(1));
	const TSharedRef<SWidget> MovedCaret = Editor->BuildListMenu();
	if (!Editor->SelectProse({0, 3, 0}, {0, 3, 0}))
	{
		return false;
	}
	TestTrue(TEXT("Moving the caret transfers the row highlight"), !Highlighted(1) && Highlighted(3));
	Click(MovedCaret, Indent);
	TestTrue(TEXT("A deferred menu cannot act on another row in the same document"), Changes == 0);
	if (!Editor->SelectProse({0, 3, 0}, {0, 1, 0}))
	{
		return false;
	}
	TestTrue(TEXT("The row tint follows the same reverse selection and trailing boundary as commands"),
		!Highlighted(0) && Highlighted(1) && Highlighted(2) && !Highlighted(3));
	TestTrue(TEXT("Only explicitly selected tasks change at a reverse zero-width endpoint"),
		Editor->ApplyListEdit(EEdit::ToggleChecks) && Changes == 1
		&& Editor->GetMarkdownText() == TEXT("- A\n- B\n    - [ ] b\n- C") && Editor->ActiveLineIndex == 1);
	Editor->SetMarkdownText(Branch, true);
	TestFalse(TEXT("Read-only content has no marker commands"), Editor->HasListTarget() || Editor->ApplyListEdit(EEdit::MoveUp));
	return true;
}

#endif
