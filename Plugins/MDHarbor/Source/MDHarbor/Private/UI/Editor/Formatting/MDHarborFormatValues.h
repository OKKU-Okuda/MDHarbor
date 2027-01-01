/** @file MDHarborFormatValues.h
 * Read presentation values consistently in inline text, the toolbar and block commands.
 */
#pragma once

#include "Algo/AllOf.h"
#include "Markdown/Elements/MDHarborMarkdownElementHelpers.h"

namespace MDHarborMarkdownEditor
{
	using MDHarborMarkdownElements::NormalizeTextAlignment;

	/** Reject malformed hex values before converting them to a color swatch. */
	inline bool ParseEditorColorHex(const FString& HexText, FLinearColor& OutColor)
	{
		FString CleanHex = HexText.TrimStartAndEnd();
		CleanHex.RemoveFromStart(TEXT("#"));
		CleanHex.RemoveFromEnd(TEXT(";"));
		CleanHex.TrimStartAndEndInline();
		if (CleanHex.Len() != 6 || !Algo::AllOf(CleanHex, [](TCHAR Ch) { return FChar::IsHexDigit(Ch); }))
		{
			return false;
		}

		OutColor = FLinearColor(FColor::FromHex(CleanHex));
		return true;
	}
}
