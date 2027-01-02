/** @file Built-in code fence languages and Slate text runs for syntax highlighting. */
#include "Markdown/MDHarborCodeBlockTypes.h"

#include "Markdown/MDHarborMermaid.h"
#include "Settings/MDHarborCodeBlockSettings.h"

namespace MDHarborMarkdownEditor
{
	namespace MDHarborCodeBlockTypesPrivate
	{
		/** Ignore case, surrounding whitespace and a leading extension dot. */
		static FString NormalizeAlias(const FString& Alias)
		{
			FString Normalized = Alias.TrimStartAndEnd().ToLower();
			Normalized.RemoveFromStart(TEXT("."));
			return Normalized;
		}

		/** Collect language keywords for constant-time token lookup. */
		static TSet<FString> MakeWordSet(std::initializer_list<const TCHAR*> Words)
		{
			TSet<FString> Result;
			for (const TCHAR* Word : Words)
			{
				Result.Add(FString(Word));
			}
			return Result;
		}

		/** Extend an existing vocabulary with language-specific keywords. */
		static void AppendWords(TSet<FString>& Target, std::initializer_list<const TCHAR*> Words)
		{
			for (const TCHAR* Word : Words)
			{
				Target.Add(FString(Word));
			}
		}

		/** Accept language prefixes such as $ and @ at the start of a name. */
		static bool IsIdentifierStart(TCHAR Character)
		{
			return FChar::IsAlpha(Character) || Character == TEXT('_') || Character == TEXT('$') || Character == TEXT('@');
		}

		/** Recognize name continuations, including hyphenated diagram keywords. */
		static bool IsIdentifierBody(TCHAR Character)
		{
			return FChar::IsAlnum(Character) || Character == TEXT('_') || Character == TEXT('$') || Character == TEXT('@') || Character == TEXT('-');
		}

		/** Recognize preprocessor directives after leading indentation. */
		static bool IsLineStartIgnoringWhitespace(const FString& Text, int32 Index)
		{
			for (int32 Cursor = Index - 1; Cursor >= 0; --Cursor)
			{
				const TCHAR Character = Text[Cursor];
				if (Character == TEXT('\n') || Character == TEXT('\r'))
				{
					return true;
				}
				if (Character != TEXT(' ') && Character != TEXT('\t'))
				{
					return false;
				}
			}
			return true;
		}

		/** Match a nonempty delimiter at the current source position. */
		static bool StartsWithAt(const FString& Text, int32 Index, const FString& Prefix)
		{
			return !Prefix.IsEmpty() && FStringView(Text).RightChop(Index).StartsWith(Prefix, ESearchCase::IgnoreCase);
		}

