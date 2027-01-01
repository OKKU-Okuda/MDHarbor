/** @file MDHarborInlineParser.cpp
 * Parse inline Markdown and record visible offsets without allocating a source suffix for each character.
 */
#include "UI/Editor/Formatting/MDHarborInlineRuns.h"
#include "Markdown/MDHarborMarkdownSyntax.h"
#include "Markdown/Inline/MDHarborTextTags.h"

#include "Markdown/MDHarborInlineSyntax.h"
#include "Markdown/Inline/MDHarborMarkdownInline.h"
#include "UI/Editor/Formatting/MDHarborFormatValues.h"

namespace MDHarborMarkdownEditor
{
	/** Check whether two adjacent spans can share markers without losing target or style information. */
	bool CanMergeInlineRuns(const FInlinePreviewRun& Left, const FInlinePreviewRun& Right)
	{
		return !Left.bImage && !Right.bImage && !Left.bFootnote && !Right.bFootnote
			&& Left.bCode == Right.bCode && !Left.bMath && !Right.bMath
			&& Left.bEscaped == Right.bEscaped
			&& Left.bUnderline == Right.bUnderline && Left.bHighlight == Right.bHighlight
			&& Left.SizePercent == Right.SizePercent
			&& Left.bBold == Right.bBold
			&& Left.bItalic == Right.bItalic
			&& Left.bStrike == Right.bStrike
			&& Left.bLink == Right.bLink
			&& Left.bAssetLink == Right.bAssetLink
			&& Left.bSpecLink == Right.bSpecLink
			&& Left.LinkTarget.Equals(Right.LinkTarget, ESearchCase::CaseSensitive)
			&& Left.LinkFormat == Right.LinkFormat
			&& Left.ColorHex == Right.ColorHex
			&& Left.Color == Right.Color;
	}

	/** Combine compatible adjacent runs to limit allocations and marker noise. */
	void AppendInlinePreviewRun(TArray<FInlinePreviewRun>& Runs, const FInlinePreviewRun& Run)
	{
		if (Run.Text.IsEmpty())
		{
			return;
		}
		if (!Runs.IsEmpty() && CanMergeInlineRuns(Runs.Last(), Run))
		{
			Runs.Last().Text += Run.Text;
			return;
		}
		Runs.Add(Run);
	}

	/** Mark internal document and asset references for distinct link presentation. */
	void MarkInlinePreviewLinkScheme(FInlinePreviewRun& Run)
	{
		Run.bAssetLink = Run.LinkTarget.StartsWith(TEXT("ueasset:"), ESearchCase::IgnoreCase);
		Run.bSpecLink = MDHarborSyntax::IsDocument(Run.LinkTarget);
	}

