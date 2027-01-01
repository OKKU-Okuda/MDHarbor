/** @file Last-fetched upstream comparisons for one Markdown file at a time. */
#pragma once

#include "Storage/Loading/MDHarborReadQueue.h"
#include "Storage/MDHarborTypes.h"

/** Git's UE provider does not distinguish a clean working tree from a branch that needs updates. */
class MDHARBOR_API FMDHarborGitComparison final
{
public:
	/** A missing tracking branch or an unsupported client must never count as a successful comparison. */
	enum class EResult : uint8
	{
		Unknown,
		NoIncoming,
		Incoming
	};

	/** Compare committed versions of exactly one literal path, without reading uncommitted edits. */
	static EResult Compare(FString Repository, FString File, TFunctionRef<int32(const FString&)> Run);

	/** Schedule a bounded local check without capturing the active editor or its provider. */
	void Begin(const FString& Repository, const FString& File);

	/** Consume the result, if available, without waiting on the game thread. */
	bool Poll(EResult& Result) { return Pending.Poll(Result); }

	/** Forget any previous result on failure, provider changes or a new request. */
	void Remember(const FString& File, EResult Result);

	/** Merge explicit checks with fresh provider metadata for the currently visible document. */
	void Apply(const FString& Root, const FMDHarborSpec& Spec, FMDHarborRevisionState& Document,
		TMap<FString, FMDHarborRevisionState>& Sheets) const;

private:
	TMDHarborReadQueue<EResult> Pending;
	TMap<FString, EResult> Checked;
};
