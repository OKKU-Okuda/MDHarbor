/** @file MDHarborWritingTests.cpp
 * Check the editor keyboard, link and picker paths together.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Integrations/MDHarborAssetLinks.h"
#include "Support/MDHarborTestText.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Widgets/SBoxPanel.h"

/** Keyboard editing and inline actions. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborWritingTest, "MDHarbor.Slate.Writing", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise navigation, link changes and picker callbacks on editable blocks. */
bool FMDHarborWritingTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	using EBlock = EMDHarborMarkdownBlockType;
	const FString Path = TEXT("/Game/MDH_Fixture/SM_Belt_A.SM_Belt_A");
	bool bCancel = true;
	FString Opened;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor)
		.OnLinkOpenRequested(FOnMDHarborLinkAction::CreateLambda([&](const FString& Link) { Opened = Link; }))
		.OnAssetPicker(FOnMDHarborAssetPicker::CreateLambda([&](FMDHarborAssetsPicked Apply, bool)
		{
			if (!bCancel)
			{
				Apply({Path});
			}
		}));
	auto KeyAt = [&](int32 Block, int32 Line, int32 Offset, FKey Key)
	{
		Editor->MarkEditingBlock(Block, Line);
		TSharedPtr<SMDHarborTextBox> Box = Editor->MultiLineTextBoxesByKey.FindRef(Editor->MakeTextBoxKey(Block, Line, INDEX_NONE, INDEX_NONE)).Pin();
		if (!Box)
		{
			return false;
		}
		Box->GoTo(FTextLocation(0, Offset));
		return Editor->HandleBlockKeyDown(Block, Line, FGeometry(), FKeyEvent(Key, FModifierKeysState(), 0, false, 0, 0)).IsEventHandled();
	};

	// The body determines vertical navigation, even when the hint occupies only one line.
	const TSharedRef<SMDHarborTextBox> WithHint = SNew(SMDHarborTextBox)
		.Text(FText::FromString(TEXT("一行目\n二行目")))
		.HintText(FText::FromString(TEXT("入力")));
	WithHint->SlatePrepass(1.f);
	TestTrue(TEXT("Line navigation uses text instead of hint"), WithHint->HasVisualNeighbor(FTextLocation(0, 0), false)
		&& WithHint->HasVisualNeighbor(FTextLocation(1, 0), true));

	const FVector2D LineTop = WithHint->TextPosition(FTextLocation(0, 0));
	const FVector2D LineBottom = WithHint->TextPosition(FTextLocation(0, 2), true);
	TestTrue(TEXT("Floating tools stay outside a visual line"), LineBottom.Y > LineTop.Y
		&& FMath::IsNearlyEqual(LineTop.Y, WithHint->TextPosition(FTextLocation(0, 2)).Y, 1.0));

	const FString Literal = TEXT("SM_Belt_A BP_Factory_Lane folder\\path *未完成");
	TestTrue(TEXT("Identifiers and incomplete emphasis are literal"), Exact(Editor->MakeInlineTextEditable(Literal), Literal));
	TestTrue(TEXT("Pending bold is literal"), Exact(Editor->MakeInlineTextEditable(TEXT("**太字*")), TEXT("**太字*")));
	const auto TypeInline = [&](const FString& Typed, const FString& Visible, const FString& Expected, bool bList)
	{
		Editor->SetMarkdownText(bList ? TEXT("- 項目") : TEXT(""));
		const int32 Line = bList ? 0 : INDEX_NONE;
		TSharedPtr<SMDHarborTextBox> Box = Editor->MultiLineTextBoxesByKey.FindRef(Editor->MakeTextBoxKey(0, Line, INDEX_NONE, INDEX_NONE)).Pin();
		if (!Box)
		{
			return false;
		}
		auto Change = [&](const FString& NewText)
		{
			Box->SetText(FText::FromString(NewText));
			Box->GoTo(ETextLocation::EndOfDocument);
			Editor->OnProseChanged(FText::FromString(NewText), 0, Line);
			Editor->ApplyPendingTextTransform(0., 0.f);
		};
		for (int32 N = 1; N <= Typed.Len(); ++N)
		{
			Change(Typed.Left(N));
		}
		if (!Exact(Box->GetText().ToString(), Visible))
		{
			return false;
		}
		Change(Visible + TEXT("の次"));
		return Exact(Editor->GetMarkdownText(), Expected);
	};
	TestTrue(TEXT("Close typed bold and continue in normal text"), TypeInline(TEXT("**太字**"), TEXT("太字"), TEXT("**太字**の次"), false));
	TestTrue(TEXT("Close inline code in a list"), TypeInline(TEXT("`Belt_A`"), TEXT("Belt_A"), TEXT("- `Belt_A`の次"), true));
	TestTrue(TEXT("Close typed italic"), TypeInline(TEXT("*設定*"), TEXT("設定"), TEXT("*設定*の次"), false));
	TestTrue(TEXT("Close typed strike"), TypeInline(TEXT("~~旧案~~"), TEXT("旧案"), TEXT("~~旧案~~の次"), false));
	Editor->SetMarkdownText(FString());
	Editor->OnProseChanged(FText::FromString(TEXT("**太字**")), 0);
	Editor->OnProseChanged(FText::FromString(TEXT("**太字**の次")), 0);
	Editor->ApplyPendingTextTransform(0., 0.f);
	TestTrue(TEXT("Same frame typing keeps literal markup exactly once"), Exact(Editor->GetMarkdownText(), TEXT("**太字**の次")));

	Editor->SetMarkdownText(TEXT("甲**乙丙**丁\n\n別の段落"));
	TestFalse(TEXT("Delete inside a line remains a text edit"), KeyAt(0, INDEX_NONE, 1, EKeys::Delete));
	TestFalse(TEXT("Caret is not a block selection"), Editor->HasBlockSelection());
	if (!TestTrue(TEXT("Enter inside bold"), KeyAt(0, INDEX_NONE, 2, EKeys::Enter) && Editor->Blocks.Num() == 3))
	{
		return false;
	}
	TestTrue(TEXT("Bold retained on both sides"), Exact(Editor->Blocks[0].Text, TEXT("甲**乙**")) && Exact(Editor->Blocks[1].Text, TEXT("**丙**丁")));
	TestTrue(TEXT("Backspace rejoins without duplicated emphasis"), KeyAt(1, INDEX_NONE, 0, EKeys::BackSpace)
		&& Exact(Editor->Blocks[0].Text, TEXT("甲**乙丙**丁")) && Editor->PendingFocusCursorOffset == 2);
	TestTrue(TEXT("Delete at the end joins the following paragraph"), KeyAt(0, INDEX_NONE, 4, EKeys::Delete)
		&& Exact(Editor->Blocks[0].Text, TEXT("甲**乙丙**丁別の段落")));
	Editor->SetMarkdownText(TEXT("- [x] 搬送\n- [x] 出荷"));
	if (!TestTrue(TEXT("Split a checked task"), KeyAt(0, 0, 1, EKeys::Enter) && Editor->Blocks[0].CheckedStates.Num() == 3))
	{
		return false;
	}
	TestTrue(TEXT("New task unchecked, next task intact"), Editor->Blocks[0].CheckedStates[0] && !Editor->Blocks[0].CheckedStates[1]
		&& Editor->Blocks[0].CheckedStates[2] && Exact(Editor->Blocks[0].Lines[1], TEXT("送")));
	TestTrue(TEXT("List join"), KeyAt(0, 1, 0, EKeys::BackSpace) && Exact(Editor->Blocks[0].Lines[0], TEXT("搬送")));
	if (!KeyAt(0, 0, 2, EKeys::Enter) || !KeyAt(0, 1, 0, EKeys::Enter))
	{
		return false;
	}
	TestTrue(TEXT("Leave the list without moving later tasks ahead of the caret"), Editor->Blocks.Num() == 3
		&& Editor->Blocks[1].Type == EBlock::Paragraph && Editor->Blocks[2].CheckedStates.Num() == 1 && Editor->Blocks[2].CheckedStates[0]);

	Editor->SetMarkdownText(TEXT("5. 受け取り\n6. 組み立て"));
	TestTrue(TEXT("Breaking out preserves the following item number"), KeyAt(0, 0, 0, EKeys::BackSpace)
		&& Exact(Editor->GetMarkdownText(), TEXT("受け取り\n\n6. 組み立て")));

	Editor->SetMarkdownText(TEXT("芯"));
	Editor->MarkEditingBlock(0);
	FString* Target = nullptr;
	TSharedPtr<SMDHarborTextBox> Box;
	if (!Editor->TryGetActiveInlineTarget(Target, Box) || !Box)
	{
		return false;
	}
	Box->GoTo(FTextLocation(0, 1));
	Editor->ToggleInlineStyle(TEXT("**"));
	TestTrue(TEXT("Enabling bold leaves the document untouched"), Exact(Editor->GetMarkdownText(), TEXT("芯")));
	Editor->UpdateInlineTextFromEditable(*Target, TEXT("芯材"));
	Editor->UpdateInlineTextFromEditable(*Target, TEXT("芯材A"));
	TestTrue(TEXT("Consecutive keystrokes share one run"), Exact(*Target, TEXT("芯**材A**")));
	Editor->ToggleInlineStyle(TEXT("**"));
	Editor->UpdateInlineTextFromEditable(*Target, TEXT("芯材A用"));
	TestTrue(TEXT("Disabling bold affects only future text"), Exact(*Target, TEXT("芯**材A**用")));
	Editor->SetMarkdownText(TEXT("前**工房**後"));
	Editor->MarkEditingBlock(0);
	if (!Editor->TryGetActiveInlineTarget(Target, Box) || !Box)
	{
		return false;
	}
	Box->SelectText(FTextLocation(0, 1), FTextLocation(0, 3));
	SMDHarborMarkdownEditor::FLinkSelection Selection;
	TestTrue(TEXT("Link uses only display label"), Editor->ReadLinkSelection(Selection) && Exact(Selection.Label, TEXT("工房")));
	TestTrue(TEXT("Keep adjacent text and style"), Editor->WriteLinkSelection(Selection, Selection.Label, TEXT("mdharbor-spec:factory"))
		&& Exact(Editor->GetMarkdownText(), TEXT("前**[工房](mdharbor-spec:factory)**後")));
	TestFalse(TEXT("Stale link dialog cannot overwrite edits"), Editor->WriteLinkSelection(Selection, TEXT("old"), TEXT("mdharbor-spec:old")));
	if (!Editor->TryGetActiveInlineTarget(Target, Box) || !Box)
	{
		return false;
	}
	TestTrue(TEXT("Only the inline link can open"), Box->OnInlineLink && !Box->OnInlineLink(FTextLocation(0, 0))
		&& Box->OnInlineLink(FTextLocation(0, 2)) && Exact(Opened, TEXT("mdharbor-spec:factory")));
	Box->GoTo(FTextLocation(0, 2));
	SMDHarborMarkdownEditor::FLinkSelection Existing;
	TestTrue(TEXT("Edit target at caret"), Editor->ReadLinkSelection(Existing) && Exact(Existing.Url, TEXT("mdharbor-spec:factory")));
	TestTrue(TEXT("Unlink retains label and style"), Editor->WriteLinkSelection(Existing, Existing.Label, FString())
		&& Exact(Editor->GetMarkdownText(), TEXT("前**工房**後")));
	TestFalse(TEXT("Do not convert a lone hyphen"), Editor->TryApplySlashCommand(0, TEXT("-")));
	TestTrue(TEXT("No list placeholder saved"), Editor->TryApplySlashCommand(0, TEXT("- ")) && Editor->Blocks[0].Lines[0].IsEmpty());
	TestTrue(TEXT("Heading shortcut"), Editor->TryApplySlashCommand(0, TEXT("### ")) && Editor->Blocks[0].HeadingLevel == 3 && Editor->Blocks[0].Text.IsEmpty());
	Editor->SetMarkdownText(TEXT("工房"));
	Editor->MarkEditingBlock(0);
	Editor->SetHeadingLevel(1);
	TestTrue(TEXT("H1 on existing text"), Exact(Editor->GetMarkdownText(), TEXT("# 工房")));
	Editor->SetHeadingLevel(3);
	TestTrue(TEXT("H3 on existing heading"), Exact(Editor->GetMarkdownText(), TEXT("### 工房")));
	Editor->ApplyBlockLayoutToActiveBlock(EBlock::Blockquote);
	TestTrue(TEXT("Quote conversion retains the content"), Exact(Editor->GetMarkdownText(), TEXT("> 工房")));
	Editor->ToggleList(EBlock::CheckList);
	TestTrue(TEXT("Change quote to task"), Exact(Editor->GetMarkdownText(), TEXT("- [ ] 工房")));
	Editor->ToggleList(EBlock::CheckList);
	TestTrue(TEXT("Toggle task back to paragraph"), Exact(Editor->GetMarkdownText(), TEXT("工房")));
	const FString Copied = TEXT("/Script/Engine.StaticMesh'") + Path + TEXT("'");
	TestEqual(TEXT("UE copy reference is detected"), FMDHarborAssetLinks::ParseCopiedReferences(Copied).Num(), 1);
	TestEqual(TEXT("A code example is not treated as clipboard references"), FMDHarborAssetLinks::ParseCopiedReferences(TEXT("example ") + Copied).Num(), 0);
	TestTrue(TEXT("A quoted path without an exported class stays plain text"),
		FMDHarborAssetLinks::ParseCopiedReferences(TEXT("'/Game/Test/T_Icon.T_Icon'")).IsEmpty());
	TestTrue(TEXT("Reject nested quote marks"),
		FMDHarborAssetLinks::ParseCopiedReferences(TEXT("Texture2D'/Game/Test/T_Icon.T_Icon'junk'")).IsEmpty());
	TestEqual(TEXT("Multi-copy drops duplicates"), FMDHarborAssetLinks::ParseCopiedReferences(Copied + TEXT("\r\n") + Copied + TEXT("\r\nTexture2D'/Game/Test/T_Icon.T_Icon'")).Num(), 2);
	Editor->SetMarkdownText(TEXT("関連する設備の説明"));
	Editor->MarkEditingBlock(0);
	if (!Editor->TryGetActiveInlineTarget(Target, Box) || !Box)
	{
		return false;
	}
	Box->SelectText(FTextLocation(0, 4), FTextLocation(0, 6));
	TestTrue(TEXT("Copied reference links selected words"), Editor->PasteAssetReferences(Copied)
		&& Exact(Editor->GetMarkdownText(), TEXT("関連する[設備](ueasset:") + Path + TEXT(")の説明")));
	Editor->SetMarkdownText(TEXT("```cpp\nint Value;\n```"));
	Editor->MarkEditingBlock(0);
	TestFalse(TEXT("Code blocks always receive literal text"), Editor->PasteAssetReferences(Copied));
	Editor->SetMarkdownText(TEXT("A\n\nB\n\nC"));
	Editor->SelectSingleBlock(0);
	Editor->SelectBlockRange(1);
	TestFalse(TEXT("Cannot move through top edge"), Editor->CanMoveSelection(-1));
	Editor->MoveSelectedBlocks(1);
	TestTrue(TEXT("Move range and retain selection"), Exact(Editor->GetMarkdownText(), TEXT("C\n\nA\n\nB"))
		&& !Editor->IsBlockSelected(0) && Editor->IsBlockSelected(1) && Editor->IsBlockSelected(2));
	Editor->MoveSelectedBlocks(-1);
	TestTrue(TEXT("Move range back"), Exact(Editor->GetMarkdownText(), TEXT("A\n\nB\n\nC")));
	Editor->DuplicateSelectedBlocks();
	TestTrue(TEXT("Duplicate contiguous range"), Exact(Editor->GetMarkdownText(), TEXT("A\n\nB\n\nA\n\nB\n\nC")));
	Editor->DeleteSelectedBlocks();
	TestTrue(TEXT("Delete only duplicate"), Exact(Editor->GetMarkdownText(), TEXT("A\n\nB\n\nC")));

	Editor->SelectSingleBlock(1);
	Editor->SelectBlockRange(2);
	Editor->PasteBlockText(TEXT("   "));
	TestTrue(TEXT("Empty paste keeps blocks"), Editor->HasBlockSelection() && Editor->Blocks.Num() == 3);
	Editor->PasteBlockText(TEXT("## 搬送\r\n\r\n- [ ] 木材"));
	TestTrue(TEXT("Replace only the range and retain LF"), Exact(Editor->GetMarkdownText(), TEXT("A\n\n## 搬送\n\n- [ ] 木材")));
	Editor->SelectSingleBlock(1);
	Editor->SelectBlockRange(2);
	Editor->PasteBlockText(Copied);
	TestTrue(TEXT("Pasted object replaces the range"), Editor->Blocks.Num() == 2 && Editor->Blocks[1].Type == EBlock::AssetLink);

	Editor->SetMarkdownText(FString());
	Editor->OnProseChanged(FText::FromString(TEXT("# ")), 0);
	TestTrue(TEXT("Store before deferred conversion"), Exact(Editor->GetMarkdownText(), TEXT("# ")));
	Editor->OnProseChanged(FText::FromString(TEXT("次の文字")), 0);
	Editor->ApplyPendingTextTransform(0., 0.f);
	TestTrue(TEXT("An older transform never overwrites newer input"), Exact(Editor->GetMarkdownText(), TEXT("次の文字")) && Editor->Blocks[0].Type == EBlock::Paragraph);
	Editor->OnProseChanged(FText::FromString(TEXT("## ")), 0);
	Editor->OnProseChanged(FText::FromString(TEXT("## 見出し")), 0);
	Editor->ApplyPendingTextTransform(0., 0.f);
	TestTrue(TEXT("Transform the latest input only"), Editor->Blocks[0].Type == EBlock::Heading && Exact(Editor->Blocks[0].Text, TEXT("見出し")));

	Editor->SetMarkdownText(FString());
	Editor->OnProseChanged(FText::FromString(TEXT("- ")), 0);
	Editor->ApplyPendingTextTransform(0., 0.f);
	Editor->OnProseChanged(FText::FromString(TEXT("[ ] ")), 0, 0);
	Editor->ApplyPendingTextTransform(0., 0.f);
	TestTrue(TEXT("Checkbox typed across two frames"), Editor->Blocks[0].Type == EBlock::CheckList
		&& Editor->Blocks[0].CheckedStates.Num() == 1 && !Editor->Blocks[0].CheckedStates[0]);
	Editor->SetMarkdownText(TEXT("- 前\n- 変換\n- 後"));
	Editor->OnProseChanged(FText::FromString(TEXT("[x] 完了")), 0, 1);
	Editor->ApplyPendingTextTransform(0., 0.f);
	TestTrue(TEXT("Task shortcut retains the surrounding list"), Exact(Editor->GetMarkdownText(), TEXT("- 前\n\n- [x] 完了\n\n- 後")));

	Editor->SetMarkdownText(TEXT("/asset"));
	Editor->TryApplySlashCommand(0, TEXT("/asset"));
	TestTrue(TEXT("Cancel preserves query"), Exact(Editor->GetMarkdownText(), TEXT("/asset")));
	bCancel = false;
	Editor->TryApplySlashCommand(0, TEXT("/asset"));
	TestTrue(TEXT("Picker replaces query and records an asset link"), Editor->Blocks.Num() == 1
		&& Editor->Blocks[0].Type == EBlock::AssetLink && Editor->GetMarkdownText().Contains(TEXT("[SM_Belt_A](ueasset:") + Path + TEXT(")")));
	return true;
}