		/** Find the end of a line comment or directive without consuming the next line. */
		static int32 FindLineEnd(const FString& Text, int32 Index)
		{
			const int32 NewlineIndex = Text.Find(TEXT("\n"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Index);
			return NewlineIndex == INDEX_NONE ? Text.Len() : NewlineIndex;
		}

		/** Merge adjacent spans that share a style to limit Slate text runs. */
		static void AppendToken(TArray<FMDHarborCodeToken>& Tokens, int32 BeginIndex, int32 EndIndex, EMDHarborCodeTokenStyle Style)
		{
			if (EndIndex <= BeginIndex)
			{
				return;
			}

			if (!Tokens.IsEmpty() && Tokens.Last().EndIndex == BeginIndex && Tokens.Last().Style == Style)
			{
				Tokens.Last().EndIndex = EndIndex;
				return;
			}

			Tokens.Add({ BeginIndex, EndIndex, Style });
		}

		/** Skip escaped quotes and tolerate a literal still being typed. */
		static int32 ReadStringLiteral(const FString& Text, int32 Index, TCHAR QuoteCharacter)
		{
			int32 Cursor = Index + 1;
			while (Cursor < Text.Len())
			{
				if (Text[Cursor] == TEXT('\\') && Cursor + 1 < Text.Len())
				{
					Cursor += 2;
					continue;
				}
				if (Text[Cursor] == QuoteCharacter)
				{
					return Cursor + 1;
				}
				++Cursor;
			}
			return Text.Len();
		}

		/** Scan a numeric token with optional suffixes and separators. */
		static int32 ReadNumberLiteral(const FString& Text, int32 Index)
		{
			int32 Cursor = Index;
			while (Cursor < Text.Len())
			{
				const TCHAR Character = Text[Cursor];
				if (!FChar::IsAlnum(Character) && Character != TEXT('.') && Character != TEXT('_') && Character != TEXT('+') && Character != TEXT('-'))
				{
					break;
				}
				++Cursor;
			}
			return Cursor;
		}

		/** Check whether an opening parenthesis follows this name. */
		static bool IsFunctionIdentifier(const FString& Text, int32 IdentifierEnd)
		{
			int32 Cursor = IdentifierEnd;
			while (Cursor < Text.Len() && (Text[Cursor] == TEXT(' ') || Text[Cursor] == TEXT('\t')))
			{
				++Cursor;
			}
			return Cursor < Text.Len() && Text[Cursor] == TEXT('(');
		}

		/** Apply the language's keyword case policy. */
		static FString NormalizeWordForLookup(const FString& Word, bool bCaseSensitive)
		{
			return bCaseSensitive ? Word : Word.ToLower();
		}

		/** Plain text keeps the author's language token without applying syntax colors. */
		class FMDHarborPlainTextCodeBlockType : public IMDHarborCodeBlockType
		{
		public:
			/** Return the canonical language identifier. */
			virtual FName GetTypeId() const override
			{
				// Use the text type when no installed language matches the fence.
				return TEXT("text");
			}

			/** Return the alternate spellings accepted for the language token. */
			virtual TArray<FString> GetAliases() const override
			{
				// Accept common plain-text fence aliases without losing the original token.
				return { TEXT("text"), TEXT("txt"), TEXT("plain"), TEXT("plaintext"), TEXT("log") };
			}

			/** Return the display label for the supplied code fence header. */
			virtual FText GetDisplayName(const FString& FenceInfo) const override
			{
				// Retain an unknown language name instead of replacing it with the fallback label.
				const FString LanguageId = FMDHarborCodeBlockTypeRegistry::Get().ExtractLanguageId(FenceInfo);
				return LanguageId.IsEmpty() || LanguageId == TEXT("text")
					? NSLOCTEXT("MDHarborCode", "PlainText", "Text") : FText::FromString(LanguageId);
			}

			/** Return the accent used for this language in the editor and picker. */
			virtual FLinearColor GetAccentColor() const override
			{
				// Use a neutral accent for text without a syntax definition.
				return FLinearColor(0.42f, 0.48f, 0.56f);
			}

			/** Return whether the editor wraps long lines in this language. */
			virtual bool ShouldAutoWrap() const override
			{
				// Permit wrapping in prose-like text and log fences.
				return true;
			}

			/** Append non-overlapping token spans indexed into the original source. */
			virtual void Tokenize(const FString& SourceText, TArray<FMDHarborCodeToken>& OutTokens) const override
			{
				// Apply a single text style without splitting the submitted source.
				AppendToken(OutTokens, 0, SourceText.Len(), EMDHarborCodeTokenStyle::Text);
			}
		};

		/** Apply a language definition to literal source without changing its spelling. */
		class FMDHarborLanguageCodeBlockType : public IMDHarborCodeBlockType
		{
		public:
			/** Take ownership of one language's lexical rules. */
			explicit FMDHarborLanguageCodeBlockType(FMDHarborCodeLanguage InDefinition)
				: Definition(MoveTemp(InDefinition))
			{
			}

			/** Return the canonical language identifier. */
			virtual FName GetTypeId() const override
			{
				return Definition.TypeId;
			}

			/** Return the alternate spellings accepted for the language token. */
			virtual TArray<FString> GetAliases() const override
			{
				// Match the short language names accepted by this definition.
				return Definition.Aliases;
			}

			/** Return the display label for the supplied code fence header. */
			virtual FText GetDisplayName(const FString&) const override { return Definition.DisplayName; }
			/** Return whether a new line inherits indentation from the preceding source. */
			virtual bool ShouldIndent() const override { return Definition.bAutoIndent; }
			/** Return whether closing delimiters reduce indentation in this language. */
			virtual bool ShouldDedent() const override { return Definition.bAutoDedent; }

			/** Return the accent used for this language in the editor and picker. */
			virtual FLinearColor GetAccentColor() const override
			{
				// Use the accent supplied by the language definition.
				return Definition.AccentColor;
			}

			/** Append non-overlapping token spans indexed into the original source. */
			virtual void Tokenize(const FString& SourceText, TArray<FMDHarborCodeToken>& OutTokens) const override
			{
				// Lex strings, operators, comments and keywords into non-overlapping spans.
				for (int32 Index = 0; Index < SourceText.Len();)
				{
					if (Definition.bUsePreprocessor && SourceText[Index] == TEXT('#') && IsLineStartIgnoringWhitespace(SourceText, Index))
					{
						const int32 EndIndex = FindLineEnd(SourceText, Index);
						AppendToken(OutTokens, Index, EndIndex, EMDHarborCodeTokenStyle::Preprocessor);
						Index = EndIndex;
						continue;
					}

					bool bConsumedComment = false;
					for (const TPair<FString, FString>& Delimiter : Definition.MultiLineCommentDelimiters)
					{
						if (StartsWithAt(SourceText, Index, Delimiter.Key))
						{
							const int32 CommentEnd = SourceText.Find(Delimiter.Value, ESearchCase::CaseSensitive, ESearchDir::FromStart, Index + Delimiter.Key.Len());
							const int32 EndIndex = CommentEnd == INDEX_NONE ? SourceText.Len() : CommentEnd + Delimiter.Value.Len();
							AppendToken(OutTokens, Index, EndIndex, EMDHarborCodeTokenStyle::Comment);
							Index = EndIndex;
							bConsumedComment = true;
							break;
						}
					}
					if (bConsumedComment)
					{
						continue;
					}

					bool bConsumedSingleLineComment = false;
					for (const FString& Prefix : Definition.SingleLineCommentPrefixes)
					{
						if (StartsWithAt(SourceText, Index, Prefix))
						{
							const int32 EndIndex = FindLineEnd(SourceText, Index);
							AppendToken(OutTokens, Index, EndIndex, EMDHarborCodeTokenStyle::Comment);
							Index = EndIndex;
							bConsumedSingleLineComment = true;
							break;
						}
					}
					if (bConsumedSingleLineComment)
					{
						continue;
					}

					const TCHAR Character = SourceText[Index];
					if (Character == TEXT('"') || Character == TEXT('\'') || (Definition.bAllowBacktickStrings && Character == TEXT('`')))
					{
						const int32 EndIndex = ReadStringLiteral(SourceText, Index, Character);
						AppendToken(OutTokens, Index, EndIndex, EMDHarborCodeTokenStyle::String);
						Index = EndIndex;
						continue;
					}

					if (FChar::IsDigit(Character))
					{
						const int32 EndIndex = ReadNumberLiteral(SourceText, Index);
						AppendToken(OutTokens, Index, EndIndex, EMDHarborCodeTokenStyle::Number);
						Index = EndIndex;
						continue;
					}

					if (IsIdentifierStart(Character))
					{
						int32 EndIndex = Index + 1;
						while (EndIndex < SourceText.Len() && IsIdentifierBody(SourceText[EndIndex]))
						{
							++EndIndex;
						}

						const FString Word = SourceText.Mid(Index, EndIndex - Index);
						const FString LookupWord = NormalizeWordForLookup(Word, Definition.bCaseSensitive);
						if (Definition.Keywords.Contains(LookupWord))
						{
							AppendToken(OutTokens, Index, EndIndex, EMDHarborCodeTokenStyle::Keyword);
						}
						else if (Definition.TypeWords.Contains(LookupWord))
						{
							AppendToken(OutTokens, Index, EndIndex, EMDHarborCodeTokenStyle::Type);
						}
						else if (IsFunctionIdentifier(SourceText, EndIndex))
						{
							AppendToken(OutTokens, Index, EndIndex, EMDHarborCodeTokenStyle::Function);
						}

						Index = EndIndex;
						continue;
					}

					if (FString(TEXT("{}[]()<>.,;:+-*/=%!&|^~?")).Contains(FString::Chr(Character)))
					{
						AppendToken(OutTokens, Index, Index + 1, EMDHarborCodeTokenStyle::Punctuation);
					}
					++Index;
				}
			}

		private:
			FMDHarborCodeLanguage Definition;
		};

		/** Collect the lookup tables, delimiters and visual style for one language. */
		static FMDHarborCodeLanguage MakeLanguage(
			const TCHAR* TypeId,
			const TCHAR* DisplayName,
			std::initializer_list<const TCHAR*> Aliases,
			const TSet<FString>& Keywords,
			const TSet<FString>& TypeWords,
			FLinearColor AccentColor,
			std::initializer_list<const TCHAR*> SingleLineComments = { TEXT("//") },
			std::initializer_list<TPair<FString, FString>> MultiLineComments = { TPair<FString, FString>(TEXT("/*"), TEXT("*/")) },
			bool bUsePreprocessor = false,
			bool bAllowBacktickStrings = false,
			bool bCaseSensitive = true)
		{
			FMDHarborCodeLanguage Definition;
			Definition.TypeId = TypeId;
			Definition.DisplayName = FText::FromString(DisplayName);
			for (const TCHAR* Alias : Aliases)
			{
				Definition.Aliases.Add(FString(Alias));
			}
			Definition.Keywords = Keywords;
			Definition.TypeWords = TypeWords;
			Definition.AccentColor = AccentColor;
			for (const TCHAR* Prefix : SingleLineComments)
			{
				Definition.SingleLineCommentPrefixes.Add(FString(Prefix));
			}
			for (const TPair<FString, FString>& Pair : MultiLineComments)
			{
				Definition.MultiLineCommentDelimiters.Add(Pair);
			}
			Definition.bUsePreprocessor = bUsePreprocessor;
			Definition.bAllowBacktickStrings = bAllowBacktickStrings;
			Definition.bCaseSensitive = bCaseSensitive;
			return Definition;
		}

	}

