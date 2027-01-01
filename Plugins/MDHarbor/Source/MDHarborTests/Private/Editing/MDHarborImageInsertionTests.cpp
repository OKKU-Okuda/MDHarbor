/** @file MDHarborImageInsertionTests.cpp
 * Test media selection, file drops and Markdown insertion with synthetic inputs.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "Input/DragAndDrop.h"
#include "Misc/AutomationTest.h"
#include "Support/MDHarborTestStorage.h"

/** Inline and block image insertion. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborImageInsertionTest, "MDHarbor.Slate.ImageInsertion", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Place synthetic media at a selection, undo the paste and preserve surrounding text. */
bool FMDHarborImageInsertionTest::RunTest(const FString& Parameters)
{
	FMDHarborDocument Document;
	int32 Changes = 0;
	TArray<FString> Images;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor)
		.OnImageInsertRequested(FOnMDHarborImageInsertRequested::CreateLambda([&Images]() { return Images; }))
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&](const FString& Text)
		{
			++Changes;
			Document.Edit(Text, 1., true);
		}));
	const auto Open = [&](const FString& Source)
	{
		Editor->SetMarkdownText(Source);
		Document.Open(Source);
		Changes = 0;
	};
	const FString Prefix = TEXT("\r\n#   先頭の見出しには余白があり、画像断片よりも長い原文です。  \r\n\r\n\r\n");
	const FString Suffix = TEXT("\n\n後続の本文\r\n");
	const FString Original = Prefix + TEXT("/image") + Suffix;
	Open(Original);
	TestTrue(TEXT("Cancel keeps the slash command"), Editor->TryApplySlashCommand(1, TEXT("/image"))
		&& Changes == 0 && Editor->GetMarkdownText() == Original);

	Images.Add(TEXT("![確認](mdh-test-a.missing)"));
	if (!TestTrue(TEXT("Insert one image at the command"), Editor->TryApplySlashCommand(1, TEXT("/image"))
		&& Editor->Blocks.Num() == 3 && Editor->Blocks[1].Type == EMDHarborMarkdownBlockType::Image))
	{
		return false;
	}
	const FString Image = FMDHarborMarkdown::ComposeBlock(Editor->Blocks[1]);
	TestTrue(TEXT("Patch the absolute slash range only"), Changes == 1 && Editor->GetMarkdownText() == Prefix + Image + Suffix
		&& Editor->Blocks[1].SourceStartOffset == Prefix.Len() && Editor->Blocks[1].SourceEndOffset == Prefix.Len() + Image.Len());
	Editor->OnProseChanged(FText::FromString(TEXT("追記")), 2);
	TestEqual(TEXT("Later edits use the adjusted offsets"), Editor->GetMarkdownText(), Prefix + Image + TEXT("\n\n追記\r\n"));
	int32 Offset = INDEX_NONE;
	TestTrue(TEXT("Undo twice restores all original text and whitespace"), Document.Undo(Offset)
		&& Document.GetText() == Prefix + Image + Suffix && Document.Undo(Offset) && Document.GetText() == Original && !Document.CanUndo());

	Open(TEXT("/image\n\n") + Prefix.TrimStart());
	TestTrue(TEXT("The first command cannot consume the next block"), Editor->TryApplySlashCommand(0, TEXT("/image"))
		&& Editor->GetMarkdownText() == Image + TEXT("\n\n") + Prefix.TrimStart());
	Open(Original);
	Images.Add(TEXT("![別の図](mdh-test-b.missing)"));
	if (!TestTrue(TEXT("One command can insert multiple images"), Editor->TryApplySlashCommand(1, TEXT("/image"))
		&& Changes == 1 && Editor->Blocks.Num() == 4))
	{
		return false;
	}
	TestEqual(TEXT("Preserve mixed gaps and use document line endings for new separators"), Editor->GetMarkdownText(),
		Prefix + Image + TEXT("\r\n\r\n") + FMDHarborMarkdown::ComposeBlock(Editor->Blocks[2]) + Suffix);

	// Supply the enumerated file list without touching the system clipboard.
	const TArray<FString> Copied = {TEXT("工程 01.png"), TEXT("工程 02.jpg")};
	TArray<FString> Imported;
	Editor->OnImageFilesDropped.BindLambda([&](const TArray<FString>& Files, int32 InsertAt)
	{
		Imported = Files;
		Editor->InsertMarkdownSnippet(FString::Join(Images, TEXT("\n\n")), InsertAt);
	});
	const FString Article = TEXT("残す段落\r\n\r\n後続の段落");
	Open(Article);
	Editor->MarkEditingBlock(0);
	TestTrue(TEXT("Paste into the current paragraph inserts files immediately after it in one edit"),
		Editor->PasteMediaFiles(Copied) && Imported == Copied && Changes == 1 && Editor->Blocks.Num() == 4
		&& Editor->GetMarkdownText() == TEXT("残す段落\r\n\r\n") + FString::Join(Images, TEXT("\r\n\r\n")) + TEXT("\r\n\r\n後続の段落"));
	TestTrue(TEXT("Undo all pasted files at once"), Document.Undo(Offset) && Document.GetText() == Article && !Document.CanUndo());
	Editor->SetMarkdownText(Article, true);
	TestFalse(TEXT("Pasting in reading mode cannot import files"), Editor->PasteMediaFiles(Copied));
	Open(FString());
	TestTrue(TEXT("Pasting into an empty sheet does not add an extra empty line"), Editor->PasteMediaFiles(Copied)
		&& Editor->Blocks.Num() == 2 && Editor->GetMarkdownText() == FString::Join(Images, TEXT("\n\n")));
	Editor->OnImageFilesDropped.Unbind();
	if (!TestTrue(TEXT("Undo the first image paste"), Document.Undo(Offset) && Document.GetText().IsEmpty()))
	{
		return false;
	}
	Editor->SetMarkdownText(Document.GetText(), false, Offset, true);
	TestTrue(TEXT("Empty sheet restores the insertion point"), Editor->PendingFocusMultiLineTextBox.IsValid()
		&& Editor->PendingFocusCursorOffset == 0 && !Editor->HasBlockSelection());

	// Keep the preview size transient throughout a multi-frame drag.
	Open(Image);
	const FVector2D Reference(420., 160.);
	for (int32 I = 1; I <= 105; ++I)
	{
		Editor->ResizeImage(0, Reference, FVector2D(-I, 0.), false);
	}
	TestTrue(TEXT("Resize previews track the press position without a draft"), Editor->ImageWidth(0) == 75
		&& Editor->SelectedImageIndex() == 0 && Changes == 0 && Editor->GetMarkdownText() == Image);
	Editor->ResizeImage(0, Reference, FVector2D(-105., 0.), true);
	TestTrue(TEXT("A whole drag takes one undo"), Changes == 1 && Editor->Blocks[0].MediaWidthPercent == 75
		&& Document.Undo(Offset) && Document.GetText() == Image && !Document.CanUndo());
	Open(Image);
	Editor->ResizeImage(0, Reference, FVector2D(36., 0.), false);
	Editor->ResizeImage(0, Reference, FVector2D::ZeroVector, true);
	TestTrue(TEXT("Returning to the start creates no edit"), Changes == 0 && Editor->GetMarkdownText() == Image);
	Editor->SelectSingleBlock(0);
	Editor->ExecuteElementContextAction(EMDHarborMarkdownElementAction::SetMediaAlignCenter, 0);
	Editor->ResizeImage(0, Reference, FVector2D(105., 0.), true);
	TestTrue(TEXT("Centered resize grows from both sides"), Editor->ImageWidth(0) == 150 && Editor->Blocks[0].MediaAlignment == TEXT("center"));
	Editor->SetImageWidth(0, 50);
	TestEqual(TEXT("Preset width and drag share the same model"), Editor->ImageWidth(0), 50);

	// Keep layout behavior distinct from the legacy 100% preview scale.
	using EMode = FMDHarborImageLayout::EMode;
	const FMDHarborImageLayout Fill{EMode::Fill};
	TestTrue(TEXT("Fill follows a wider page without stretching the image"),
		Fill.Measure({200., 100.}, {420., 260.}, 100, 960.).Equals({960., 480.}));
	TestTrue(TEXT("Fit the same image in a narrow cell"),
		Fill.Measure({200., 100.}, {420., 260.}, 100, 65.).Equals({65., 32.5}));
	TestTrue(TEXT("Original sizing downscales only when necessary"),
		FMDHarborImageLayout{EMode::Original}.Measure({800., 600.}, {420., 260.}, 100, 940.).Equals({800., 600.}));
	Open(Image);
	Editor->SetImageLayout(0, Fill);
	const FString Filled = Editor->GetMarkdownText();
	TestTrue(TEXT("Ordinary Markdown readers see a full width HTML image"),
		Filled.Contains(TEXT("width=\"100%\"")) && Filled.Contains(TEXT("data-mdharbor-size=\"fill\"")));
	Open(Filled);
	TestTrue(TEXT("Fill survives a save and reload"), Editor->ImageLayoutAt(0) == Fill);
	Editor->ResizeImage(0, Reference, FVector2D(-100., 0.), false, 940.);
	TestTrue(TEXT("Dragging a full-width image previews the measured width without writing"), Changes == 0
		&& Editor->ImageLayoutAt(0) == FMDHarborImageLayout{EMode::Pixels, 840});
	Editor->ResizeImage(0, Reference, FVector2D(-100., 0.), true, 940.);
	TestTrue(TEXT("Release writes a single browser-compatible pixel width"), Changes == 1
		&& Editor->GetMarkdownText().Contains(TEXT("width=\"840\"")) && !Editor->GetMarkdownText().Contains(TEXT("data-mdharbor-size")));
	TestTrue(TEXT("Undo restores the responsive mode"), Document.Undo(Offset) && Document.GetText() == Filled);
	Open(TEXT("![figure](test.missing){width=fill align=right}"));
	TestTrue(TEXT("Trailing layout shorthand"), Editor->ImageLayoutAt(0) == Fill && Editor->Blocks[0].MediaAlignment == TEXT("right"));
	Editor->SetImageLayout(0, {EMode::Original});
	const FString Natural = Editor->GetMarkdownText();
	Open(Natural);
	TestTrue(TEXT("Original size round trip"), Editor->ImageLayoutAt(0).Mode == EMode::Original);
	Editor->SetImageWidth(0, 100);
	TestTrue(TEXT("Selecting a scale leaves the responsive mode"),
		Editor->ImageLayoutAt(0).Mode == EMode::Percent && !Editor->GetMarkdownText().Contains(TEXT("data-mdharbor-size")));
	Open(TEXT("<img alt=\"width=fill\" width=\"320\" src=\"test.missing\" />"));
	TestTrue(TEXT("Unadorned HTML width denotes pixels"), Editor->ImageLayoutAt(0) == FMDHarborImageLayout{EMode::Pixels, 320});

	// Overlapping replacements must be recomputed against the full document.
	FMDHarborBlockSource Model;
	TArray<FMDHarborMarkdownBlock> Blocks;
	FMDHarborMarkdown::Parse(Original, Blocks);
	if (!TestEqual(TEXT("Parse three source blocks"), Blocks.Num(), 3))
	{
		return false;
	}
	Model.Load(Original, Blocks);
	Blocks[1].Text = TEXT("置換");
	Blocks[1].SourceStartOffset = 0;
	Blocks[1].SourceEndOffset = Images[0].Len();
	Model.Update(Blocks, 1);
	TestEqual(TEXT("Reject overlap with the previous block"), Model.GetText(), Prefix + TEXT("置換") + Suffix);
	Blocks[1].Text = TEXT("次の置換");
	Blocks[1].SourceEndOffset = Model.GetText().Len();
	Model.Update(Blocks, 1);
	TestEqual(TEXT("Reject overlap with the next block"), Model.GetText(), Prefix + TEXT("次の置換") + Suffix);

	// Automatic conversion must preserve prose following a leading image.
	Open(FString());
	const FString Mixed = TEXT("![配置図(試作)](図(1).missing) 右の[説明(1)](https://example.invalid/a_(b(c)))を参照");
	const FString Visible = NSLOCTEXT("MDHarbor", "InlineImagePrefix", "Image: ").ToString()
		+ TEXT("配置図(試作) 右の説明(1)を参照");
	const TSharedPtr<SMDHarborTextBox> Box = Editor->ProseBox({0, INDEX_NONE});
	if (!TestTrue(TEXT("First paragraph exists"), Box.IsValid()))
	{
		return false;
	}
	Box->SetText(FText::FromString(Mixed));
	Box->GoTo(ETextLocation::EndOfDocument);
	Editor->OnProseChanged(FText::FromString(Mixed), 0);
	Editor->ApplyPendingTextTransform(0., 0.f);
	TestTrue(TEXT("Pasting an inline image keeps the following caption and nested link target"),
		Editor->Blocks.Num() == 1 && Editor->Blocks[0].Type == EMDHarborMarkdownBlockType::Paragraph
		&& Editor->GetMarkdownText() == Mixed && Box->GetText().ToString() == Visible);
	Editor->OnProseChanged(FText::FromString(Visible + TEXT("。")), 0);
	const FString Edited = Editor->GetMarkdownText();
	TestTrue(TEXT("Continue writing after an image and a link"), Edited.Contains(TEXT("図(1).missing"))
		&& Edited.Contains(TEXT("https://example.invalid/a_(b(c))")) && Editor->MakeInlineTextEditable(Edited) == Visible + TEXT("。"));

	// Use a synthetic document path. No remote requests or external image files are needed.
	MDHarborTests::FStorage Scratch;
	Editor->SetImageBaseDir(Scratch.Root / TEXT("Sheets"));
	const FString Caption = TEXT("[![Map [North]](<../Attachments/map%20one.png?v=3#north> \"A & B\")](guide.md)");
	const FString Sample = TEXT("\x60![code](sample.png)\x60 ");
	FString Local;
	TestTrue(TEXT("Look up only the local image inside a linked caption"),
		Editor->TryResolveInlineImagePath(Sample + Caption, Local) && Local == Scratch.Root / TEXT("Attachments/map one.png"));
	TestTrue(TEXT("Use the same decoding for a standalone media block"),
		Editor->ResolveMediaPath(TEXT("%3C../Attachments/map%20one.png%3E")) == Local);
	const FString Encoded = TEXT("../Attachments/%E5%9B%B3%20%231.png?rev=2#crop");
	const FString Expected = Scratch.Root / TEXT("Attachments/図 #1.png");
	TestTrue(TEXT("Decode an escaped hash only after identifying the fragment"), Editor->ResolveMediaPath(Encoded) == Expected
		&& Editor->TryResolveInlineImagePath(TEXT("![図](<") + Encoded + TEXT("> \"title\")"), Local) && Local == Expected);
	TestTrue(TEXT("Keep raw Unicode and literal plus signs"), Editor->ResolveMediaPath(TEXT("../Attachments/生+%e5%9b%b3.jpg"))
		== Scratch.Root / TEXT("Attachments/生+図.jpg"));
	for (const TCHAR* Invalid : {TEXT("%2e%2e/out.png"), TEXT(".%2e/out.png"), TEXT("%2Fout.png"), TEXT("%5cout.png"),
		TEXT("%252e%252e%252Fout.png"), TEXT("%00bad.png"), TEXT("%C0%AFbad.png"), TEXT("%E5%9B.png")})
	{
		TestTrue(TEXT("Refuse unsafe or invalid UTF-8 path escapes"), Editor->ResolveMediaPath(FString(TEXT("../Attachments/")) + Invalid).IsEmpty());
	}
	TestTrue(TEXT("Never probe a URI as a preview file"), Editor->ResolveMediaPath(TEXT("https://example.invalid/image.png")).IsEmpty()
		&& Editor->ResolveMediaPath(TEXT("file:///private.png")).IsEmpty()
		&& Editor->ResolveMediaPath(TEXT("ueasset:/Script/Engine.Actor#function/Test")).IsEmpty());

	const FString Header = TEXT("| Photo | Id |\n| --- | --- |\n| ");
	const FString Tail = TEXT(" | 1 |");
	Open(Header + Sample + Caption + Tail);
	if (!TestTrue(TEXT("Parse a table with a linked image"), Editor->Blocks.Num() == 1
		&& Editor->Blocks[0].TableRows.IsValidIndex(1) && Editor->Blocks[0].TableRows[1].IsValidIndex(0)))
	{
		return false;
	}
	Editor->AdjustTableCellImageWidthPercent(0, 1, 0, 0, -25.f, 100.f);
	const FString Converted = Sample + TEXT("[<img src=\"../Attachments/map%20one.png?v=3#north\" alt=\"Map [North]\" title=\"A &amp; B\" width=\"75%\" />](guide.md)");
	TestEqual(TEXT("Retain link, title, alt, query and code example on resize"), Editor->Blocks[0].TableRows[1][0], Converted);
	TestEqual(TEXT("Read a width inside the outer link"), Editor->GetTableCellImageWidthPercent(0, 1, 0, 0), 75);

	const FString OriginalTag = TEXT("<img title='one > two' width='55%' src='../Attachments/a.png' data-tag='A' />");
	Open(Header + OriginalTag + Tail);
	if (!TestTrue(TEXT("Parse HTML image attributes"), Editor->Blocks.Num() == 1
		&& Editor->Blocks[0].TableRows.IsValidIndex(1) && Editor->Blocks[0].TableRows[1].IsValidIndex(0)))
	{
		return false;
	}
	Editor->AdjustTableCellImageWidthPercent(0, 1, 0, 0, -10.f, 100.f);
	TestEqual(TEXT("Patch only the existing HTML width"), Editor->Blocks[0].TableRows[1][0], OriginalTag.Replace(TEXT("55%"), TEXT("45%")));
	return true;
}

