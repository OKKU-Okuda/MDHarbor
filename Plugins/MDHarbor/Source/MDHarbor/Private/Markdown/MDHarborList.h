/** @file List structure shared by Markdown, source editing and Slate widgets. */
#pragma once

#include "Markdown/MDHarborMarkdown.h"

namespace MDHarborList
{
	using FBlock = FMDHarborMarkdownBlock;
	using EType = EMDHarborMarkdownBlockType;
	using FItem = FMDHarborListItem;

	/** Source positions in a list item. Columns include tab stops, offsets count characters. */
	struct FMarker
	{
		EType Type = EType::BulletList;
		int32 Columns = 0;
		int32 Marker = 0;
		int32 Body = 0;
		int32 Number = 1;
		int32 Check = INDEX_NONE;
	};

	/** One pass per list determines both the visible labels and Markdown indentation. */
	struct FRow
	{
		int32 Columns = 0;
		int32 Number = 1;
		bool bStartsGroup = false; /**< Only this row's literal number determines the sequence on reload. */
	};

	/** Accept common bullet markers and up to nine decimal digits, including empty items. */
	MDHARBOR_API bool ReadMarker(FStringView Line, FMarker& Out);

	/** Write a valid Markdown marker even when a displayed ordinal exceeds nine digits. */
	FString NumberText(int32 Number);

	/** Alternate numbers and spreadsheet-style letters in the visual editor only. */
	MDHARBOR_API FString DisplayNumber(int32 Number, int32 Depth);

	/** Consume consecutive items, including nested groups of a different kind. */
	bool Read(const TArray<FString>& Lines, int32& Index, FBlock& Out);

	/** Keep original item delimiters and spacing when only the text or hierarchy changes. */
	bool Patch(const FBlock& Block, TArrayView<const int32> Starts, TArrayView<const int32> Ends, FString& Out);

	/** Resolve implicit flat items created by insertion commands. */
	FItem Item(const FBlock& List, int32 Index);
	/** Append one complete row, lazily allocating check states for mixed lists. */
	void Append(FBlock& List, FString Text, FItem Marker, bool bChecked);
	/** Compute sibling numbers independently for every parent. */
	TArray<FRow> Layout(const FBlock& List);
	/** Generate canonical Markdown, for example after adding a row. */
	FString Compose(const FBlock& List);
	/** Generate a single line of nested HTML when alignment requires HTML output. */
	FString ComposeAligned(const FBlock& List);
	/** Return the first index after a row and all of its descendants. */
	int32 SubtreeEnd(const FBlock& List, int32 Index);
	/** Adjust an inclusive row range and its descendants without creating orphan nodes. */
	bool ChangeIndent(FBlock& List, int32 First, int32 Last, bool bOutdent);
	/** Change just the selected markers, retaining their parents, children and text. */
	void SetType(FBlock& List, int32 First, int32 Last, EType Type);
	/** Insert an empty sibling without moving checks or child rows onto the new item. */
	void InsertSibling(FBlock& List, int32 Source, int32 At);
	/** Remove a half-open range, promoting any surviving children of removed parents. */
	void Remove(FBlock& List, int32 First, int32 End, bool bKeepFirstNumber);
	/** Copy a half-open range, rebasing the first surviving row to the root. */
	FBlock Slice(const FBlock& List, int32 First, int32 End);
	/** Toggle only actual checkboxes, including tasks below non-task parents. */
	void ToggleChecks(FBlock& List);
}
