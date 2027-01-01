/** @file Translate shared Markdown runs into editable Slate lines and highlights. */
#include "UI/Controls/MDHarborMarkdownRichTextMarshaller.h"
#include "UI/Controls/MDHarborIcons.h"

#include "UI/Editor/Formatting/MDHarborReferenceDisplay.h"
#include "UI/Theme/MDHarborFieldStyle.h"
#include "Algo/AnyOf.h"
#include "Algo/BinarySearch.h"
#include "Application/SlateApplicationBase.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontCache.h"
#include "Framework/Text/ILayoutBlock.h"
#include "Framework/Text/ISlateLineHighlighter.h"
#include "Framework/Text/ISlateRun.h"
#include "Framework/Text/PlainTextLayoutMarshaller.h"
#include "Framework/Text/SlateTextRun.h"
#include "Framework/Text/SlateTextLayout.h"
#include "Framework/Text/SlateTextUnderlineLineHighlighter.h"
#include "Framework/Text/TextLineHighlight.h"
#include "Framework/Text/TextLayout.h"
#include "Internationalization/BreakIterator.h"
#include "Internationalization/TextChar.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateLayoutTransform.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Styling/WidgetStyle.h"

namespace MDHarborMarkdownEditor
{
	namespace MDHarborMarkdownRichTextMarshallerPrivate
	{
		// Slate returns a caret shared by adjacent runs. During the synchronous pointer query only,
		// record the fragment Slate actually hit, before its caret is biased for bidi text or wrapping.
		static thread_local FTextRange* ProbedFragment = nullptr;

		/** A range points into the parsed runs for the duration of one synchronous layout pass. */
		struct FStyledRange
		{
			int32 BeginIndex;
			int32 EndIndex;
			const FInlinePreviewRun* Run;
			bool bBrokenLink;
		};

		/** Account for edits typed into Slate before the corresponding Markdown update arrives. */
		static TArray<FStyledRange> BuildStyledRanges(const TArray<FInlinePreviewRun>& Runs, const FString& Text,
			const TFunction<bool(const FString&)>& IsBroken)
		{
			TArray<FStyledRange> Result;
			if (Text.IsEmpty())
			{
				return Result;
			}
			Result.Reserve(Runs.Num());

			FString Original;
			Original.Reserve(Text.Len());
			for (const MDHarborMarkdownEditor::FInlinePreviewRun& Run : Runs)
			{
				Original += Run.Text;
			}
			const int32 Common = FMath::Min(Original.Len(), Text.Len());
			int32 Prefix = 0;
			while (Prefix < Common && Original[Prefix] == Text[Prefix])
			{
				++Prefix;
			}
			int32 Suffix = 0;
			while (Suffix < Common - Prefix && Original[Original.Len() - Suffix - 1] == Text[Text.Len() - Suffix - 1])
			{
				++Suffix;
			}

			// Boundaries before the change stay fixed. A replacement inherits its first character's style.
			// An insertion at a run boundary uses the next run, except when appending at the end of the text.
			const int32 OldEnd = Original.Len() - Suffix;
			const int32 Delta = Text.Len() - Original.Len();
			int32 OldOffset = 0;
			int32 Offset = 0;
			for (const MDHarborMarkdownEditor::FInlinePreviewRun& Run : Runs)
			{
				OldOffset += Run.Text.Len();
				const int32 End = OldOffset <= Prefix && OldOffset < Original.Len()
					? OldOffset : FMath::Max(OldOffset, OldEnd) + Delta;
				if (End > Offset)
				{
					Result.Add({Offset, End, &Run, Run.bLink && IsBroken && IsBroken(Run.LinkTarget)});
					Offset = End;
				}
			}
			return Result;
		}

		/** Preserve Slate's editable text, shaping and offsets while painting link and fallback decorations. */
		class FMDHarborDecoratedRun final : public FSlateTextRun
		{
		public:
			/** Decorate only the outer edges of a caption, even when the font changes inside it. */
			FMDHarborDecoratedRun(const FRunInfo& InInfo, const TSharedRef<const FString>& InText,
				const FTextBlockStyle& InStyle, const FTextRange& InRange, bool bInStroke, bool bInStart, bool bInEnd)
				: FSlateTextRun(InInfo, InText, InStyle, InRange)
				, bStroke(bInStroke)
				, bStart(bInStart)
				, bEnd(bInEnd)
			{
			}

