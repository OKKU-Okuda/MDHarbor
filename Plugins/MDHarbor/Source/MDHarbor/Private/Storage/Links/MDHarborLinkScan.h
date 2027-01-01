/** @file Link scanning shared by live validation and implementation coverage. */
#pragma once

#include "CoreMinimal.h"

namespace MDHarborLinkScan
{
	/** Remove link delimiters while preserving URL escapes until after the query and fragment have been split. */
	FString CleanMarkdownTarget(FString Target);

	/** Strip URL qualifiers only when mapping a local link to a file. */
	FString StripTargetFragmentAndQuery(FString Target);

	/** Decode UTF-8 path escapes exactly once. Reject invalid bytes, encoded traversal and hidden separators. */
	MDHARBOR_API bool DecodeLocalPath(FString& Path);

	/** Return whether the destination is an external URL or a document-local anchor. */
	bool IsExternalTarget(const FString& Target);

	/** Check every component of an absolute path below the given root before probing a local file. */
	bool ContainsSymlink(FString Root, const FString& Candidate);

	/** Resolve a local path for validation or preview, without testing whether the result exists. */
	FString ResolveLocalPath(const FString& Root, const FString& BaseDir, const FString& Target, bool bPreview);

	/** Visit the label, canonical destination and one-based source line of each active link. */
	void Visit(const FString& Text, TFunctionRef<void(const FString&, const FString&, int32)> Visitor);
}
