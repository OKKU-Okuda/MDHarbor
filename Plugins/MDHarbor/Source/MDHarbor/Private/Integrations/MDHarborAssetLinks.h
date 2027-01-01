/** @file Parse and reconcile Markdown references to Unreal objects and reflected members. */
#pragma once

#include "CoreMinimal.h"

/** Half-open source spans and a one-based line number for a single link. */
struct FMDHarborAssetReference
{
	FString Path;
	FString Label;
	int32 Line = 0;
	int32 Start = 0;
	int32 End = 0;
	int32 PathStart = 0;
	int32 PathEnd = 0;
	// HTML puts the destination before the label. Keep both spans in their original source order.
	int32 LabelStart = 0;
	int32 LabelEnd = 0;
	/** Identify anchors by their source order without re-parsing the tag. */
	bool IsHtml() const { return PathStart < LabelStart; }
	/** Canonical destination including the member fragment when present. */
	FString Target;
};

/** A manual association or a jump to a matching line in a published sheet or draft. */
struct FMDHarborAssetHit
{
	FString Path;
	FString SpecId;
	FString Title;
	FString SheetId;
	FString SheetTitle;
	int32 Line = 0;
	bool bDraft = false;
	FString Label;
	/** Preserve which member was matched when the owner is referenced more than once. */
	FString Target;
	/** Original label offset used to disambiguate identical links after an external edit. */
	int32 LabelStart = INDEX_NONE;
};

/** Parse, locate and rename references without loading objects. */
struct MDHARBOR_API FMDHarborAssetLinks
{
	/** Reduce a portable destination to its validated owner path. */
	static FString Normalize(const FString& Target);
	/** Extract Unreal copy references, omitting prose and malformed names. */
	static TArray<FString> ParseCopiedReferences(const FString& Text);
	/** Derive an owner label without loading the referenced object. */
	static FString Name(const FString& Path);
	/** Serialize an owner or member with a human-readable label. */
	static FString Markdown(const FString& Path);
	/** Locate valid inline and HTML references outside literal code. */
	static TArray<FMDHarborAssetReference> Parse(const FString& Text);
	/** Resolve a search result after nearby edits have changed the offsets. */
	static TOptional<FMDHarborAssetReference> Locate(const FString& Text, const FMDHarborAssetHit& Hit);
	/** Rewrite only exact owner destinations and automatic labels. */
	static bool Rename(FString& Text, const FString& OldPath, const FString& NewPath);
};