			/** Return a copy of this run for use in a separate layout. */
			virtual TSharedRef<IRun> Clone() const override
			{
				return MakeShared<FMDHarborDecoratedRun>(RunInfo, Text, Style, Range, bStroke, bStart, bEnd);
			}

			/** Return the size of the requested range at the specified layout scale. */
			virtual FVector2D Measure(int32 BeginIndex, int32 EndIndex, float Scale, const FRunTextContext& Context) const override
			{
				FVector2D Size = FSlateTextRun::Measure(BeginIndex, EndIndex, Scale, Context);
				if (EndIndex > BeginIndex)
				{
					const FTextRange Part(BeginIndex, EndIndex);
					Size.X += (Leading(Part) + Trailing(Part)) * Scale;
				}
				return Size;
			}

			/** Resolve a hit inside this block to the nearest insertion point in the original text. */
			virtual int32 GetTextIndexAt(const TSharedRef<ILayoutBlock>& Block, const FVector2D& Location,
				float Scale, ETextHitPoint* const OutHitPoint) const override
			{
				const FVector2f Origin = Block->GetLocation();
				const FVector2f Size = Block->GetBlockSize();
				if (Location.X < Origin.X || Location.X >= Origin.X + Size.X)
				{
					return INDEX_NONE;
				}
				const FTextRange Slice = Block->GetTextRange();
				const bool bRtl = Block->GetTextContext().TextDirection == TextBiDi::ETextDirection::RightToLeft;
				// The icon belongs to the first character. The outer inset belongs to the final one.
				FVector2D Shifted = Location;
				Shifted.X = FMath::Max(double(Origin.X), Location.X - (bRtl ? Trailing(Slice) : Leading(Slice)) * Scale);
				const int32 Index = FSlateTextRun::GetTextIndexAt(Block, Shifted, Scale, OutHitPoint);
				if (Index != INDEX_NONE && ProbedFragment && RunInfo.MetaData.Contains(TEXT("MDHarbor.Link")))
				{
					*ProbedFragment = Slice;
				}
				return Index;
			}

			/** Return the position of the requested text offset within its layout block. */
			virtual FVector2D GetLocationAt(const TSharedRef<ILayoutBlock>& Block, int32 Offset, float Scale) const override
			{
				FVector2D Position = FSlateTextRun::GetLocationAt(Block, Offset, Scale);
				const FTextRange Slice = Block->GetTextRange();
				const bool bRtl = Block->GetTextContext().TextDirection == TextBiDi::ETextDirection::RightToLeft;
				if (bRtl ? Offset < Slice.Len() : Offset > 0)
				{
					Position.X += (bRtl ? Trailing(Slice) : Leading(Slice)) * Scale;
				}
				if (bRtl ? Offset == 0 : Offset == Slice.Len())
				{
					Position.X += (bRtl ? Leading(Slice) : Trailing(Slice)) * Scale;
				}
				return Position;
			}