/** Desktop media drops in a sheet. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborDropMediaTest, "MDHarbor.Slate.DropMedia",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Route ordered file lists through drop targets and undo the entire change at once. */
bool FMDHarborDropMediaTest::RunTest(const FString& Parameters)
{
	// Simulate the desktop file list passed to Slate without opening real files.
	TArray<FString> Received;
	int32 At = 0;
	const TSharedRef<SMDHarborMarkdownEditor> Cell = SNew(SMDHarborMarkdownEditor).MinimumMode(true)
		.OnImageFilesDropped(FOnMDHarborImageFilesDropped::CreateLambda([&](const TArray<FString>& Files, int32 InsertAt)
		{
			Received = Files;
			At = InsertAt;
		}));
	const TSharedRef<FExternalDragOperation> Files = FExternalDragOperation::NewFiles({TEXT("搬送図.PNG"), TEXT("表.csv"), TEXT("組立.jpg")});
	const FDragDropEvent Event(FPointerEvent(), Files);
	TestTrue(TEXT("Only accepted media reach the target cell"), Cell->OnDragOver(FGeometry(), Event).IsEventHandled()
		&& Cell->OnDrop(FGeometry(), Event).IsEventHandled() && At == INDEX_NONE
		&& Received == TArray<FString>({TEXT("搬送図.PNG"), TEXT("組立.jpg")}));
	const FDragDropEvent Other(FPointerEvent(), FExternalDragOperation::NewFiles({TEXT("説明.md")}));
	TestFalse(TEXT("Other drops still bubble"), Cell->OnDrop(FGeometry(), Other).IsEventHandled());

	const FString Input = TEXT("先頭の文章  \r\n\r\n次の説明\r\n\r\n末尾の注記");
	const FString Images = TEXT("![工程図](first.missing)\n\n![詳細](second.missing)");
	FMDHarborDocument Document;
	Document.Open(Input);
	int32 Changes = 0;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&](const FString& Markdown)
		{
			Document.Edit(Markdown, 1., false);
			++Changes;
		}));
	Editor->SetMarkdownText(Input);
	Editor->InsertMarkdownSnippet(Images, 1);
	const FString Expected = TEXT("先頭の文章  \r\n\r\n![工程図](first.missing)\r\n\r\n![詳細](second.missing)\r\n\r\n次の説明\r\n\r\n末尾の注記");
	TestEqual(TEXT("Drop into the middle preserves order, surrounding text and source EOL"), Editor->GetMarkdownText(), Expected);
	int32 Caret = INDEX_NONE;
	TestTrue(TEXT("One undo restores the entire document"), Changes == 1 && Document.Undo(Caret)
		&& Document.GetText() == Input && !Document.CanUndo());
	return true;
}

