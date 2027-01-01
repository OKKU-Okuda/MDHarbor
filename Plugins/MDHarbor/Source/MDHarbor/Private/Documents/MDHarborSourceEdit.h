/** @file Range edits on LF-normalized Markdown without a Slate input dependency. */
#pragma once

#include "CoreMinimal.h"

/** Track code fences. A closer needs the same character and at least the opening width. */
struct MDHARBOR_API FMDHarborFenceState
{
	TCHAR Marker = 0;
	int32 Width = 0;
	/** Return whether the next line belongs to fenced source. */
	bool IsInside() const { return Width != 0; }
	/** Consume one line and report whether it opened or closed a fence. */
	bool Consume(FStringView Line);
};

/** Modify a half-open text selection and retain its new bounds for the next operation. */
struct MDHARBOR_API FMDHarborSourceEdit
{
	FString Text;
	int32 Start = 0;
	int32 End = 0;

	/** Replace the selection and select the inserted text. */
	void Replace(const FString& Value);
	/** Wrap or unwrap inline formatting around the selection. */
	void ToggleMarker(const FString& Marker);
	/** Toggle the requested heading, quote or list marker on whole lines. */
	void ToggleLinePrefix(const FString& Prefix);
	/** Surround the selected source with a sufficiently long code fence. */
	void InsertFence();
	/** Continue a list, quote or indentation when Enter has a structural meaning. */
	bool ContinueLine();
	/** Move list branches or adjust indentation on ordinary source lines. */
	bool Indent(bool bOutdent);

	/** Collect non-overlapping source offsets before any replacements can change the query. */
	static TArray<int32> Find(const FString& Text, const FString& Query, ESearchCase::Type Case);
	/** Replace all original matches and select the first replacement. */
	int32 ReplaceAll(const FString& Query, const FString& Value, ESearchCase::Type Case);

private:
	/** Edit touched lines, excluding a final line selected only at column zero. */
	void TransformLines(TFunctionRef<void(TArray<FString>&)> Transform);
};