			/** Paint this run and return the highest layer used. */
			virtual int32 OnPaint(const FPaintArgs& Args, const FTextArgs& TextArgs, const FGeometry& Geometry,
				const FSlateRect& CullingRect, FSlateWindowElementList& Elements, int32 Layer,
				const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override
			{
				const float Scale = Geometry.GetAccumulatedLayoutTransform().GetScale();
				if (Scale <= UE_SMALL_NUMBER)
				{
					return Layer;
				}

				const TSharedRef<ILayoutBlock>& Block = TextArgs.Block;
				const FTextRange Slice = Block->GetTextRange();
				const bool bRtl = Block->GetTextContext().TextDirection == TextBiDi::ETextDirection::RightToLeft;
				const float Left = bRtl ? Trailing(Slice) : Leading(Slice);
				if (Leading(Slice) > 0.f)
				{
					if (const FSlateBrush* Icon = MDHarborIcons::Brush(EMDHarborIcon::Link))
					{
						const FVector2f Size = Block->GetBlockSize() / Scale;
						const FVector2f Origin = Block->GetLocation() / Scale;
						const float Extent = IconSize();
						const FVector2f At = Origin + FVector2f(bRtl ? Size.X - Extent - Pad : Pad, (Size.Y - Extent) * .5f);
						const FLinearColor Ink = Style.ColorAndOpacity.GetColor(WidgetStyle) * WidgetStyle.GetColorAndOpacityTint();
						FSlateDrawElement::MakeBox(Elements, ++Layer,
							Geometry.ToPaintGeometry(FVector2f(Extent, Extent), FSlateLayoutTransform(At)), Icon,
							bParentEnabled ? ESlateDrawEffect::None : ESlateDrawEffect::DisabledEffect, Ink);
					}
				}
				const FGeometry Label = Geometry.MakeChild(Geometry.GetLocalSize(), FSlateLayoutTransform(FVector2f(Left, 0.f)));
				if (bStroke)
				{
					// A font outline would also increase the measured width and move the caret.
					const FSlateLayoutTransform Offset(FVector2f(1.f / Scale, 0.f));
					const FGeometry Stroke = Label.MakeChild(Label.GetLocalSize(), Offset);
					FWidgetStyle StrokeStyle = WidgetStyle;
					StrokeStyle.BlendOpacity(.62f);
					Layer = FSlateTextRun::OnPaint(Args, TextArgs, Stroke, CullingRect, Elements, Layer, StrokeStyle, bParentEnabled);
				}
				return FSlateTextRun::OnPaint(Args, TextArgs, Label, CullingRect, Elements, Layer, WidgetStyle, bParentEnabled);
			}

		private:
			/** Fit the icon within the existing baseline for both table text and headings. */
			float IconSize() const
			{
				return FMath::Clamp(float(Style.Font.Size), 9.f, 16.f);
			}

			/** Reserve a single icon at the start of the first visible fragment. */
			float Leading(const FTextRange& Slice) const
			{
				return bStart && Slice.BeginIndex == Range.BeginIndex ? IconSize() + 2.f * Pad : 0.f;
			}

			/** Reserve the outer inset only on the last wrapped fragment. */
			float Trailing(const FTextRange& Slice) const
			{
				return bEnd && Slice.EndIndex == Range.EndIndex ? Pad : 0.f;
			}

			static constexpr float Pad = 3.f;
			bool bStroke;
			bool bStart;
			bool bEnd;
		};

		/** Limit weight synthesis to East Asian writing systems, leaving emoji and other scripts untouched. */
		static bool IsCjkCodepoint(uint32 Codepoint)
		{
			// Hangul, kana, Bopomofo, CJK symbols, ideographs and their compatibility forms.
			return (Codepoint >= 0x1100 && Codepoint <= 0x11ff)
				|| (Codepoint >= 0x2e80 && Codepoint <= 0x4dbf)
				|| (Codepoint >= 0x4e00 && Codepoint <= 0x9fff)
				|| (Codepoint >= 0xa960 && Codepoint <= 0xa97f)
				|| (Codepoint >= 0xac00 && Codepoint <= 0xd7ff)
				|| (Codepoint >= 0xf900 && Codepoint <= 0xfaff)
				|| (Codepoint >= 0xfe30 && Codepoint <= 0xfe4f)
				|| (Codepoint >= 0xff01 && Codepoint <= 0xffef)
				|| (Codepoint >= 0x1aff0 && Codepoint <= 0x1b16f)
				|| (Codepoint >= 0x20000 && Codepoint <= 0x323af);
		}