	// Record source offsets only when the caller needs to map visible text back to Markdown.
	// Use this same pass for escapes, format delimiters and hidden link targets.
	/** Read style spans and optionally map each visible character to its original source offset. */
	TArray<FInlinePreviewRun> ParseInlinePreviewRuns(const FString& Text, TArray<int32>* SourceOffsets)
	{
		if (SourceOffsets)
		{
			SourceOffsets->Reset();
		}
		const auto MapRange = [SourceOffsets](int32 Start, int32 Length)
		{
			if (!SourceOffsets)
			{
				return;
			}
			for (int32 I = 0; I < Length; ++I)
			{
				SourceOffsets->Add(Start + I);
			}
		};
		TArray<FInlinePreviewRun> Runs;
		FInlinePreviewRun CurrentRun;
		CurrentRun.Color = FLinearColor::White;
		FString Buffer;

		auto FlushBuffer = [&Runs, &CurrentRun, &Buffer]()
		{
			if (!Buffer.IsEmpty())
			{
				FInlinePreviewRun NewRun = CurrentRun;
				NewRun.Text = Buffer;
				AppendInlinePreviewRun(Runs, NewRun);
				Buffer.Reset();
			}
		};

		const MDHarborInline::FTextTags Tags(Text);
		TArray<FInlineAppearance, TInlineAllocator<4>> Appearances;
		MDHarborInline::FDelimiters Delimiters;
		for (int32 Index = 0; Index < Text.Len();)
		{
			if (Text[Index] == TEXT('\\') && Index + 1 < Text.Len() && MDHarborInline::IsEscapable(Text[Index + 1]))
			{
				if (SourceOffsets)
				{
					SourceOffsets->Add(Index);
				}
				FlushBuffer();
				FInlinePreviewRun Literal = CurrentRun;
				Literal.bEscaped = true;
				Literal.Text.AppendChar(Text[Index + 1]);
				AppendInlinePreviewRun(Runs, Literal);
				Index += 2;
				continue;
			}

			if (Text[Index] == TEXT('<'))
			{
				if (const MDHarborInline::FTextTag* Tag = Tags.At(Index))
				{
					FlushBuffer();
					if (Tag->bClosing)
					{
						if (!Appearances.IsEmpty())
						{
							static_cast<FInlineAppearance&>(CurrentRun) = Appearances.Pop(EAllowShrinking::No);
						}
					}
					else
					{
						Appearances.Add(CurrentRun);
						CurrentRun.bUnderline |= Tag->Kind == MDHarborInline::ETextTag::Underline;
						CurrentRun.bHighlight |= Tag->Kind == MDHarborInline::ETextTag::Highlight;
						if (Tag->SizePercent > 0)
						{
							CurrentRun.SizePercent = Tag->SizePercent;
						}
						if (!Tag->Hex.IsEmpty())
						{
							CurrentRun.ColorHex = Tag->Hex;
							CurrentRun.Color = FLinearColor(FColor::FromHex(Tag->Hex));
						}
					}
					Index = Tag->End;
					continue;
				}
			}
			if (FStringView(*Text + Index, Text.Len() - Index).StartsWith(TEXT("$`")))
			{
				const int32 MathEnd = Text.Find(TEXT("`$"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Index + 2);
				if (MathEnd != INDEX_NONE)
				{
					FlushBuffer();
					FInlinePreviewRun MathRun = CurrentRun;
					MathRun.Text = Text.Mid(Index + 2, MathEnd - Index - 2);
					MathRun.bMath = true;
					MapRange(Index + 2, MathRun.Text.Len());
					AppendInlinePreviewRun(Runs, MathRun);
					Index = MathEnd + 2;
					continue;
				}
			}
			if (Text[Index] == TEXT('`'))
			{
				const int32 CodeEnd = Text.Find(TEXT("`"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Index + 1);
				if (CodeEnd != INDEX_NONE)
				{
					FlushBuffer();
					FInlinePreviewRun CodeRun = CurrentRun;
					CodeRun.Text = Text.Mid(Index + 1, CodeEnd - Index - 1);
					CodeRun.bCode = true;
					MapRange(Index + 1, CodeRun.Text.Len());
					AppendInlinePreviewRun(Runs, CodeRun);
					Index = CodeEnd + 1;
					continue;
				}
			}
			if (FStringView(*Text + Index, Text.Len() - Index).StartsWith(TEXT("![")))
			{
				MDHarborInline::FLink Link;
				if (MDHarborInline::ReadLink(Text, Index + 2, Link))
				{
					FlushBuffer();
					FInlinePreviewRun ImageRun = CurrentRun;
					const FStringView Alt(*Text + Index + 2, Link.LabelEnd - Index - 2);
					ImageRun.Text = Alt.IsEmpty() ? NSLOCTEXT("MDHarbor", "InlineImage", "Image").ToString()
						: NSLOCTEXT("MDHarbor", "InlineImagePrefix", "Image: ").ToString();
					// The synthetic image prefix points at the marker. Alt text maps to its own characters.
					if (SourceOffsets)
					{
						for (int32 I = 0; I < ImageRun.Text.Len(); ++I)
						{
							SourceOffsets->Add(Index);
						}
					}
					ImageRun.ImageLabelOffset = ImageRun.Text.Len();
					ImageRun.Text += MDHarborInline::UnescapeLabel(Alt, SourceOffsets, Index + 2);
					ImageRun.bLink = true;
					ImageRun.bImage = true;
					ImageRun.LinkTarget = Link.Target;
					ImageRun.LinkFormat = Link.ReadFormat(Text);
					MarkInlinePreviewLinkScheme(ImageRun);
					Runs.Add(ImageRun);
					Index = Link.End;
					continue;
				}
			}
			if (FStringView(*Text + Index, Text.Len() - Index).StartsWith(TEXT("[^")))
			{
				const int32 FootnoteEnd = Text.Find(TEXT("]"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Index + 2);
				if (FootnoteEnd != INDEX_NONE)
				{
					FlushBuffer();
					FInlinePreviewRun FootnoteRun = CurrentRun;
					FootnoteRun.Text = Text.Mid(Index, FootnoteEnd - Index + 1);
					FootnoteRun.bFootnote = true;
					MapRange(Index, FootnoteRun.Text.Len());
					Runs.Add(FootnoteRun);
					Index = FootnoteEnd + 1;
					continue;
				}
			}
			if (Text[Index] == TEXT('['))
			{
				MDHarborInline::FLink Link;
				if (MDHarborInline::ReadLink(Text, Index + 1, Link))
				{
					// A zero-width run disappears when a neighboring selection is serialized.
					// Keep an unlabeled link entirely visible until the author adds a label.
					if (Link.LabelEnd == Index + 1)
					{
						MapRange(Index, Link.End - Index);
						Buffer.AppendChars(*Text + Index, Link.End - Index);
						Index = Link.End;
						continue;
					}
					FlushBuffer();
					FInlinePreviewRun LinkRun = CurrentRun;
					LinkRun.Text = MDHarborInline::UnescapeLabel(
						FStringView(*Text + Index + 1, Link.LabelEnd - Index - 1), SourceOffsets, Index + 1);
					LinkRun.bLink = true;
					LinkRun.LinkTarget = Link.Target;
					LinkRun.LinkFormat = Link.ReadFormat(Text);
					MarkInlinePreviewLinkScheme(LinkRun);
					Runs.Add(LinkRun);
					Index = Link.End;
					continue;
				}
			}
			if (Delimiters.Consume(Text, Index, CurrentRun, FlushBuffer))
			{
				continue;
			}

			if (SourceOffsets)
			{
				SourceOffsets->Add(Index);
			}
			Buffer.AppendChar(Text[Index]);
			++Index;
		}
		FlushBuffer();

		if (Runs.IsEmpty())
		{
			FInlinePreviewRun EmptyRun = CurrentRun;
			EmptyRun.Text = Text;
			Runs.Add(EmptyRun);
			MapRange(0, Text.Len());
		}
		if (SourceOffsets)
		{
			SourceOffsets->Add(Text.Len());
		}
		return Runs;
	}

	/** Flatten inline Markdown into the characters a user can select and edit. */
	FString MakeInlineTextEditable(const FString& Text, TArray<int32>* SourceOffsets)
	{
		FString Result;
		for (const FInlinePreviewRun& Run : ParseInlinePreviewRuns(Text, SourceOffsets))
		{
			Result += Run.Text;
		}
		return Result;
	}
}
