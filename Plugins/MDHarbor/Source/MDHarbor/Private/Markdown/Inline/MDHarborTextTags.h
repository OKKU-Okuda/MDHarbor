/** @file Safe, portable HTML decorations shared by editing, rendering and aligned HTML blocks. */
#pragma once

#include "CoreMinimal.h"

namespace MDHarborInline
{
	/** Supported decorations have one canonical Markdown and HTML representation. */
	enum class ETextTag : uint8 { Underline, Highlight, Span };

	/** A validated change to an inherited inline appearance. */
	struct FTextTag
	{
		ETextTag Kind = ETextTag::Span; /**< Only allow-listed tag types can reach the writer. */
		int32 End = INDEX_NONE; /**< First source offset past the closing angle bracket. */
		int32 SizePercent = 0; /**< Zero inherits the enclosing size. */
		FString Hex; /**< Optional foreground color without arbitrary CSS. */
		bool bClosing = false; /**< Restore the previous appearance after this tag. */

		/** Accept only bounded percentages, without locale-specific formatting. */
		static int32 ReadSize(FStringView Value);
		/** Read a single complete safe tag and leave unsupported markup untouched. */
		static bool Read(const FString& Raw, FTextTag& Out);
		/** Emit a normalized tag, with CSS color in HTML exports and the legacy color attribute in Markdown. */
		FString Write(bool bHtml) const;
	};

	/** Recognize matching pairs once, ignoring tags inside code, literal escapes and Markdown links. */
	class FTextTags
	{
	public:
		/** Create an index of matching inline tags in the supplied source. */
		explicit FTextTags(const FString& Source);
		/** Look up an opening or closing tag by UTF-16 source offset. */
		const FTextTag* At(int32 Index) const { return Tags.Find(Index); }
	private:
		TMap<int32, FTextTag> Tags; /**< Paired tags only, never an unfinished literal. */
	};

	/** Stable style identifiers shared by toolbars, keyboard shortcuts, and editing commands. */
	namespace Format
	{
		inline constexpr TCHAR Underline[] = TEXT("<u>");
		inline constexpr TCHAR Highlight[] = TEXT("<mark>");
		inline constexpr TCHAR Clear[] = TEXT("clear-formatting");
		inline constexpr TCHAR SizePrefix[] = TEXT("size:");

		/** Form the typed size command using invariant digits. */
		inline FString Size(int32 Percent) { return FString::Printf(TEXT("size:%d%%"), Percent); }

		/** Parse only a supported percentage. Unknown commands cannot change the display size. */
		inline int32 ReadSize(const FString& Marker)
		{
			return Marker.StartsWith(SizePrefix, ESearchCase::CaseSensitive)
				? FTextTag::ReadSize(FStringView(Marker).RightChop(UE_ARRAY_COUNT(SizePrefix) - 1)) : 0;
		}
	}
}