		/** Group consecutive graphemes by the physical font selected for this culture and codepoint. */
		static void AppendInlineRuns(const TSharedRef<FString>& Model, const FTextRange& Range,
			const FTextBlockStyle& Style, const FInlinePreviewRun& Run, TArray<TSharedRef<IRun>>& Runs,
			bool bCaptionStart, bool bCaptionEnd)
		{
			FRunInfo Info(TEXT("MDHarbor.Inline"));
			const bool bLink = Run.bLink && !Run.bImage && !Run.LinkTarget.IsEmpty();
			if (bLink)
			{
				// Attach to every shaped segment, including fallback glyphs and wrapped continuations.
				Info.MetaData.Add(TEXT("MDHarbor.Link"), Run.LinkTarget);
			}
			const auto AddPart = [&](const FTextRange& Part, bool bStroke)
			{
				const bool bStart = bLink && bCaptionStart && Part.BeginIndex == Range.BeginIndex;
				const bool bEnd = bLink && bCaptionEnd && Part.EndIndex == Range.EndIndex;
				if (bLink || bStroke)
				{
					Runs.Add(MakeShared<FMDHarborDecoratedRun>(Info, Model, Style, Part, bStroke, bStart, bEnd));
				}
				else
				{
					Runs.Add(FSlateTextRun::Create(Info, Model, Style, Part));
				}
			};
			const FStringView Span(**Model + Range.BeginIndex, Range.EndIndex - Range.BeginIndex);
			// Ordinary text and Latin-only emphasis never need a font lookup or a boundary iterator.
			if (!Run.bBold || !Algo::AnyOf(Span, [](TCHAR Unit) { return uint32(Unit) >= 0x1100; })
				|| !IsInGameThread() || !FSlateApplicationBase::IsInitialized() || !FSlateApplicationBase::Get().GetRenderer())
			{
				AddPart(Range, false);
				return;
			}

			const TSharedRef<FSlateFontCache> FontCache = FSlateApplicationBase::Get().GetRenderer()->GetFontCache();
			FSlateFontInfo Regular = Style.Font;
			Regular.TypefaceFontName = TEXT("Regular");
			// Keep decisions local to this style and pass. Font mappings can change when the UI language changes.
			TMap<uint32, bool, TInlineSetAllocator<16>> SharedFace;
			const auto NeedsStroke = [&](UTF32CHAR Codepoint)
			{
				if (!IsCjkCodepoint(Codepoint))
				{
					return false;
				}
				if (const bool* Cached = SharedFace.Find(Codepoint))
				{
					return *Cached;
				}

				float RegularScale = 1.f;
				float BoldScale = 1.f;
				const FFontData& Normal = FontCache->GetFontDataForCodepoint(Regular, Codepoint, RegularScale);
				const FFontData& Bold = FontCache->GetFontDataForCodepoint(Style.Font, Codepoint, BoldScale);
				// UE can bind both names to the same file or use a single-face fallback for a missing script.
				const bool bShared = Normal == Bold && Bold.HasFont() && FontCache->CanLoadCodepoint(Bold, Codepoint);
				SharedFace.Add(Codepoint, bShared);
				return bShared;
			};

			// A combining mark or variation selector must stay attached to the base character.
			const auto Boundaries = FBreakIterator::CreateCharacterBoundaryIterator();
			Boundaries->SetStringRef(Span);
			int32 Start = 0;
			bool bStroke = false;
			const auto Flush = [&](int32 End)
			{
				if (Start == End)
				{
					return;
				}
				const FTextRange Part(Range.BeginIndex + Start, Range.BeginIndex + End);
				AddPart(Part, bStroke);
				Start = End;
			};
			for (int32 Index = Boundaries->ResetToBeginning(); Index != INDEX_NONE && Index < Span.Len(); Index = Boundaries->MoveToNext())
			{
				const bool bNext = NeedsStroke(FTextChar::GetCodepoint(Span.GetData() + Index));
				if (bNext != bStroke)
				{
					Flush(Index);
					bStroke = bNext;
				}
			}
			Boundaries->ClearString();
			Flush(Span.Len());
		}

		/** Shared background roles leave the native text model and IME offsets untouched. */
		enum class EBackground : uint8
		{
			Code, Mark, Reference, BrokenReference
		};

		/** Paint highlights, code and reference chips under the actual Slate glyph metrics. */
		class FMDHarborBackgroundHighlighter : public ISlateLineHighlighter
		{
		public:
			/** Share one painter per role. Theme colors remain dynamic. */
			static TSharedRef<FMDHarborBackgroundHighlighter> Create(EBackground Background)
			{
				static const TSharedRef<FMDHarborBackgroundHighlighter> Highlight = MakeShared<FMDHarborBackgroundHighlighter>(EBackground::Mark);
				static const TSharedRef<FMDHarborBackgroundHighlighter> Code = MakeShared<FMDHarborBackgroundHighlighter>(EBackground::Code);
				static const TSharedRef<FMDHarborBackgroundHighlighter> Reference = MakeShared<FMDHarborBackgroundHighlighter>(EBackground::Reference);
				static const TSharedRef<FMDHarborBackgroundHighlighter> Broken = MakeShared<FMDHarborBackgroundHighlighter>(EBackground::BrokenReference);
				switch (Background)
				{
				case EBackground::Reference: return Reference;
				case EBackground::BrokenReference: return Broken;
				case EBackground::Mark: return Highlight;
				default: return Code;
				}
			}

