/** @file Share blockquote marker handling between Markdown parsing and source navigation. */
#pragma once

#include "Containers/StringView.h"

namespace MDHarborQuote
{
	/** Borrow the text after one quote marker and at most one separating space. */
	inline FStringView Content(FStringView Line)
	{
		FStringView Text = Line.TrimStart();
		if (!Text.StartsWith(TEXT('>')))
		{
			return Line;
		}
		Text.RightChopInline(1);
		return Text.StartsWith(TEXT(' ')) ? Text.RightChop(1) : Text;
	}
}
