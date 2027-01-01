/** @file Convert literal code tokens to Slate text runs using the active syntax palette. */
#include "Markdown/MDHarborCodeBlockTypes.h"

#include "Framework/Text/PlainTextLayoutMarshaller.h"
#include "Framework/Text/SlateTextLayout.h"
#include "Framework/Text/SlateTextRun.h"
#include "Framework/Text/TextLayout.h"
#include "Settings/MDHarborCodeBlockSettings.h"

namespace MDHarborMarkdownEditor
{
	namespace MDHarborCodeBlockMarshallerPrivate
	{
		/** Render highlighted text while retaining the unstyled source for Slate editing. */
		class FMDHarborCodeBlockMarshaller : public FPlainTextLayoutMarshaller
		{
		public:
			/** Follow the active fence header while retaining its source font. */
			FMDHarborCodeBlockMarshaller(TAttribute<FString> InFenceInfo, const FSlateFontInfo& InBaseFont)
				: FenceInfo(MoveTemp(InFenceInfo))
				, BaseFont(InBaseFont)
			{
			}

			/** Return whether the text layout needs remarshalling after every edit. */
			virtual bool RequiresLiveUpdate() const override
			{
				// Retokenize after typing so incomplete literals remain editable.
				return true;
			}

			/** Populate the target text layout from the supplied source string. */
			virtual void SetText(const FString& SourceString, FTextLayout& TargetTextLayout) override
			{
				// Split the token stream into Slate runs while retaining empty lines.
				const FTextBlockStyle& DefaultTextStyle = static_cast<FSlateTextLayout&>(TargetTextLayout).GetDefaultTextStyle();
				const FMDHarborCodeBlockPalette Palette = FMDHarborCodeBlockTypeRegistry::Get().GetPalette();
				TSharedRef<const IMDHarborCodeBlockType> Type = FMDHarborCodeBlockTypeRegistry::Get().ResolveType(FenceInfo.Get());

				TArray<FMDHarborCodeToken> Tokens;
				Type->Tokenize(SourceString, Tokens);
				Tokens.Sort([](const FMDHarborCodeToken& A, const FMDHarborCodeToken& B)
				{
					return A.BeginIndex < B.BeginIndex;
				});

				TArray<FTextRange> LineRanges;
				FTextRange::CalculateLineRangesFromString(SourceString, LineRanges);

				TArray<FTextLayout::FNewLineData> LinesToAdd;
				LinesToAdd.Reserve(LineRanges.Num());

				for (const FTextRange& LineRange : LineRanges)
				{
					TSharedRef<FString> ModelString = MakeShared<FString>();
					TArray<TSharedRef<IRun>> Runs;

					int32 Cursor = LineRange.BeginIndex;
					for (const FMDHarborCodeToken& Token : Tokens)
					{
						if (Token.EndIndex <= LineRange.BeginIndex || Token.BeginIndex >= LineRange.EndIndex)
						{
							continue;
						}

						if (Token.BeginIndex > Cursor)
						{
							AppendRun(SourceString, Cursor, FMath::Min(Token.BeginIndex, LineRange.EndIndex), EMDHarborCodeTokenStyle::Text, Palette, DefaultTextStyle, ModelString, Runs);
						}

						const int32 TokenStart = FMath::Max(Token.BeginIndex, LineRange.BeginIndex);
						const int32 TokenEnd = FMath::Min(Token.EndIndex, LineRange.EndIndex);
						AppendRun(SourceString, TokenStart, TokenEnd, Token.Style, Palette, DefaultTextStyle, ModelString, Runs);
						Cursor = TokenEnd;
					}

					if (Cursor < LineRange.EndIndex)
					{
						AppendRun(SourceString, Cursor, LineRange.EndIndex, EMDHarborCodeTokenStyle::Text, Palette, DefaultTextStyle, ModelString, Runs);
					}

					if (Runs.IsEmpty())
					{
						Runs.Add(FSlateTextRun::Create(FRunInfo(TEXT("MDHarbor.Code.Empty")), ModelString, MakeTextStyle(EMDHarborCodeTokenStyle::Text, Palette, DefaultTextStyle), FTextRange(0, 0)));
					}

					LinesToAdd.Emplace(MoveTemp(ModelString), MoveTemp(Runs));
				}

				TargetTextLayout.AddLines(LinesToAdd);
			}