			/** Construct a reusable highlight for the specified inline role. */
			explicit FMDHarborBackgroundHighlighter(EBackground InRole) : Role(InRole) {}

			/** Paint this widget and its children and return the highest layer ID used. */
			virtual int32 OnPaint(const FPaintArgs& Args, const FTextLayout::FLineView& Line, const FVector2D Offset, const float Width, const FTextBlockStyle& DefaultStyle, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
			{
				// Draw the highlight in Slate coordinates, respecting disabled state and DPI scale.
				(void)Args;
				(void)DefaultStyle;
				(void)MyCullingRect;

				if (Width <= 0.0f || Line.TextHeight <= 0.0f)
				{
					return LayerId;
				}

				const ESlateDrawEffect DrawEffects = bParentEnabled ? ESlateDrawEffect::None : ESlateDrawEffect::DisabledEffect;
				const float InverseScale = Inverse(AllottedGeometry.Scale);
				const bool bHighlight = Role == EBackground::Mark;
				const bool bReference = Role == EBackground::Reference || Role == EBackground::BrokenReference;
				const float HorizontalPad = bHighlight || bReference ? 0.f : FMath::Max(2.0f, AllottedGeometry.Scale * 2.0f);
				const float VerticalInset = FMath::Max(1.0f, AllottedGeometry.Scale * 1.0f);
				const FVector2D Location(Offset.X - HorizontalPad, Offset.Y + VerticalInset);
				const FVector2D Size(Width + HorizontalPad * 2.0f, FMath::Max(1.0f, Line.TextHeight - VerticalInset * 2.0f));
				// Match the inline token's ink and surface across both light and dark pages.
				FLinearColor DrawTint = bHighlight
					? MDHarborStyle::Tint(MDHarborStyle::Surface, FLinearColor(1.f, .61f, .04f),
						MDHarborStyle::Text.GetLuminance() > .42f ? .22f : .48f)
					: MDHarborStyle::InlineCodeBackground();
				if (bReference)
				{
					const FLinearColor Accent = Role == EBackground::Reference ? MDHarborStyle::Accent : MDHarborStyle::Danger;
					DrawTint = MDHarborStyle::Tint(MDHarborStyle::Surface, Accent, .12f);
				}
				DrawTint.A *= InWidgetStyle.GetColorAndOpacityTint().A;

				FSlateDrawElement::MakeBox(
					OutDrawElements,
					++LayerId,
					AllottedGeometry.ToPaintGeometry(
						TransformVector(InverseScale, Size),
						FSlateLayoutTransform(TransformPoint(InverseScale, Location))),
					bReference ? MDHarborStyle::Round() : MDHarborStyle::Solid(),
					DrawEffects,
					DrawTint);

				return LayerId;
			}
		private:
			EBackground Role;
		};
	}

	using namespace MDHarborMarkdownRichTextMarshallerPrivate;

	/** Report only a fragment on the row actually under the pointer, excluding line spacing and gutters. */
	bool FindLinkFragment(const FSlateTextLayout& Layout, FVector2D Local, FTextLocation& OutLocation)
	{
		const TArray<FTextLayout::FLineView>& Views = Layout.GetLineViews();
		const float Y = float(Local.Y) - Layout.GetVerticalDisplayOffset();
		const int32 Index = Algo::UpperBoundBy(Views, Y, &FTextLayout::FLineView::OffsetY) - 1;
		if (!Views.IsValidIndex(Index))
		{
			return false;
		}
		const FTextLayout::FLineView& Row = Views[Index];
		if (Row.Range.IsEmpty() || Y >= Row.OffsetY + Row.TextHeight)
		{
			return false;
		}

		// Use Slate's own display offsets, text direction, scroll position and hit test. No caret
		// lookup is needed at the origin (where UE cannot distinguish a valid hit from a miss).
		FTextRange Fragment(0, 0);
		const TGuardValue<FTextRange*> Guard(ProbedFragment, &Fragment);
		const FTextLocation Caret = Layout.GetTextLocationAt(Row, Local);
		if (Fragment.IsEmpty())
		{
			return false;
		}
		const int32 Offset = FMath::Clamp(Caret.GetOffset(), Fragment.BeginIndex, Fragment.EndIndex - 1);
		OutLocation = FTextLocation(Row.ModelIndex, Offset);
		return true;
	}

