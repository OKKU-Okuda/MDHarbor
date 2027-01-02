/** @file Language definitions, token styles and syntax highlighting for Markdown code fences. */
#pragma once

#include "CoreMinimal.h"
#include "Extensions/MDHarborCodeLanguage.h"
#include "Fonts/SlateFontInfo.h"
#include "Templates/SharedPointer.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class ITextLayoutMarshaller;

namespace MDHarborMarkdownEditor
{
	/** The style assigned to each highlighted token. */
	enum class EMDHarborCodeTokenStyle : uint8
	{
		Text,
		Keyword,
		Type,
		Function,
		String,
		Number,
		Comment,
		Preprocessor,
		Punctuation
	};

	/** A half-open range of characters with a shared style. */
	struct FMDHarborCodeToken
	{
		int32 BeginIndex = 0;
		int32 EndIndex = 0;
		EMDHarborCodeTokenStyle Style = EMDHarborCodeTokenStyle::Text;
	};

	/** Colors from the editor's code block settings. */
	struct FMDHarborCodeBlockPalette
	{
		FLinearColor BackgroundColor;
		FLinearColor HeaderBackgroundColor;
		FLinearColor TextColor;
		FLinearColor MutedTextColor;
		FLinearColor KeywordColor;
		FLinearColor TypeColor;
		FLinearColor FunctionColor;
		FLinearColor StringColor;
		FLinearColor NumberColor;
		FLinearColor CommentColor;
		FLinearColor PreprocessorColor;
		FLinearColor PunctuationColor;
	};

	/** One registered language exposed in the code block picker. */
	struct FMDHarborCodeBlockLanguageOption
	{
		FString LanguageId;
		FText DisplayName;
		FLinearColor AccentColor;
	};

	/** Define the visual style and tokenization of a code fence language. */
	class IMDHarborCodeBlockType
	{
	public:
		/** Release a registered language implementation through the common code block interface. */
		virtual ~IMDHarborCodeBlockType() = default;

		/** Return the canonical language identifier. */
		virtual FName GetTypeId() const = 0;
		/** Return the alternate spellings accepted for the language token. */
		virtual TArray<FString> GetAliases() const = 0;
		/** Return the display label for the supplied code fence header. */
		virtual FText GetDisplayName(const FString& FenceInfo) const = 0;
		/** Return the accent used for this language in the editor and picker. */
		virtual FLinearColor GetAccentColor() const = 0;
		/** Return whether the editor wraps long lines in this language. */
		virtual bool ShouldAutoWrap() const { return false; }
		/** Return whether a new line inherits indentation from the preceding source. */
		virtual bool ShouldIndent() const { return false; }
		/** Return whether closing delimiters reduce indentation in this language. */
		virtual bool ShouldDedent() const { return false; }
		/** Append non-overlapping token spans indexed into the original source. */
		virtual void Tokenize(const FString& SourceText, TArray<FMDHarborCodeToken>& OutTokens) const = 0;
	};

	/** Resolve language aliases and create Slate syntax highlighters. */
	class FMDHarborCodeBlockTypeRegistry
	{
	public:
		/** Access the registry initialized with the built-in language definitions. */
		static MDHARBOR_API FMDHarborCodeBlockTypeRegistry& Get();

		/** A distinct syntax definition may not replace an existing language or alias. */
		bool HasLanguage(const FString& Id) const;
		/** Install one validated language as a host-owned tokenizer. */
		void RegisterLanguage(FMDHarborCodeLanguage Language);
		/** Remove the entire language and all of its aliases. */
		void UnregisterLanguage(FName TypeId);
		/** Resolve indentation independently of the user's fallback highlighting preference. */
		bool CanIndent(const FString& Id, bool bDedent) const;
		/** Fall back to generic highlighting or plain text for unknown languages. */
		MDHARBOR_API TSharedRef<const IMDHarborCodeBlockType> ResolveType(const FString& FenceInfo) const;
		/** Look up an already normalized fence token without stripping another leading dot. */
		TSharedRef<const IMDHarborCodeBlockType> ResolveLanguageId(const FString& LanguageId) const;
		/** Create a syntax highlighter for a fixed language. */
		TSharedRef<ITextLayoutMarshaller> CreateTextMarshaller(const FString& FenceInfo, const FSlateFontInfo& BaseFont) const;
		/** Follow changes to the current fence language during editing. */
		TSharedRef<ITextLayoutMarshaller> CreateTextMarshaller(const TAttribute<FString>& FenceInfo, const FSlateFontInfo& BaseFont) const;
		/** Read syntax and surface colors from the active editor settings. */
		FMDHarborCodeBlockPalette GetPalette() const;
		/** Read the normalized language and optionally the unparsed file name field. */
		FString ExtractLanguageId(const FString& FenceInfo, FString* OutFileField = nullptr) const;
		/** Collect the current languages in display order. */
		MDHARBOR_API void GetLanguageOptions(TArray<FMDHarborCodeBlockLanguageOption>& OutOptions) const;

	private:
		/** Create a code block registry containing the built-in languages. */
		FMDHarborCodeBlockTypeRegistry();
		/** Register a language by identifier and normalized aliases. */
		void RegisterType(const TSharedRef<IMDHarborCodeBlockType>& Type);
		/** Define the default keywords, lexical rules and language aliases. */
		void RegisterDefaultTypes();

		TArray<TSharedRef<IMDHarborCodeBlockType>> Types;
		TMap<FString, TSharedPtr<IMDHarborCodeBlockType>> TypesByAlias;
		TSharedPtr<IMDHarborCodeBlockType> PlainTextType;
		TSharedPtr<IMDHarborCodeBlockType> GenericLanguageType;
	};
}
