/** @file Selection, markup, spacing and caret regressions for all editable prose. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Documents/MDHarborSourceEdit.h"
#include "Framework/Text/ILayoutBlock.h"
#include "Framework/Text/SlateTextLayout.h"
#include "Framework/Text/TextLineHighlight.h"
#include "Markdown/Inline/MDHarborTextTags.h"
#include "Misc/AutomationTest.h"
#include "InputCoreTypes.h"
#include "Support/MDHarborTestText.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTextLayoutTest, "MDHarbor.Slate.TextLayout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise live editor fields and reparse the resulting Markdown, not just UI labels. */
bool FMDHarborTextLayoutTest::RunTest(const FString&)
{
	using namespace MDHarborTests;
	using namespace MDHarborInline::Format;
	using EType = EMDHarborMarkdownBlockType;
	using FEditor = SMDHarborMarkdownEditor;
	using FMarkdown = FMDHarborMarkdown;
	int32 Changes = 0;
	const TSharedRef<FEditor> Editor = SNew(FEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&](const FString&) { ++Changes; }));
	FString* Target = nullptr;
	TSharedPtr<SMDHarborTextBox> Box;
	const auto Prepare = [&](const FString& Source, int32 Block = 0, int32 Line = INDEX_NONE)
	{
		Editor->SetMarkdownText(Source);
		Editor->MarkEditingBlock(Block, Line);
		return Editor->TryGetActiveInlineTarget(Target, Box) && Box.IsValid() && Target;
	};
	// The displayed string is unchanged by these commands. Inspect the live layout before any rebuild.
	if (!TestTrue(TEXT("The workshop paragraph is editable"), Prepare(TEXT("確認用の控えは正午までに"))))
	{
		return false;
	}
	const TSharedPtr<FSlateTextLayout> Live = Box->VisualLayout.Pin();
	if (!TestTrue(TEXT("The editable layout is attached"), Live.IsValid()))
	{
		return false;
	}
	Live->UpdateIfNeeded();
	const float InitialHeight = Live->GetSize().Y;
	Box->SelectText(FTextLocation(0, 6), FTextLocation(0, 0));
	const auto HasMarker = [](const TSharedPtr<FSlateTextLayout>& Layout, int32 Begin, int32 End)
	{
		return Layout && !Layout->GetLineModels().IsEmpty()
			&& Layout->GetLineModels()[0].LineHighlights.ContainsByPredicate([Begin, End](const FTextLineHighlight& Item)
			{
				// Ignore the caret and selection that Slate adds to the same line.
				return Item.ZOrder == -11 && Item.Range == FTextRange(Begin, End);
			});
	};
	const int32 BeforeMark = Changes;
	Editor->ToggleInlineStyle(Highlight);
	TestTrue(TEXT("Mark paints the original range without switching modes"), HasMarker(Live, 0, 6));
	TestTrue(TEXT("Formatting preserves the reverse selection and emits one document edit"),
		Box->GetCursorLocation() == FTextLocation(0, 0) && Box->GetSelection().GetEnd() == FTextLocation(0, 6)
		&& Changes == BeforeMark + 1);
	Editor->ToggleInlineStyle(Size(180));
	TestTrue(TEXT("Resizing immediately relays out the text without losing its background"),
		InitialHeight > 0.f && Live->GetSize().Y > InitialHeight && HasMarker(Live, 0, 6));
	Editor->ToggleInlineStyle(Clear);
	TestTrue(TEXT("Clear restores original glyph height and removes the marker on the same widget"),
		Live == Box->VisualLayout.Pin() && !HasMarker(Live, 0, 6) && FMath::IsNearlyEqual(float(Live->GetSize().Y), InitialHeight)
		&& Exact(Editor->GetMarkdownText(), TEXT("確認用の控えは正午までに")));
	if (!TestTrue(TEXT("A heading exposes its inline field"), Prepare(TEXT("# 草原の朝"))))
	{
		return false;
	}
	Box->SelectText(FTextLocation(0, 3), FTextLocation(0, 1));
	const uint32 Generation = Editor->WidgetGeneration;
	const TFunction<bool()> OriginalGuard = Editor->TextMenuGuard();
	TestTrue(TEXT("The attached field accepts its own menu"), OriginalGuard());
	Editor->ToggleInlineStyle(Underline);
	TestFalse(TEXT("An earlier menu cannot write to this new revision"), OriginalGuard());
	Editor->ToggleInlineStyle(Highlight);
	Editor->ToggleInlineStyle(Size(150));
	Editor->ApplyInlineColorToActiveText(TEXT("#57A5FF"));
	Editor->ToggleInlineStyle(TEXT("**"));
	const FString Saved = Editor->GetMarkdownText();
	TestTrue(TEXT("Heading selection keeps every independent style"),
		Saved.Contains(TEXT("<u>")) && Saved.Contains(TEXT("<mark>")) && Saved.Contains(TEXT("font-size:150%"))
		&& Saved.Contains(TEXT("#57A5FF")) && Saved.Contains(TEXT("**")) && Exact(Editor->MakeInlineTextEditable(*Target), TEXT("草原の朝")));
	TestTrue(TEXT("Selection survives a sequence of edits"), Editor->WidgetGeneration == Generation
		&& Box->AnyTextSelected() && Box->GetSelection().GetBeginning() == FTextLocation(0, 1)
		&& Box->GetSelection().GetEnd() == FTextLocation(0, 3));
	if (!TestTrue(TEXT("Reopen as a heading"), Prepare(Saved) && Editor->Blocks[0].Type == EType::Heading))
	{
		return false;
	}
	Box->SelectText(FTextLocation(0, 1), FTextLocation(0, 3));
	TestTrue(TEXT("Reopened selection reports its actual format"), Editor->IsInlineMarkerActive(Underline)
		&& Editor->IsInlineMarkerActive(Highlight) && Editor->IsInlineMarkerActive(Size(150))
		&& Editor->IsInlineMarkerActive(TEXT("**")) && Editor->ActiveColorHex() == TEXT("#57A5FF"));
	const TFunction<bool()> SelectionGuard = Editor->TextMenuGuard();
	Box->SelectText(FTextLocation(0, 0), FTextLocation(0, 3));
	TestFalse(TEXT("Same caret with a different anchor invalidates a menu"), SelectionGuard());
	TestFalse(TEXT("Mixed text has no common bold mark"), Editor->IsInlineMarkerActive(TEXT("**")));
	TestFalse(TEXT("Mixed sizes have no common 150 percent mark"), Editor->IsInlineMarkerActive(Size(150)));
	Editor->ToggleInlineStyle(Clear);
	TestTrue(TEXT("Clear retains heading and unformatted characters"), Exact(Editor->GetMarkdownText(), TEXT("# 草原の朝")));

	const FString Member = TEXT("ueasset:/Script/Engine.Actor#property/Tags");
	const FString Sentence = TEXT("a [タグ](") + Member + TEXT(") b");
	if (!TestTrue(TEXT("An inline UE link remains an editable sentence"), Prepare(Sentence)))
	{
		return false;
	}
	TestTrue(TEXT("Chip highlights and hover metadata span exactly the authored caption"),
		Box->GetText().ToString() == TEXT("a タグ b") && HasMarker(Box->VisualLayout.Pin(), 2, 4)
		&& Box->ReferenceAt(FTextLocation(0, 2)) == Member && Box->ReferenceAt(FTextLocation(0, 3)) == Member
		&& Box->ReferenceAt(FTextLocation(0, 1)).IsEmpty() && Box->ReferenceAt(FTextLocation(0, 4)).IsEmpty()
		&& Editor->GetMarkdownText() == Sentence);
	for (const FString& Address : {FString(TEXT("https://example.invalid/guide")), FString(TEXT("mdharbor-spec:Design/Combat")),
		FString(TEXT("mdharbor-sheet:Design/Combat/Rules")), Member})
	{
		const FString Message = TEXT("a [タグ](") + Address + TEXT(") b");
		if (!TestTrue(TEXT("Every link kind has the same editable caption"), Prepare(Message)))
		{
			return false;
		}
		const TSharedPtr<FSlateTextLayout> Layout = Box->VisualLayout.Pin();
		if (!TestTrue(TEXT("Links share the same chip and exact hover span"),
			HasMarker(Layout, 2, 4) && Box->ReferenceAt(FTextLocation(0, 2)) == Address
			&& Box->ReferenceAt(FTextLocation(0, 3)) == Address && Box->ReferenceAt(FTextLocation(0, 4)).IsEmpty()))
		{
			return false;
		}
		Layout->UpdateIfNeeded();
		const FVector2D Begin = Layout->GetLocationAt(FTextLocation(0, 2), true);
		const FVector2D End = Layout->GetLocationAt(FTextLocation(0, 4), true);
		const float Y = Layout->GetVerticalDisplayOffset() + 2.f;
		const TOptional<FTextLocation> Icon = Box->InlineGlyphAt(*Layout, FVector2D(Begin.X + 2.f, Y));
		const TOptional<FTextLocation> Last = Box->InlineGlyphAt(*Layout, FVector2D(End.X - 1.f, Y));
		TestTrue(TEXT("Icon and last inset open the same target and adjacent text stays editable"),
			Icon && Last && Box->ReferenceAt(*Icon) == Address && Box->ReferenceAt(*Last) == Address
			&& !Box->InlineGlyphAt(*Layout, FVector2D(End.X + 200.f, Y))
			&& !Box->InlineGlyphAt(*Layout, FVector2D(Begin.X + 2.f, Y + 300.f)));
		TestTrue(TEXT("Decorations never insert synthetic characters into selection or source"),
			Box->GetText().ToString() == TEXT("a タグ b") && Exact(Editor->GetMarkdownText(), Message));
	}

	if (!Prepare(TEXT("x [前](https://a.invalid)**[太](https://a.invalid)**[後](https://a.invalid)[別](https://b.invalid) y")))
	{
		return false;
	}
	const TSharedPtr<FSlateTextLayout> Mixed = Box->VisualLayout.Pin();
	TestTrue(TEXT("Partial emphasis keeps a single chip while the adjacent URL gets its own"),
		HasMarker(Mixed, 2, 5) && HasMarker(Mixed, 5, 6) && !HasMarker(Mixed, 2, 3));
	Box->bCompositionPending = true;
	TestTrue(TEXT("A just-committed IME value cannot expose a stale link"), Box->ReferenceAt(FTextLocation(0, 2)).IsEmpty());
	Box->bCompositionPending = false;
	TestTrue(TEXT("The original link is available once the commit is settled"),
		Box->ReferenceAt(FTextLocation(0, 2)) == TEXT("https://a.invalid"));

	if (!Prepare(TEXT("x [同](https://a.invalid \"A\")[同](https://a.invalid \"B\") y")))
	{
		return false;
	}
	TestTrue(TEXT("Link titles distinguish adjacent captions with a common address"),
		HasMarker(Box->VisualLayout.Pin(), 2, 3) && HasMarker(Box->VisualLayout.Pin(), 3, 4));

	if (!Prepare(TEXT("x [\u0645\u0631\u062D](https://a.invalid)[日本語English折り返し確認](https://b.invalid) y")))
	{
		return false;
	}
	const TSharedPtr<FSlateTextLayout> Wrapped = Box->VisualLayout.Pin();
	Wrapped->SetLineHeightPercentage(2.f);
	Wrapped->SetWrappingWidth(108.f);
	Wrapped->UpdateIfNeeded();
	int32 Fragments = 0;
	bool bTestedRtl = false;
	for (const FTextLayout::FLineView& View : Wrapped->GetLineViews())
	{
		const float Top = View.OffsetY + Wrapped->GetVerticalDisplayOffset();
		const float Y = Top + View.TextHeight * .5f;
		for (const TSharedRef<ILayoutBlock>& Block : View.Blocks)
		{
			const FString Address = Block->GetRun()->GetRunInfo().MetaData.FindRef(TEXT("MDHarbor.Link"));
			if (Address.IsEmpty() || Block->GetBlockSize().X < 2.f)
			{
				continue;
			}
			const float X = Block->GetLocation().X;
			for (const float Edge : { X + 1.f, X + Block->GetBlockSize().X - 1.f })
			{
				const TOptional<FTextLocation> Hit = Box->InlineGlyphAt(*Wrapped, FVector2D(Edge, Y));
				TestTrue(TEXT("Both painted ends of a bidi fragment resolve its own URL"), Hit && Box->ReferenceAt(*Hit) == Address);
			}
			if (View.Size.Y > View.TextHeight + 2.f)
			{
				TestFalse(TEXT("The paragraph's extra line spacing never opens a link"),
					Box->InlineGlyphAt(*Wrapped, FVector2D(X + 1.f, Top + View.TextHeight + 1.f)).IsSet());
			}
			bTestedRtl |= Block->GetTextContext().TextDirection == TextBiDi::ETextDirection::RightToLeft;
			++Fragments;
		}
		TestTrue(TEXT("Neither gutter is part of a wrapped caption"),
			!Box->InlineGlyphAt(*Wrapped, FVector2D(-1.f, Y)) && !Box->InlineGlyphAt(*Wrapped, FVector2D(View.Size.X + 2.f, Y)));
	}
	TestTrue(TEXT("The test hit a right-to-left fragment and multiple rows"), bTestedRtl && Fragments >= 3 && Wrapped->GetLineViews().Num() > 1);

	if (!Prepare(TEXT("one [link](<guide.md> \"Title\") two")))
	{
		return false;
	}
	Box->SelectText(FTextLocation(0, 4), FTextLocation(0, 8));
	Editor->ToggleInlineStyle(Underline);
	Editor->ToggleInlineStyle(Highlight);
	Editor->ToggleInlineStyle(Clear);
	TestTrue(TEXT("Clear never drops link identity or title"), Exact(Editor->GetMarkdownText(), TEXT("one [link](<guide.md> \"Title\") two")));
	Box->GoTo(FTextLocation(0, 12));
	Editor->ToggleInlineStyle(Size(200));
	Editor->ToggleInlineStyle(Size(85));
	TestTrue(TEXT("Size replaces the previous pending size"), Editor->IsInlineMarkerActive(Size(85))
		&& !Editor->IsInlineMarkerActive(Size(200)) && Editor->TypingMarkers.Num() == 1);
	FString Typed = *Target;
	Editor->UpdateInlineTextFromEditable(Typed, TEXT("one link two!"));
	TestTrue(TEXT("Actual inserted character uses the final size"), Typed.Contains(TEXT("font-size:85%")) && !Typed.Contains(TEXT("200%")));
	Editor->ResetTypingFormat();

	// Unsupported or unfinished input must remain visible and retain a valid source map.
	for (const FString& Input : {FString(TEXT("<u>not closed")), FString(TEXT("<mark>unfinished")), FString(TEXT("<span style=\"font-size:900%\">huge</span>"))})
	{
		TArray<int32> Map;
		const FString Visible = Editor->MakeInlineTextEditable(Input, &Map);
		TestTrue(TEXT("Literal input survives incomplete or unsupported markup"), Exact(Input, Visible) && Map.Num() == Visible.Len() + 1);
	}
	FString Math = TEXT("\\*literal\\* $`a+b`$ end");
	TestTrue(TEXT("Editing inside math does not split or change its delimiters"),
		Editor->UpdateInlineTextFromEditable(Math, TEXT("*literal* a+2b end")) && Exact(Math, TEXT("\\*literal\\* $`a+2b`$ end")));
	// Removing a code face must not reinterpret the protected text as markup on reopen.
	for (const FString& Literal : {FString(TEXT("**literal**")), FString(TEXT("<u>ABC</u>")),
		FString(TEXT("[plan](map.md)")), FString(TEXT("x\\y"))})
	{
		for (const FString& Operation : {FString(Clear), FString(TEXT("`"))})
		{
			if (!Prepare(TEXT("prefix `") + Literal + TEXT("` suffix")))
			{
				return false;
			}
			Box->SelectText(FTextLocation(0, 7), FTextLocation(0, 7 + Literal.Len()));
			Editor->ToggleInlineStyle(Operation);
			const FString PlainSource = Editor->GetMarkdownText();
			TestFalse(TEXT("Removing code actually removes its delimiters"), PlainSource.Contains(TEXT("`")));
			if (!Prepare(PlainSource))
			{
				return false;
			}
			TestEqual(TEXT("Literal code text survives clearing or toggling"), Editor->MakeInlineTextEditable(*Target),
				FString(TEXT("prefix ")) + Literal + TEXT(" suffix"));
		}
	}
	// A reference without a label remains literal and must survive an edit next to it.
	FString EmptyLink = TEXT("前 [](ueasset:/Script/Engine.Actor) 後");
	const FString VisibleLink = Editor->MakeInlineTextEditable(EmptyLink);
	TestTrue(TEXT("An empty link preserves its readable destination"), Exact(VisibleLink, EmptyLink));
	TestTrue(TEXT("Editing after an empty label preserves the destination"),
		Editor->UpdateInlineTextFromEditable(EmptyLink, VisibleLink + TEXT("で"))
		&& Exact(EmptyLink, TEXT("前 [](ueasset:/Script/Engine.Actor) 後で")));
	FString InlineImage = TEXT("Plan ![Pond](<map file.png> \"Map\") here");
	const FString Shown = Editor->MakeInlineTextEditable(InlineImage);
	const int32 Alt = Shown.Find(TEXT("Pond"));
	const FString OriginalImage = InlineImage;
	TestTrue(TEXT("A partial alt edit keeps the image and title exactly once"),
		Editor->UpdateInlineTextFromEditable(InlineImage, Shown.Replace(TEXT("Pond"), TEXT("Ponds")), FIntPoint(Alt, Alt + 4))
		&& Exact(InlineImage, TEXT("Plan ![Ponds](<map file.png> \"Map\") here")));
	// A partial selection can cut through a localized prefix. No part of that prefix is authored text.
	FString Clipped = OriginalImage;
	const int32 MidCaption = FString(TEXT("Plan ")).Len() + 1;
	TestTrue(TEXT("Deleting up to the middle of an image caption keeps the full alt text"),
		Editor->UpdateInlineTextFromEditable(Clipped, Shown.Mid(MidCaption), FIntPoint(0, MidCaption))
		&& Exact(Clipped, TEXT("![Pond](<map file.png> \"Map\") here")));
	TestTrue(TEXT("Only the authored part of a sliced label is serialized"),
		Exact(Editor->SliceInlineMarkdown(OriginalImage, Alt + 1, Alt + 3), TEXT("![on](<map file.png> \"Map\")")));
	FString WithEmptyLabel = TEXT("Plan ![](map.png) here");
	const FString EmptyShown = Editor->MakeInlineTextEditable(WithEmptyLabel);
	TestTrue(TEXT("An empty caption still represents a single image after slicing"),
		Editor->UpdateInlineTextFromEditable(WithEmptyLabel, EmptyShown.Mid(MidCaption), FIntPoint(0, MidCaption))
		&& Exact(WithEmptyLabel, TEXT("![](map.png) here")));
	if (!Prepare(InlineImage))
	{
		return false;
	}
	Box->SelectText(FTextLocation(0, Alt), FTextLocation(0, Alt + 2));
	FEditor::FLinkSelection Selection;
	TestFalse(TEXT("Partial image labels cannot become a second link"), Editor->ReadLinkSelection(Selection));
	Editor->ToggleInlineStyle(Underline);
	TestTrue(TEXT("Partial image styling leaves one unchanged image"), Exact(Editor->GetMarkdownText(), InlineImage));

	FString EmptyAlt = OriginalImage;
	TestTrue(TEXT("Deleting the alt text never persists a localized prefix"),
		Editor->UpdateInlineTextFromEditable(EmptyAlt, Shown.Replace(TEXT("Pond"), TEXT("")))
		&& Exact(EmptyAlt, TEXT("Plan ![](<map file.png> \"Map\") here")));
	FString AfterImage = OriginalImage;
	TestTrue(TEXT("Typing at the image's right boundary writes ordinary text"),
		Editor->UpdateInlineTextFromEditable(AfterImage, Shown.Replace(TEXT("Pond"), TEXT("Pond!")))
		&& Exact(AfterImage, TEXT("Plan ![Pond](<map file.png> \"Map\")! here")));
	Box->GoTo(FTextLocation(0, Alt + 1));
	TestTrue(TEXT("Enter within image alt text never duplicates its destination"),
		Editor->HandleWritingKey(0, INDEX_NONE, FKeyEvent(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0))
		&& Editor->Blocks.Num() == 2 && Editor->Blocks[0].Text.EndsWith(TEXT(" \"Map\")"))
		&& Editor->Blocks[1].Text == TEXT(" here"));
	// Check the default, changed and reset forms in both paragraph and container syntax.
	for (const TCHAR* Body : {TEXT("Text"), TEXT("## Title"), TEXT("> First\n> Second"), TEXT(":::note info\nBody\n:::"),
		TEXT("<details open>\n<summary>Title</summary>\n\nBody\n\n</details>"), TEXT("7. Bread\n8. Soup"), TEXT("- [x] Fruit\n- [ ] Water")})
	{
		const int32 Row = *Body == TEXT('-') || *Body == TEXT('7') ? 0 : INDEX_NONE;
		if (!TestTrue(FString::Printf(TEXT("Editable body for %s"), Body), Prepare(Body, 0, Row)))
		{
			continue;
		}
		const EMDHarborMarkdownBlockType Type = Editor->Blocks[0].Type;
		const FString Before = Editor->MakeInlineTextEditable(*Target);
		Box->SelectText(FTextLocation(0, 0), FTextLocation(0, 1));
		const uint32 OldGeneration = Editor->WidgetGeneration;
		const int32 ChangeStart = Changes;
		Editor->ApplySpacing(150, 8);
		Editor->ApplySpacing(150, 8);
		Editor->ApplySpacing(900, -1);
		TestTrue(TEXT("No-op and invalid spacing do not create undo records"), Changes == ChangeStart + 1);
		TestTrue(TEXT("Reflow leaves the active field and selection intact"), OldGeneration == Editor->WidgetGeneration && Box->AnyTextSelected());
		Editor->ToggleInlineStyle(Underline);
		Editor->ApplyTextAlignmentToActiveSelection(TEXT("right"));
		TestTrue(TEXT("Alignment keeps the native selection"), Box->AnyTextSelected());
		const FString Formatted = Editor->GetMarkdownText();
		TArray<FMDHarborMarkdownBlock> Blocks;
		FMarkdown::Parse(Formatted, Blocks);
		if (!TestTrue(FString::Printf(TEXT("Layout is folded into one block for %s"), Body), Blocks.Num() == 1 && Blocks[0].Type == Type))
		{
			continue;
		}
		TestTrue(TEXT("Spacing and alignment survive a disk round trip"), Blocks[0].TextLayout.LinePercent == 150
			&& Blocks[0].TextLayout.After == 8 && Blocks[0].TextAlignment == TEXT("right"));
		const FString& Value = Row == INDEX_NONE ? Blocks[0].Text : Blocks[0].Lines[Row];
		TestTrue(TEXT("Formatted body is readable with the same content"), Exact(Editor->MakeInlineTextEditable(Value), Before)
			&& Value.Contains(TEXT("<u>")));
		Editor->ApplyTextAlignmentToActiveSelection(TEXT("left"));
		Editor->ApplySpacing(0, 0);
		TestFalse(TEXT("Default alignment and spacing leave no metadata"), Editor->GetMarkdownText().Contains(TEXT("mdharbor-text:")));
	}

	if (!Prepare(TEXT("First\n\nSecond\n\nThird")))
	{
		return false;
	}
	if (!TestTrue(TEXT("Select to the start of the third paragraph"), Editor->SelectProse({0, INDEX_NONE, 1}, {2, INDEX_NONE, 0})))
	{
		return false;
	}
	const int32 ChangeStart = Changes;
	Editor->ApplySpacing(175, 16);
	TestTrue(TEXT("Paragraph range excludes a final zero-width row and emits one change"),
		Editor->Blocks[0].TextLayout.LinePercent == 175 && Editor->Blocks[1].TextLayout.After == 16
		&& Editor->Blocks[2].TextLayout.After == 0 && Editor->ProseRange.IsSet() && Changes == ChangeStart + 1);
	Editor->ToggleInlineStyle(Highlight);
	TestTrue(TEXT("A multi-paragraph mark applies across the intended rows only"),
		Editor->Blocks[0].Text.Contains(TEXT("<mark>")) && Editor->Blocks[1].Text.Contains(TEXT("<mark>"))
		&& Editor->Blocks[2].Text == TEXT("Third"));
	const TSharedPtr<SMDHarborTextBox> First = Editor->ProseBox({0, INDEX_NONE});
	const TSharedPtr<SMDHarborTextBox> Second = Editor->ProseBox({1, INDEX_NONE});
	TestTrue(TEXT("Both live paragraphs show the mark before reopening"), First && Second
		&& HasMarker(First->VisualLayout.Pin(), 1, 5) && HasMarker(Second->VisualLayout.Pin(), 0, 6));
	for (const TCHAR* Mark : {static_cast<const TCHAR*>(Underline), static_cast<const TCHAR*>(Highlight)})
	{
		FMDHarborSourceEdit Edit{TEXT("abc"), 1, 2};
		Edit.ToggleMarker(Mark);
		TestTrue(TEXT("Source toggle preserves the selected text"), Edit.Text.Mid(Edit.Start, Edit.End - Edit.Start) == TEXT("b"));
		Edit.ToggleMarker(Mark);
		TestTrue(TEXT("Source toggle handles asymmetric HTML tags"), Exact(Edit.Text, TEXT("abc")) && Edit.Start == 1 && Edit.End == 2);
	}
	return true;
}

#endif