	/** Render inline formatting while preserving the plain characters used by Slate input. */
	class FMDHarborMarkdownRichTextMarshaller : public FPlainTextLayoutMarshaller
	{
	public:
		/** Read the current Markdown on each live update and use the paragraph's base font. */
		FMDHarborMarkdownRichTextMarshaller(const TAttribute<FString>& InSourceMarkdown, const FSlateFontInfo& InBaseFont,
			TFunction<bool(const FString&)> InLinkBrokenTester, TSharedPtr<const FReferenceDisplay> InDisplay)
			: SourceMarkdown(InSourceMarkdown)
			, BaseFont(InBaseFont)
			, LinkBrokenTester(MoveTemp(InLinkBrokenTester))
			, Display(MoveTemp(InDisplay))
		{
		}

		/** Return whether the text layout needs remarshalling after every edit. */
		virtual bool RequiresLiveUpdate() const override
		{
			// Reapply styles as Slate edits the visible text.
			return true;
		}

		/** Populate the target text layout from the supplied source string. */
		virtual void SetText(const FString& SourceString, FTextLayout& TargetTextLayout) override
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::MarshalRichText);
			// Walk sorted ranges and lines together so multiline input only visits overlapping spans.
			const FTextBlockStyle& DefaultTextStyle = static_cast<FSlateTextLayout&>(TargetTextLayout).GetDefaultTextStyle();
			TArray<FInlinePreviewRun> LiveRuns;
			if (!Display)
			{
				LiveRuns = ParseInlinePreviewRuns(SourceMarkdown.Get());
			}
			const TArray<FStyledRange> StyledRanges = BuildStyledRanges(Display ? Display->Runs : LiveRuns, SourceString, LinkBrokenTester);

			TArray<FTextRange> LineRanges;
			FTextRange::CalculateLineRangesFromString(SourceString, LineRanges);

			TArray<FTextLayout::FNewLineData> LinesToAdd;
			LinesToAdd.Reserve(LineRanges.Num());
			TArray<FTextLineHighlight> LineHighlightsToAdd;

			int32 FirstRange = 0;
			for (int32 LineIndex = 0; LineIndex < LineRanges.Num(); ++LineIndex)
			{
				const FTextRange& LineRange = LineRanges[LineIndex];
				TSharedRef<FString> ModelString = MakeShared<FString>();
				ModelString->Reserve(LineRange.EndIndex - LineRange.BeginIndex);
				TArray<TSharedRef<IRun>> Runs;

				int32 Cursor = LineRange.BeginIndex;
				int32 CaptionStart = INDEX_NONE;
				while (FirstRange < StyledRanges.Num() && StyledRanges[FirstRange].EndIndex <= LineRange.BeginIndex)
				{
					++FirstRange;
				}
				for (int32 Index = FirstRange; Index < StyledRanges.Num(); ++Index)
				{
					const FStyledRange& StyledRange = StyledRanges[Index];
					if (StyledRange.BeginIndex >= LineRange.EndIndex)
					{
						break;
					}

					if (StyledRange.BeginIndex > Cursor)
					{
						AppendRun(SourceString, Cursor, StyledRange.BeginIndex, FInlinePreviewRun(), false, DefaultTextStyle, ModelString, Runs, LineHighlightsToAdd, LineIndex);
					}

					const int32 RangeStart = FMath::Max(StyledRange.BeginIndex, LineRange.BeginIndex);
					const int32 RangeEnd = FMath::Min(StyledRange.EndIndex, LineRange.EndIndex);
					// Ctrl+K treats a styled sequence with one target and title as a single link.
					// Keep the icon and rounded background on its outer edges across all fonts.
					const FInlinePreviewRun& Current = *StyledRange.Run;
					const FStyledRange* Next = StyledRanges.IsValidIndex(Index + 1) ? &StyledRanges[Index + 1] : nullptr;
					const bool bContinues = Current.bLink && !Current.bImage && Next && Next->Run->bLink && !Next->Run->bImage
						&& RangeEnd == Next->BeginIndex && RangeEnd < LineRange.EndIndex
						&& Current.LinkTarget.Equals(Next->Run->LinkTarget, ESearchCase::CaseSensitive)
						&& Current.LinkFormat == Next->Run->LinkFormat;
					if (CaptionStart == INDEX_NONE)
					{
						CaptionStart = ModelString->Len();
					}
					AppendRun(SourceString, RangeStart, RangeEnd, Current, StyledRange.bBrokenLink,
						DefaultTextStyle, ModelString, Runs, LineHighlightsToAdd, LineIndex, CaptionStart, !bContinues);
					if (!bContinues)
					{
						CaptionStart = INDEX_NONE;
					}
					Cursor = RangeEnd;
				}

				if (Cursor < LineRange.EndIndex)
				{
					AppendRun(SourceString, Cursor, LineRange.EndIndex, FInlinePreviewRun(), false, DefaultTextStyle, ModelString, Runs, LineHighlightsToAdd, LineIndex);
				}

				if (Runs.IsEmpty())
				{
					Runs.Add(FSlateTextRun::Create(FRunInfo(TEXT("MDHarbor.Normal")), ModelString, MakeTextStyle(FInlinePreviewRun(), false, DefaultTextStyle), FTextRange(0, 0)));
				}

				LinesToAdd.Emplace(MoveTemp(ModelString), MoveTemp(Runs));
			}