		private:
			/** Apply token colors without changing line metrics. */
			FTextBlockStyle MakeTextStyle(EMDHarborCodeTokenStyle TokenStyle, const FMDHarborCodeBlockPalette& Palette, const FTextBlockStyle& DefaultTextStyle) const
			{
				FTextBlockStyle TextStyle = DefaultTextStyle;
				FSlateFontInfo RunFont = BaseFont;
				FLinearColor TextColor = Palette.TextColor;

				/** Map a syntax token to a palette entry and an optional typeface override. */
				struct FCodeTokenVisual
				{
					FLinearColor FMDHarborCodeBlockPalette::* ColorMember = &FMDHarborCodeBlockPalette::TextColor;
					FName TypefaceName;
				};
				static const TMap<EMDHarborCodeTokenStyle, FCodeTokenVisual> TokenVisuals = {
					{ EMDHarborCodeTokenStyle::Keyword, { &FMDHarborCodeBlockPalette::KeywordColor, TEXT("Bold") } },
					{ EMDHarborCodeTokenStyle::Type, { &FMDHarborCodeBlockPalette::TypeColor, FName() } },
					{ EMDHarborCodeTokenStyle::Function, { &FMDHarborCodeBlockPalette::FunctionColor, FName() } },
					{ EMDHarborCodeTokenStyle::String, { &FMDHarborCodeBlockPalette::StringColor, FName() } },
					{ EMDHarborCodeTokenStyle::Number, { &FMDHarborCodeBlockPalette::NumberColor, FName() } },
					{ EMDHarborCodeTokenStyle::Comment, { &FMDHarborCodeBlockPalette::CommentColor, FName() } },
					{ EMDHarborCodeTokenStyle::Preprocessor, { &FMDHarborCodeBlockPalette::PreprocessorColor, FName() } },
					{ EMDHarborCodeTokenStyle::Punctuation, { &FMDHarborCodeBlockPalette::PunctuationColor, FName() } }
				};

				// Resolve the color against the current theme so the static table never holds stale palette values.
				if (const FCodeTokenVisual* TokenVisual = TokenVisuals.Find(TokenStyle))
				{
					TextColor = Palette.*(TokenVisual->ColorMember);
					if (!TokenVisual->TypefaceName.IsNone())
					{
						RunFont.TypefaceFontName = TokenVisual->TypefaceName;
					}
				}

				TextStyle.SetFont(RunFont);
				TextStyle.SetColorAndOpacity(FSlateColor(TextColor));
				return TextStyle;
			}

			/** Append a literal fragment and its corresponding style run. */
			void AppendRun(
				const FString& SourceString,
				int32 SourceBegin,
				int32 SourceEnd,
				EMDHarborCodeTokenStyle TokenStyle,
				const FMDHarborCodeBlockPalette& Palette,
				const FTextBlockStyle& DefaultTextStyle,
				const TSharedRef<FString>& ModelString,
				TArray<TSharedRef<IRun>>& Runs) const
			{
				if (SourceEnd <= SourceBegin)
				{
					return;
				}

				const FString Text = SourceString.Mid(SourceBegin, SourceEnd - SourceBegin);
				const FTextRange ModelRange(ModelString->Len(), ModelString->Len() + Text.Len());
				ModelString->Append(Text);
				Runs.Add(FSlateTextRun::Create(FRunInfo(TEXT("MDHarbor.Code")), ModelString, MakeTextStyle(TokenStyle, Palette, DefaultTextStyle), ModelRange));
			}

			TAttribute<FString> FenceInfo;
			FSlateFontInfo BaseFont;
		};
	}

	using namespace MDHarborCodeBlockMarshallerPrivate;

	/** Create a syntax highlighter for a fixed language. */
	TSharedRef<ITextLayoutMarshaller> FMDHarborCodeBlockTypeRegistry::CreateTextMarshaller(const FString& FenceInfo, const FSlateFontInfo& BaseFont) const
	{
		return CreateTextMarshaller(TAttribute<FString>(FenceInfo), BaseFont);
	}

	/** Follow changes to the current fence language during editing. */
	TSharedRef<ITextLayoutMarshaller> FMDHarborCodeBlockTypeRegistry::CreateTextMarshaller(const TAttribute<FString>& FenceInfo, const FSlateFontInfo& BaseFont) const
	{
		return MakeShareable(new FMDHarborCodeBlockMarshaller(FenceInfo, BaseFont));
	}

	/** Read syntax and surface colors from the active editor settings. */
	FMDHarborCodeBlockPalette FMDHarborCodeBlockTypeRegistry::GetPalette() const
	{
		const UMDHarborCodeBlockSettings* Settings = GetDefault<UMDHarborCodeBlockSettings>();
		return {
			Settings->BackgroundColor,
			Settings->HeaderBackgroundColor,
			Settings->TextColor,
			Settings->MutedTextColor,
			Settings->KeywordColor,
			Settings->TypeColor,
			Settings->FunctionColor,
			Settings->StringColor,
			Settings->NumberColor,
			Settings->CommentColor,
			Settings->PreprocessorColor,
			Settings->PunctuationColor
		};
	}
}
