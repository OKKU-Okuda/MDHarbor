/** @file Row and text position helpers shared by keyboard and pointer selection. */
#pragma once

#include "Markdown/MDHarborMarkdown.h"
#include "UI/Controls/SMDHarborTextBox.h"

namespace MDHarborTextRange
{
	using EBlock = EMDHarborMarkdownBlockType;

	/** Recognize one editable field outside a list. */
	inline bool IsParagraph(const FMDHarborMarkdownBlock& Block)
	{
		return Block.Type == EBlock::Paragraph || Block.Type == EBlock::Heading;
	}

	/** Convert a local Slate text position to the corresponding plain text offset. */
	inline int32 Offset(const FString& Text, const FTextLocation& Point)
	{
		return MDHarborMarkdownEditor::TextLocationToOffset(Text, Point.GetLineIndex(), Point.GetOffset());
	}
}