			TargetTextLayout.AddLines(LinesToAdd);
			TargetTextLayout.SetLineHighlights(LineHighlightsToAdd);
		}

	private:
		/** Resolve typeface and semantic colors, preserving explicit user-selected text colors. */
		FTextBlockStyle MakeTextStyle(const FInlinePreviewRun& RunStyle, bool bBrokenLink, const FTextBlockStyle& DefaultTextStyle) const
		{
			FTextBlockStyle TextStyle = DefaultTextStyle;
			FSlateFontInfo RunFont = BaseFont;
			if (RunStyle.bBold)
			{
				RunFont.TypefaceFontName = TEXT("Bold");
			}
			if (RunStyle.bItalic)
			{
				RunFont.SkewAmount = .18f;
			}

			FLinearColor TextColor = RunStyle.ColorHex.IsEmpty() ? MDHarborStyle::Text : RunStyle.Color;
			if ((RunStyle.bCode || RunStyle.bMath) && !RunStyle.bLink)
			{
				RunFont = FCoreStyle::GetDefaultFontStyle(TEXT("Mono"), FMath::Max(BaseFont.Size - 1, 8));
				TextColor = MDHarborStyle::Violet;
			}
			else if (bBrokenLink)
			{
				TextColor = MDHarborStyle::Danger;
			}
			else if (RunStyle.bLink || RunStyle.bFootnote)
			{
				TextColor = MDHarborStyle::Accent;
			}

			// Scale from the containing heading or paragraph after resolving the appropriate typeface.
			if (RunStyle.SizePercent != 100)
			{
				RunFont.Size = FMath::Max(7, FMath::RoundToInt(RunFont.Size * (RunStyle.SizePercent * .01f)));
			}
			TextStyle.SetFont(RunFont);
			TextStyle.SetColorAndOpacity(FSlateColor(TextColor));
			if (RunStyle.bUnderline)
			{
				TextStyle.SetUnderlineBrush(*MDHarborStyle::Solid());
			}
			if (RunStyle.bStrike)
			{
				TextStyle.SetStrikeBrush(*MDHarborStyle::Solid());
			}
			return TextStyle;
		}