/** Document and asset picker callbacks. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborPickerTest, "MDHarbor.Slate.Pickers", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Filter destinations and ensure stale callbacks cannot edit another sheet. */
bool FMDHarborPickerTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	const FMDHarborSheetChoice Choice{TEXT("加工/Bench"), TEXT("作業台[仮]"), TEXT("Input"), TEXT("操作方法")};
	TestTrue(TEXT("Match folder, title and sheet together"), Choice.Matches({TEXT("加工"), TEXT("作業"), TEXT("操作"), TEXT("input")}));
	TestFalse(TEXT("Every word must match"), Choice.Matches({TEXT("加工"), TEXT("配送")}));
	TestTrue(TEXT("Use IDs for nested sheet links"), Exact(Choice.Url(), TEXT("mdharbor-sheet:加工/Bench/Input")));

	FMDHarborSheetPicked PickSheet;
	FMDHarborAssetsPicked PickAsset;
	bool bSingle = false;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor)
		.OnSheetPicker(FOnMDHarborSheetPicker::CreateLambda([&](FMDHarborSheetPicked Apply) { PickSheet = MoveTemp(Apply); }))
		.OnAssetPicker(FOnMDHarborAssetPicker::CreateLambda([&](FMDHarborAssetsPicked Apply, bool bOne)
		{
			PickAsset = MoveTemp(Apply);
			bSingle = bOne;
		}));
	Editor->SetMarkdownText(TEXT("前\n\n/spec\n\n後"));
	Editor->TryApplySlashCommand(1, TEXT("/spec"));
	if (!TestTrue(TEXT("Wait for a real sheet instead of inserting a placeholder"), !!PickSheet && Editor->GetMarkdownText().Contains(TEXT("/spec"))))
	{
		return false;
	}
	PickSheet(Choice);
	const FString Link = TEXT("前\n\n[作業台\\[仮\\] / 操作方法](mdharbor-sheet:加工/Bench/Input)\n\n後");
	TestTrue(TEXT("Replace slash query only, escaping the original title exactly once"), Exact(Editor->GetMarkdownText(), Link));
	Editor->SetMarkdownText(Link);
	TestTrue(TEXT("Link round trip"), Editor->Blocks.Num() == 3 && Editor->Blocks[1].Type == EMDHarborMarkdownBlockType::SpecLink
		&& Exact(Editor->Blocks[1].LinkTarget, Choice.Url())
		&& Exact(MDHarborInline::UnescapeLabel(Editor->Blocks[1].Text), TEXT("作業台[仮] / 操作方法")));
	const FString Legacy = TEXT("前\n\n[作業台［仮］ / 操作方法](mdharbor-sheet:加工/Bench/Input)\n\n後");
	Editor->SetMarkdownText(Legacy);
	TestTrue(TEXT("Existing full-width captions are never normalized on load"),
		Editor->Blocks.Num() == 3 && Exact(Editor->Blocks[1].LinkTarget, Choice.Url())
		&& Exact(Editor->Blocks[1].Text, TEXT("作業台［仮］ / 操作方法")) && Exact(Editor->GetMarkdownText(), Legacy));

	const FString Path = TEXT("/Game/MDH_Fixture/SM_Box.SM_Box");
	Editor->SetMarkdownText(TEXT("[元の表示名](ueasset:/Game/MDH_Fixture/Old.Old)"));
	Editor->PickAssets(0, 1);
	if (!TestTrue(TEXT("Replace accepts only one asset"), !!PickAsset && bSingle))
	{
		return false;
	}
	PickAsset({Path});
	TestTrue(TEXT("Preserve an authored label"), Exact(Editor->GetMarkdownText(), TEXT("[元の表示名](ueasset:") + Path + TEXT(")")));
	Editor->SetMarkdownText(TEXT("/asset"));
	Editor->TryApplySlashCommand(0, TEXT("/asset"));
	TestFalse(TEXT("Insert supports multiple assets"), bSingle);
	Editor->SetMarkdownText(TEXT("別のシート"));
	PickAsset({Path});
	PickSheet(Choice);
	TestTrue(TEXT("Delayed picker cannot modify a different sheet"), Exact(Editor->GetMarkdownText(), TEXT("別のシート")));
	return true;
}

#endif