	using namespace MDHarborCodeBlockTypesPrivate;

	/** Access the registry initialized with the built-in language definitions. */
	FMDHarborCodeBlockTypeRegistry& FMDHarborCodeBlockTypeRegistry::Get()
	{
		static FMDHarborCodeBlockTypeRegistry Registry;
		return Registry;
	}

	/** Create a code block registry containing the built-in languages. */
	FMDHarborCodeBlockTypeRegistry::FMDHarborCodeBlockTypeRegistry()
	{
		// Install the built-in languages before any lookup can request a fallback.
		RegisterDefaultTypes();
	}

	/** Check the same normalized keys used by the language picker. */
	bool FMDHarborCodeBlockTypeRegistry::HasLanguage(const FString& Id) const
	{
		return TypesByAlias.Contains(NormalizeAlias(Id));
	}

	/** External rules are copied into this module. A retained tokenizer cannot call an unloaded provider. */
	void FMDHarborCodeBlockTypeRegistry::RegisterLanguage(FMDHarborCodeLanguage Language)
	{
		if (!Language.bCaseSensitive)
		{
			const auto Lowercase = [](TSet<FString>& Words)
			{
				TSet<FString> Result;
				Result.Reserve(Words.Num());
				for (const FString& Word : Words)
				{
					Result.Add(Word.ToLower());
				}
				Words = MoveTemp(Result);
			};
			Lowercase(Language.Keywords);
			Lowercase(Language.TypeWords);
		}
		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MoveTemp(Language)));
	}

	/** Release all spellings at once before another provider can claim the same language. */
	void FMDHarborCodeBlockTypeRegistry::UnregisterLanguage(FName TypeId)
	{
		for (auto It = TypesByAlias.CreateIterator(); It; ++It)
		{
			if (It.Value()->GetTypeId() == TypeId)
			{
				It.RemoveCurrent();
			}
		}
		Types.RemoveAll([TypeId](const auto& Item) { return Item->GetTypeId() == TypeId; });
	}

	/** Empty fences are prose. Unknown named languages keep the generic editor's indentation. */
	bool FMDHarborCodeBlockTypeRegistry::CanIndent(const FString& Id, bool bDedent) const
	{
		const FString Token = NormalizeAlias(Id);
		if (Token.IsEmpty())
		{
			return false;
		}
		const TSharedPtr<IMDHarborCodeBlockType>* Type = TypesByAlias.Find(Token);
		return !Type || (bDedent ? (*Type)->ShouldDedent() : (*Type)->ShouldIndent());
	}

	/** Register a language by identifier and normalized aliases. */
	void FMDHarborCodeBlockTypeRegistry::RegisterType(const TSharedRef<IMDHarborCodeBlockType>& Type)
	{
		Types.Add(Type);
		for (const FString& Alias : Type->GetAliases())
		{
			const FString NormalizedAlias = NormalizeAlias(Alias);
			if (!NormalizedAlias.IsEmpty())
			{
				TypesByAlias.Add(NormalizedAlias, Type);
			}
		}

		const FString TypeId = NormalizeAlias(Type->GetTypeId().ToString());
		if (!TypeId.IsEmpty())
		{
			TypesByAlias.Add(TypeId, Type);
		}
	}

	/** Fall back to generic highlighting or plain text for unknown languages. */
	TSharedRef<const IMDHarborCodeBlockType> FMDHarborCodeBlockTypeRegistry::ResolveType(const FString& FenceInfo) const
	{
		return ResolveLanguageId(ExtractLanguageId(FenceInfo));
	}

	/** Look up an already normalized fence token without stripping another leading dot. */
	TSharedRef<const IMDHarborCodeBlockType> FMDHarborCodeBlockTypeRegistry::ResolveLanguageId(const FString& LanguageId) const
	{
		if (!LanguageId.IsEmpty())
		{
			if (const TSharedPtr<IMDHarborCodeBlockType>* FoundType = TypesByAlias.Find(LanguageId))
			{
				return (*FoundType).ToSharedRef();
			}

			const UMDHarborCodeBlockSettings* Settings = GetDefault<UMDHarborCodeBlockSettings>();
			if (Settings != nullptr && Settings->bHighlightUnknownLanguages && GenericLanguageType.IsValid())
			{
				return GenericLanguageType.ToSharedRef();
			}
		}

		return PlainTextType.ToSharedRef();
	}

	/** Read the normalized language and optionally the unparsed file name field. */
	FString FMDHarborCodeBlockTypeRegistry::ExtractLanguageId(const FString& FenceInfo, FString* OutFileField) const
	{
		const FStringView Header = FStringView(FenceInfo).TrimStartAndEnd();
		int32 TokenEnd = Header.Len();
		FStringView FileField;
		for (int32 Index = 0; Index < Header.Len(); ++Index)
		{
			const TCHAR Character = Header[Index];
			const bool bFileSeparator = FChar::IsWhitespace(Character) || Character == TEXT(':');
			if (bFileSeparator || Character == TEXT(',') || Character == TEXT('{'))
			{
				TokenEnd = Index;
				if (bFileSeparator && OutFileField)
				{
					FileField = Header.Mid(Index + 1).TrimStart();
				}
				break;
			}
		}

		const FString LanguageId = NormalizeAlias(FString(Header.Left(TokenEnd)));
		if (OutFileField)
		{
			*OutFileField = FString(FileField);
		}
		return LanguageId;
	}

	/** Collect the current languages in display order. */
	void FMDHarborCodeBlockTypeRegistry::GetLanguageOptions(TArray<FMDHarborCodeBlockLanguageOption>& OutOptions) const
	{
		OutOptions.Reset();
		for (const TSharedRef<IMDHarborCodeBlockType>& Type : Types)
		{
			const FString LanguageId = NormalizeAlias(Type->GetTypeId().ToString());
			if (LanguageId.IsEmpty())
			{
				continue;
			}

			OutOptions.Add({
				LanguageId,
				Type->GetDisplayName(LanguageId),
				Type->GetAccentColor()
			});
		}

		OutOptions.Sort([](const FMDHarborCodeBlockLanguageOption& Left, const FMDHarborCodeBlockLanguageOption& Right)
		{
			return Left.DisplayName.ToString() < Right.DisplayName.ToString();
		});
	}

	/** Define the default keywords, lexical rules and language aliases. */
	void FMDHarborCodeBlockTypeRegistry::RegisterDefaultTypes()
	{
		TSet<FString> CommonLiterals = MakeWordSet({ TEXT("true"), TEXT("false"), TEXT("null"), TEXT("nil"), TEXT("none"), TEXT("undefined") });
		TSet<FString> CLikeKeywords = MakeWordSet({
			TEXT("alignas"), TEXT("alignof"), TEXT("asm"), TEXT("auto"), TEXT("break"), TEXT("case"), TEXT("catch"), TEXT("class"), TEXT("const"), TEXT("constexpr"),
			TEXT("continue"), TEXT("default"), TEXT("delete"), TEXT("do"), TEXT("else"), TEXT("enum"), TEXT("explicit"), TEXT("export"), TEXT("extern"), TEXT("for"),
			TEXT("friend"), TEXT("goto"), TEXT("if"), TEXT("inline"), TEXT("mutable"), TEXT("namespace"), TEXT("new"), TEXT("noexcept"), TEXT("operator"), TEXT("override"),
			TEXT("private"), TEXT("protected"), TEXT("public"), TEXT("return"), TEXT("sizeof"), TEXT("static"), TEXT("struct"), TEXT("switch"), TEXT("template"), TEXT("this"),
			TEXT("throw"), TEXT("try"), TEXT("typedef"), TEXT("typename"), TEXT("using"), TEXT("virtual"), TEXT("volatile"), TEXT("while")
		});
		AppendWords(CLikeKeywords, { TEXT("UCLASS"), TEXT("USTRUCT"), TEXT("UENUM"), TEXT("UFUNCTION"), TEXT("UPROPERTY"), TEXT("GENERATED_BODY"), TEXT("TEXT") });
		TSet<FString> CLikeTypes = MakeWordSet({
			TEXT("bool"), TEXT("char"), TEXT("double"), TEXT("float"), TEXT("int"), TEXT("long"), TEXT("short"), TEXT("signed"), TEXT("unsigned"), TEXT("void"),
			TEXT("uint8"), TEXT("uint16"), TEXT("uint32"), TEXT("uint64"), TEXT("int8"), TEXT("int16"), TEXT("int32"), TEXT("int64"), TEXT("FString"), TEXT("FName"),
			TEXT("FText"), TEXT("FVector"), TEXT("FRotator"), TEXT("FLinearColor"), TEXT("TArray"), TEXT("TMap"), TEXT("TSet"), TEXT("TSharedPtr"), TEXT("TSharedRef")
		});

		TSet<FString> CsKeywords = CLikeKeywords;
		AppendWords(CsKeywords, { TEXT("abstract"), TEXT("as"), TEXT("async"), TEXT("await"), TEXT("base"), TEXT("checked"), TEXT("delegate"), TEXT("event"), TEXT("finally"), TEXT("foreach"), TEXT("in"), TEXT("interface"), TEXT("internal"), TEXT("is"), TEXT("lock"), TEXT("out"), TEXT("params"), TEXT("partial"), TEXT("record"), TEXT("ref"), TEXT("sealed"), TEXT("stackalloc"), TEXT("typeof"), TEXT("unchecked"), TEXT("var"), TEXT("when"), TEXT("where"), TEXT("yield") });
		TSet<FString> CsTypes = MakeWordSet({ TEXT("bool"), TEXT("byte"), TEXT("char"), TEXT("decimal"), TEXT("double"), TEXT("float"), TEXT("int"), TEXT("long"), TEXT("object"), TEXT("sbyte"), TEXT("short"), TEXT("string"), TEXT("uint"), TEXT("ulong"), TEXT("ushort"), TEXT("void") });

		TSet<FString> JsKeywords = MakeWordSet({ TEXT("async"), TEXT("await"), TEXT("break"), TEXT("case"), TEXT("catch"), TEXT("class"), TEXT("const"), TEXT("continue"), TEXT("debugger"), TEXT("default"), TEXT("delete"), TEXT("do"), TEXT("else"), TEXT("export"), TEXT("extends"), TEXT("finally"), TEXT("for"), TEXT("from"), TEXT("function"), TEXT("if"), TEXT("import"), TEXT("in"), TEXT("instanceof"), TEXT("let"), TEXT("new"), TEXT("of"), TEXT("return"), TEXT("static"), TEXT("super"), TEXT("switch"), TEXT("this"), TEXT("throw"), TEXT("try"), TEXT("typeof"), TEXT("var"), TEXT("void"), TEXT("while"), TEXT("with"), TEXT("yield") });
		AppendWords(JsKeywords, { TEXT("interface"), TEXT("implements"), TEXT("namespace"), TEXT("type"), TEXT("readonly"), TEXT("private"), TEXT("protected"), TEXT("public"), TEXT("declare") });
		TSet<FString> JsTypes = MakeWordSet({ TEXT("any"), TEXT("bigint"), TEXT("boolean"), TEXT("never"), TEXT("number"), TEXT("object"), TEXT("string"), TEXT("symbol"), TEXT("unknown"), TEXT("void"), TEXT("Array"), TEXT("Map"), TEXT("Promise"), TEXT("Record"), TEXT("Set") });

		TSet<FString> PythonKeywords = MakeWordSet({ TEXT("and"), TEXT("as"), TEXT("assert"), TEXT("async"), TEXT("await"), TEXT("break"), TEXT("class"), TEXT("continue"), TEXT("def"), TEXT("del"), TEXT("elif"), TEXT("else"), TEXT("except"), TEXT("finally"), TEXT("for"), TEXT("from"), TEXT("global"), TEXT("if"), TEXT("import"), TEXT("in"), TEXT("is"), TEXT("lambda"), TEXT("nonlocal"), TEXT("not"), TEXT("or"), TEXT("pass"), TEXT("raise"), TEXT("return"), TEXT("try"), TEXT("while"), TEXT("with"), TEXT("yield"), TEXT("True"), TEXT("False"), TEXT("None") });
		TSet<FString> PythonTypes = MakeWordSet({ TEXT("bool"), TEXT("bytes"), TEXT("dict"), TEXT("float"), TEXT("int"), TEXT("list"), TEXT("object"), TEXT("set"), TEXT("str"), TEXT("tuple") });

		TSet<FString> DataKeywords = CommonLiterals;
		AppendWords(DataKeywords, { TEXT("yes"), TEXT("no"), TEXT("on"), TEXT("off") });

		TSet<FString> SqlKeywords = MakeWordSet({ TEXT("add"), TEXT("alter"), TEXT("and"), TEXT("as"), TEXT("asc"), TEXT("between"), TEXT("by"), TEXT("case"), TEXT("create"), TEXT("delete"), TEXT("desc"), TEXT("distinct"), TEXT("drop"), TEXT("else"), TEXT("end"), TEXT("exists"), TEXT("from"), TEXT("group"), TEXT("having"), TEXT("in"), TEXT("index"), TEXT("inner"), TEXT("insert"), TEXT("into"), TEXT("is"), TEXT("join"), TEXT("left"), TEXT("like"), TEXT("limit"), TEXT("not"), TEXT("null"), TEXT("on"), TEXT("or"), TEXT("order"), TEXT("outer"), TEXT("primary"), TEXT("right"), TEXT("select"), TEXT("set"), TEXT("table"), TEXT("then"), TEXT("union"), TEXT("update"), TEXT("values"), TEXT("when"), TEXT("where") });
		TSet<FString> SqlTypes = MakeWordSet({ TEXT("bigint"), TEXT("bit"), TEXT("boolean"), TEXT("char"), TEXT("date"), TEXT("datetime"), TEXT("decimal"), TEXT("float"), TEXT("int"), TEXT("integer"), TEXT("numeric"), TEXT("nvarchar"), TEXT("real"), TEXT("text"), TEXT("timestamp"), TEXT("varchar") });

		TSet<FString> ShellKeywords = MakeWordSet({ TEXT("case"), TEXT("do"), TEXT("done"), TEXT("elif"), TEXT("else"), TEXT("esac"), TEXT("export"), TEXT("fi"), TEXT("for"), TEXT("function"), TEXT("if"), TEXT("in"), TEXT("local"), TEXT("read"), TEXT("return"), TEXT("select"), TEXT("set"), TEXT("shift"), TEXT("then"), TEXT("trap"), TEXT("until"), TEXT("while") });
		TSet<FString> PowerShellKeywords = MakeWordSet({ TEXT("begin"), TEXT("break"), TEXT("catch"), TEXT("class"), TEXT("continue"), TEXT("data"), TEXT("do"), TEXT("dynamicparam"), TEXT("else"), TEXT("elseif"), TEXT("end"), TEXT("exit"), TEXT("filter"), TEXT("finally"), TEXT("for"), TEXT("foreach"), TEXT("from"), TEXT("function"), TEXT("if"), TEXT("in"), TEXT("param"), TEXT("process"), TEXT("return"), TEXT("switch"), TEXT("throw"), TEXT("trap"), TEXT("try"), TEXT("until"), TEXT("using"), TEXT("while") });

		PlainTextType = MakeShared<FMDHarborPlainTextCodeBlockType>();
		RegisterType(PlainTextType.ToSharedRef());

		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("cpp"), TEXT("C++"), { TEXT("c"), TEXT("cc"), TEXT("cpp"), TEXT("cxx"), TEXT("c++"), TEXT("h"), TEXT("hpp"), TEXT("hxx"), TEXT("unreal"), TEXT("uecpp") }, CLikeKeywords, CLikeTypes, FLinearColor(0.36f, 0.57f, 0.96f), { TEXT("//") }, { TPair<FString, FString>(TEXT("/*"), TEXT("*/")) }, true)));
		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("csharp"), TEXT("C#"), { TEXT("cs"), TEXT("csharp"), TEXT("c#") }, CsKeywords, CsTypes, FLinearColor(0.56f, 0.78f, 0.36f), { TEXT("//") }, { TPair<FString, FString>(TEXT("/*"), TEXT("*/")) }, true)));
		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("java"), TEXT("Java"), { TEXT("java") }, CsKeywords, CsTypes, FLinearColor(0.96f, 0.50f, 0.36f), { TEXT("//") }, { TPair<FString, FString>(TEXT("/*"), TEXT("*/")) })));
		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("javascript"), TEXT("JavaScript"), { TEXT("js"), TEXT("jsx"), TEXT("javascript"), TEXT("mjs"), TEXT("cjs") }, JsKeywords, JsTypes, FLinearColor(0.95f, 0.82f, 0.28f), { TEXT("//") }, { TPair<FString, FString>(TEXT("/*"), TEXT("*/")) }, false, true)));
		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("typescript"), TEXT("TypeScript"), { TEXT("ts"), TEXT("tsx"), TEXT("typescript") }, JsKeywords, JsTypes, FLinearColor(0.38f, 0.66f, 0.96f), { TEXT("//") }, { TPair<FString, FString>(TEXT("/*"), TEXT("*/")) }, false, true)));
		FMDHarborCodeLanguage Python = MakeLanguage(TEXT("python"), TEXT("Python"), { TEXT("py"), TEXT("python") }, PythonKeywords, PythonTypes, FLinearColor(0.43f, 0.67f, 0.92f), { TEXT("#") }, { TPair<FString, FString>(TEXT("\"\"\""), TEXT("\"\"\"")), TPair<FString, FString>(TEXT("'''"), TEXT("'''")) });
		Python.bAutoDedent = false;
		RegisterLanguage(MoveTemp(Python));
		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("json"), TEXT("JSON"), { TEXT("json"), TEXT("jsonc") }, DataKeywords, TSet<FString>(), FLinearColor(0.82f, 0.72f, 0.46f), { TEXT("//") }, { TPair<FString, FString>(TEXT("/*"), TEXT("*/")) })));
		FMDHarborCodeLanguage Yaml = MakeLanguage(TEXT("yaml"), TEXT("YAML"), { TEXT("yaml"), TEXT("yml") }, DataKeywords, TSet<FString>(), FLinearColor(0.86f, 0.48f, 0.48f), { TEXT("#") }, {});
		Yaml.bAutoDedent = false;
		RegisterLanguage(MoveTemp(Yaml));
		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("toml"), TEXT("TOML"), { TEXT("toml") }, DataKeywords, TSet<FString>(), FLinearColor(0.78f, 0.55f, 0.38f), { TEXT("#") }, {})));
		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("ini"), TEXT("INI"), { TEXT("ini"), TEXT("cfg"), TEXT("config"), TEXT("uproject"), TEXT("uplugin") }, DataKeywords, TSet<FString>(), FLinearColor(0.62f, 0.66f, 0.72f), { TEXT(";"), TEXT("#") }, {})));
		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("html"), TEXT("HTML"), { TEXT("html"), TEXT("htm"), TEXT("xml"), TEXT("svg") }, MakeWordSet({ TEXT("doctype"), TEXT("html"), TEXT("head"), TEXT("body"), TEXT("div"), TEXT("span"), TEXT("script"), TEXT("style"), TEXT("template"), TEXT("section"), TEXT("article"), TEXT("img"), TEXT("video"), TEXT("a") }), TSet<FString>(), FLinearColor(0.95f, 0.45f, 0.30f), {}, { TPair<FString, FString>(TEXT("<!--"), TEXT("-->")) }, false, false, false)));
		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("css"), TEXT("CSS"), { TEXT("css"), TEXT("scss"), TEXT("sass"), TEXT("less") }, MakeWordSet({ TEXT("and"), TEXT("important"), TEXT("media"), TEXT("not"), TEXT("only"), TEXT("supports") }), MakeWordSet({ TEXT("absolute"), TEXT("block"), TEXT("flex"), TEXT("grid"), TEXT("inline"), TEXT("none"), TEXT("relative"), TEXT("solid"), TEXT("var") }), FLinearColor(0.44f, 0.70f, 0.95f), { TEXT("//") }, { TPair<FString, FString>(TEXT("/*"), TEXT("*/")) })));
		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("sql"), TEXT("SQL"), { TEXT("sql") }, SqlKeywords, SqlTypes, FLinearColor(0.52f, 0.78f, 0.84f), { TEXT("--") }, { TPair<FString, FString>(TEXT("/*"), TEXT("*/")) }, false, false, false)));
		FMDHarborCodeLanguage Shell = MakeLanguage(TEXT("shell"), TEXT("Shell"), { TEXT("sh"), TEXT("bash"), TEXT("zsh"), TEXT("shell") }, ShellKeywords, TSet<FString>(), FLinearColor(0.48f, 0.80f, 0.54f), { TEXT("#") }, {}, false, true);
		Shell.DisplayName = NSLOCTEXT("MDHarborCode", "Shell", "Shell");
		RegisterLanguage(MoveTemp(Shell));
		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("powershell"), TEXT("PowerShell"), { TEXT("ps1"), TEXT("powershell"), TEXT("pwsh") }, PowerShellKeywords, TSet<FString>(), FLinearColor(0.37f, 0.62f, 0.95f), { TEXT("#") }, { TPair<FString, FString>(TEXT("<#"), TEXT("#>")) }, false, true, false)));
		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("ruby"), TEXT("Ruby"), { TEXT("rb"), TEXT("ruby") }, MakeWordSet({ TEXT("alias"), TEXT("and"), TEXT("begin"), TEXT("break"), TEXT("case"), TEXT("class"), TEXT("def"), TEXT("defined?"), TEXT("do"), TEXT("else"), TEXT("elsif"), TEXT("end"), TEXT("ensure"), TEXT("for"), TEXT("if"), TEXT("in"), TEXT("module"), TEXT("next"), TEXT("not"), TEXT("or"), TEXT("redo"), TEXT("rescue"), TEXT("retry"), TEXT("return"), TEXT("self"), TEXT("super"), TEXT("then"), TEXT("undef"), TEXT("unless"), TEXT("until"), TEXT("when"), TEXT("while"), TEXT("yield") }), TSet<FString>(), FLinearColor(0.84f, 0.28f, 0.35f), { TEXT("#") }, {})));
		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("php"), TEXT("PHP"), { TEXT("php") }, JsKeywords, MakeWordSet({ TEXT("array"), TEXT("bool"), TEXT("callable"), TEXT("float"), TEXT("int"), TEXT("iterable"), TEXT("mixed"), TEXT("object"), TEXT("string"), TEXT("void") }), FLinearColor(0.55f, 0.58f, 0.86f), { TEXT("//"), TEXT("#") }, { TPair<FString, FString>(TEXT("/*"), TEXT("*/")) })));
		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("lua"), TEXT("Lua"), { TEXT("lua") }, MakeWordSet({ TEXT("and"), TEXT("break"), TEXT("do"), TEXT("else"), TEXT("elseif"), TEXT("end"), TEXT("false"), TEXT("for"), TEXT("function"), TEXT("goto"), TEXT("if"), TEXT("in"), TEXT("local"), TEXT("nil"), TEXT("not"), TEXT("or"), TEXT("repeat"), TEXT("return"), TEXT("then"), TEXT("true"), TEXT("until"), TEXT("while") }), TSet<FString>(), FLinearColor(0.36f, 0.48f, 0.88f), { TEXT("--") }, { TPair<FString, FString>(TEXT("--[["), TEXT("]]")) })));
		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("rust"), TEXT("Rust"), { TEXT("rs"), TEXT("rust") }, MakeWordSet({ TEXT("as"), TEXT("async"), TEXT("await"), TEXT("break"), TEXT("const"), TEXT("continue"), TEXT("crate"), TEXT("dyn"), TEXT("else"), TEXT("enum"), TEXT("extern"), TEXT("fn"), TEXT("for"), TEXT("if"), TEXT("impl"), TEXT("in"), TEXT("let"), TEXT("loop"), TEXT("match"), TEXT("mod"), TEXT("move"), TEXT("mut"), TEXT("pub"), TEXT("ref"), TEXT("return"), TEXT("self"), TEXT("Self"), TEXT("static"), TEXT("struct"), TEXT("super"), TEXT("trait"), TEXT("type"), TEXT("unsafe"), TEXT("use"), TEXT("where"), TEXT("while") }), MakeWordSet({ TEXT("bool"), TEXT("char"), TEXT("f32"), TEXT("f64"), TEXT("i8"), TEXT("i16"), TEXT("i32"), TEXT("i64"), TEXT("i128"), TEXT("isize"), TEXT("str"), TEXT("u8"), TEXT("u16"), TEXT("u32"), TEXT("u64"), TEXT("u128"), TEXT("usize"), TEXT("Vec"), TEXT("Option"), TEXT("Result") }), FLinearColor(0.86f, 0.47f, 0.30f), { TEXT("//") }, { TPair<FString, FString>(TEXT("/*"), TEXT("*/")) })));
		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("go"), TEXT("Go"), { TEXT("go"), TEXT("golang") }, MakeWordSet({ TEXT("break"), TEXT("case"), TEXT("chan"), TEXT("const"), TEXT("continue"), TEXT("default"), TEXT("defer"), TEXT("else"), TEXT("fallthrough"), TEXT("for"), TEXT("func"), TEXT("go"), TEXT("goto"), TEXT("if"), TEXT("import"), TEXT("interface"), TEXT("map"), TEXT("package"), TEXT("range"), TEXT("return"), TEXT("select"), TEXT("struct"), TEXT("switch"), TEXT("type"), TEXT("var") }), MakeWordSet({ TEXT("bool"), TEXT("byte"), TEXT("complex64"), TEXT("complex128"), TEXT("error"), TEXT("float32"), TEXT("float64"), TEXT("int"), TEXT("int8"), TEXT("int16"), TEXT("int32"), TEXT("int64"), TEXT("rune"), TEXT("string"), TEXT("uint"), TEXT("uint8"), TEXT("uint16"), TEXT("uint32"), TEXT("uint64"), TEXT("uintptr") }), FLinearColor(0.35f, 0.76f, 0.88f), { TEXT("//") }, { TPair<FString, FString>(TEXT("/*"), TEXT("*/")) }, false, true)));
		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("kotlin"), TEXT("Kotlin"), { TEXT("kt"), TEXT("kts"), TEXT("kotlin") }, MakeWordSet({ TEXT("as"), TEXT("break"), TEXT("by"), TEXT("catch"), TEXT("class"), TEXT("companion"), TEXT("constructor"), TEXT("continue"), TEXT("data"), TEXT("do"), TEXT("else"), TEXT("enum"), TEXT("false"), TEXT("finally"), TEXT("for"), TEXT("fun"), TEXT("if"), TEXT("import"), TEXT("in"), TEXT("interface"), TEXT("is"), TEXT("null"), TEXT("object"), TEXT("override"), TEXT("package"), TEXT("return"), TEXT("sealed"), TEXT("super"), TEXT("this"), TEXT("throw"), TEXT("true"), TEXT("try"), TEXT("typealias"), TEXT("val"), TEXT("var"), TEXT("when"), TEXT("while") }), MakeWordSet({ TEXT("Any"), TEXT("Boolean"), TEXT("Byte"), TEXT("Char"), TEXT("Double"), TEXT("Float"), TEXT("Int"), TEXT("Long"), TEXT("Short"), TEXT("String"), TEXT("Unit") }), FLinearColor(0.70f, 0.45f, 0.95f), { TEXT("//") }, { TPair<FString, FString>(TEXT("/*"), TEXT("*/")) })));
		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("swift"), TEXT("Swift"), { TEXT("swift") }, MakeWordSet({ TEXT("actor"), TEXT("as"), TEXT("associatedtype"), TEXT("async"), TEXT("await"), TEXT("break"), TEXT("case"), TEXT("catch"), TEXT("class"), TEXT("continue"), TEXT("defer"), TEXT("deinit"), TEXT("do"), TEXT("else"), TEXT("enum"), TEXT("extension"), TEXT("fallthrough"), TEXT("false"), TEXT("fileprivate"), TEXT("for"), TEXT("func"), TEXT("guard"), TEXT("if"), TEXT("import"), TEXT("in"), TEXT("init"), TEXT("inout"), TEXT("internal"), TEXT("is"), TEXT("let"), TEXT("nil"), TEXT("open"), TEXT("operator"), TEXT("private"), TEXT("protocol"), TEXT("public"), TEXT("repeat"), TEXT("return"), TEXT("self"), TEXT("static"), TEXT("struct"), TEXT("subscript"), TEXT("super"), TEXT("switch"), TEXT("throw"), TEXT("true"), TEXT("try"), TEXT("typealias"), TEXT("var"), TEXT("where"), TEXT("while") }), MakeWordSet({ TEXT("Any"), TEXT("Bool"), TEXT("Character"), TEXT("Double"), TEXT("Float"), TEXT("Int"), TEXT("String"), TEXT("UInt"), TEXT("Void") }), FLinearColor(0.95f, 0.50f, 0.32f), { TEXT("//") }, { TPair<FString, FString>(TEXT("/*"), TEXT("*/")) })));
		FMDHarborCodeLanguage Shader = MakeLanguage(TEXT("shader"), TEXT("Shader"), { TEXT("hlsl"), TEXT("glsl"), TEXT("shader"), TEXT("usf"), TEXT("ush") }, CLikeKeywords, MakeWordSet({ TEXT("bool"), TEXT("float"), TEXT("float2"), TEXT("float3"), TEXT("float4"), TEXT("half"), TEXT("int"), TEXT("mat2"), TEXT("mat3"), TEXT("mat4"), TEXT("sampler"), TEXT("sampler2D"), TEXT("Texture2D"), TEXT("uint"), TEXT("vec2"), TEXT("vec3"), TEXT("vec4"), TEXT("void") }), FLinearColor(0.55f, 0.86f, 0.92f), { TEXT("//") }, { TPair<FString, FString>(TEXT("/*"), TEXT("*/")) }, true);
		Shader.DisplayName = NSLOCTEXT("MDHarborCode", "Shader", "Shader");
		RegisterLanguage(MoveTemp(Shader));
		RegisterType(MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("markdown"), TEXT("Markdown"), { TEXT("md"), TEXT("markdown") }, MakeWordSet({ TEXT("TODO"), TEXT("NOTE"), TEXT("IMPORTANT"), TEXT("WARNING") }), TSet<FString>(), FLinearColor(0.72f, 0.76f, 0.82f), { TEXT("<!--") }, { TPair<FString, FString>(TEXT("<!--"), TEXT("-->")) })));
		FMDHarborCodeLanguage Diagram = MakeLanguage(MDHarborMermaid::Language, TEXT("Mermaid"),
			{ MDHarborMermaid::Alias }, MDHarborMermaid::Keywords(), {},
			FLinearColor(0.72f, 0.52f, 0.95f), { TEXT("%%") }, {});
		Diagram.DisplayName = NSLOCTEXT("MDHarborMermaid", "Language", "Mermaid");
		Diagram.bAutoDedent = false;
		RegisterLanguage(MoveTemp(Diagram));

		GenericLanguageType = MakeShared<FMDHarborLanguageCodeBlockType>(MakeLanguage(TEXT("language"), TEXT("Language"), { TEXT("language") }, CLikeKeywords, CLikeTypes, FLinearColor(0.50f, 0.60f, 0.72f), { TEXT("//"), TEXT("#") }, { TPair<FString, FString>(TEXT("/*"), TEXT("*/")) }, true, true));
	}
}