		/** Append a slice directly to Slate's line model and schedule its code or strike decoration. */
		void AppendRun(
			const FString& SourceString,
			int32 SourceBegin,
			int32 SourceEnd,
			const FInlinePreviewRun& RunStyle,
			bool bBrokenLink,
			const FTextBlockStyle& DefaultTextStyle,
			const TSharedRef<FString>& ModelString,
			TArray<TSharedRef<IRun>>& Runs,
			TArray<FTextLineHighlight>& LineHighlights,
			int32 LineIndex,
			int32 CaptionStart = INDEX_NONE,
			bool bCaptionEnd = true) const
		{
			if (SourceEnd <= SourceBegin)
			{
				return;
			}

			const int32 Length = SourceEnd - SourceBegin;
			const FTextRange ModelRange(ModelString->Len(), ModelString->Len() + Length);
			ModelString->AppendChars(*SourceString + SourceBegin, Length);

			const FTextBlockStyle TextStyle = MakeTextStyle(RunStyle, bBrokenLink, DefaultTextStyle);
			if ((RunStyle.bCode || RunStyle.bMath) && !RunStyle.bLink)
			{
				Runs.Add(FSlateTextRun::Create(FRunInfo(TEXT("MDHarbor.InlineCode")), ModelString, TextStyle, ModelRange));
				if (!RunStyle.bHighlight)
				{
					LineHighlights.Add(FTextLineHighlight(LineIndex, ModelRange, -11, FMDHarborBackgroundHighlighter::Create(EBackground::Code)));
				}
			}
			else
			{
				AppendInlineRuns(ModelString, ModelRange, TextStyle, RunStyle, Runs, CaptionStart == ModelRange.BeginIndex, bCaptionEnd);
				if (RunStyle.bLink && !RunStyle.bImage && !RunStyle.LinkTarget.IsEmpty() && bCaptionEnd)
				{
					const EBackground Role = bBrokenLink ? EBackground::BrokenReference : EBackground::Reference;
					const FTextRange Caption(CaptionStart, ModelRange.EndIndex);
					LineHighlights.Add(FTextLineHighlight(LineIndex, Caption, -11, FMDHarborBackgroundHighlighter::Create(Role)));
				}
			}

			if (RunStyle.bHighlight)
			{
				LineHighlights.Add(FTextLineHighlight(LineIndex, ModelRange, RunStyle.bLink ? -10 : -11, FMDHarborBackgroundHighlighter::Create(EBackground::Mark)));
			}
			if (RunStyle.bUnderline)
			{
				const TSharedRef<FSlateTextUnderlineLineHighlighter> Line = FSlateTextUnderlineLineHighlighter::Create(TextStyle.UnderlineBrush, TextStyle.Font,
					TextStyle.ColorAndOpacity, TextStyle.ShadowOffset, TextStyle.ShadowColorAndOpacity);
				LineHighlights.Add(FTextLineHighlight(LineIndex, ModelRange, FSlateTextUnderlineLineHighlighter::DefaultZIndex, Line));
			}
			if (RunStyle.bStrike)
			{
				const TSharedRef<FSlateTextStrikeLineHighlighter> StrikeLineHighlighter = FSlateTextStrikeLineHighlighter::Create(
					TextStyle.StrikeBrush,
					TextStyle.Font,
					TextStyle.ColorAndOpacity,
					TextStyle.ShadowOffset,
					TextStyle.ShadowColorAndOpacity);
				LineHighlights.Add(FTextLineHighlight(LineIndex, ModelRange, FSlateTextStrikeLineHighlighter::DefaultZIndex, StrikeLineHighlighter));
			}
		}

		TAttribute<FString> SourceMarkdown;
		FSlateFontInfo BaseFont;
		TFunction<bool(const FString&)> LinkBrokenTester;
		TSharedPtr<const FReferenceDisplay> Display;
	};

	/** Apply formatting from a fixed Markdown source. */
	TSharedRef<ITextLayoutMarshaller> CreateMarkdownRichTextMarshaller(const FString& SourceMarkdown, const FSlateFontInfo& BaseFont, TFunction<bool(const FString&)> LinkBrokenTester)
	{
		return CreateMarkdownRichTextMarshaller(TAttribute<FString>(SourceMarkdown), BaseFont, MoveTemp(LinkBrokenTester));
	}

	/** Read formatting from a live Markdown attribute after each edit. */
	TSharedRef<ITextLayoutMarshaller> CreateMarkdownRichTextMarshaller(const TAttribute<FString>& SourceMarkdown, const FSlateFontInfo& BaseFont,
		TFunction<bool(const FString&)> LinkBrokenTester, TSharedPtr<const FReferenceDisplay> Display)
	{
		return MakeShared<FMDHarborMarkdownRichTextMarshaller>(SourceMarkdown, BaseFont, MoveTemp(LinkBrokenTester), MoveTemp(Display));
	}
}