/** Media parsing and alignment. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborMediaSyntaxTest, "MDHarbor.Markdown.MediaSyntax",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Preserve escaped paths, nested parentheses and neighboring text during conversion. */
bool FMDHarborMediaSyntaxTest::RunTest(const FString& Parameters)
{
	using EType = EMDHarborMarkdownBlockType;
	TArray<FMDHarborMarkdownBlock> Blocks;
	const auto Read = [&](const FString& Source, EType Type)
	{
		FMDHarborMarkdown::Parse(Source, Blocks);
		return Blocks.Num() == 1 && Blocks[0].Type == Type;
	};
	const FString Captioned[] = {
		TEXT("![図](a.missing) 配置の補足"), TEXT("![図](a.missing) (補足)"), TEXT("![図](a.missing) ![別](b.missing)"),
		TEXT("![図](a.missing) {補足}"), TEXT("![図](a.missing){width=70%} 右上"), TEXT("![図](a(1).missing"),
		TEXT("<img src=\"a.missing\" /> 右の補足"), TEXT("<video src=\"a.missing\"></video> 補足"),
		TEXT("[画面](mdharbor-sheet:資料/設定) (説明)")
	};
	for (const FString& Source : Captioned)
	{
		TestTrue(TEXT("Keep the complete text if a media block cannot represent it"),
			Read(Source, EType::Paragraph) && FMDHarborMarkdown::ComposeBlock(Blocks[0]).Equals(Source, ESearchCase::CaseSensitive));
	}

	const FString Image = TEXT("![試作(1) [右]](<資料/画像 (1).missing>){width=70% align=center}");
	if (!TestTrue(TEXT("Standalone image still accepts size and alignment"), Read(Image, EType::Image)
		&& Blocks[0].Text == TEXT("試作(1) [右]") && Blocks[0].LinkTarget == TEXT("資料/画像 (1).missing")
		&& Blocks[0].MediaWidthPercent == 70 && Blocks[0].MediaAlignment == TEXT("center")))
	{
		return false;
	}
	const FString Saved = FMDHarborMarkdown::ComposeBlock(Blocks[0]);
	TestTrue(TEXT("Reload generated HTML image"), Read(Saved, EType::Image)
		&& Blocks[0].Text == TEXT("試作(1) [右]") && Blocks[0].LinkTarget == TEXT("資料/画像 (1).missing"));
	if (!TestTrue(TEXT("Explorer file name becomes plain alt text"), Read(
		TEXT("![設備 A&B \\[試作\\] (2)](<資料/設備 A&B [試作] (2).missing>)"), EType::Image)
		&& Blocks[0].Text == TEXT("設備 A&B [試作] (2)")))
	{
		return false;
	}
	const FString Resized = FMDHarborMarkdown::ComposeBlock(Blocks[0]);
	TestTrue(TEXT("The HTML alt attribute escapes HTML only"), Resized.Contains(TEXT("alt=\"設備 A&amp;B [試作] (2)\""))
		&& Read(Resized, EType::Image) && Blocks[0].LinkTarget == TEXT("資料/設備 A&B [試作] (2).missing"));
	TestTrue(TEXT("Quoted angle bracket inside an HTML attribute"), Read(TEXT("<img src=\"a.missing\" alt=\"A > B\" />"), EType::Image)
		&& Blocks[0].Text == TEXT("A > B"));
	TestTrue(TEXT("Video without a caption stays a video"), Read(TEXT("<video controls src=\"v(1).missing\"></video>"), EType::Video)
		&& Blocks[0].LinkTarget == TEXT("v(1).missing"));
	TestTrue(TEXT("Parentheses within a sheet name and label"), Read(TEXT("[設定(仮)](mdharbor-sheet:資料/設定(案))"), EType::SpecLink)
		&& Blocks[0].Text == TEXT("設定(仮)") && Blocks[0].LinkTarget == TEXT("mdharbor-sheet:資料/設定(案)"));

	const FString Plain = TEXT("SM_Item_A C:\\Game\\Board [詳細(仮)](https://example.invalid/a(b(c))) ![図(1)](a(1).missing) 続き");
	if (!TestTrue(TEXT("Text with inline media"), Read(Plain, EType::Paragraph)))
	{
		return false;
	}
	Blocks[0].TextAlignment = TEXT("center");
	const FString Aligned = FMDHarborMarkdown::ComposeBlock(Blocks[0]);
	TestTrue(TEXT("Alignment preserves paths, underscores, media and nested parentheses"),
		Aligned.Contains(TEXT("href=\"https://example.invalid/a(b(c))\"")) && Aligned.Contains(TEXT("src=\"a(1).missing\""))
		&& Read(Aligned, EType::Paragraph) && Blocks[0].Text == Plain);
	return true;
}

#endif
