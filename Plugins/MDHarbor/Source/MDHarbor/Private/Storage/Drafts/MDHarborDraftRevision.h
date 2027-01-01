/** @file Short-lived optimistic concurrency tokens for independent document editors. */
#pragma once

#include "CoreMinimal.h"
#include "Hash/Blake3.h"

/** Remember the decoded JSON itself, including unrecognized fields, without retaining another text copy. */
struct FMDHarborDraftRevision
{
	/** The default revision expects the draft to remain absent. */
	bool Exists() const { return Fingerprint.IsSet(); }

	/** Compare two session tokens without rereading their draft files. */
	bool operator==(const FMDHarborDraftRevision& Other) const { return Fingerprint == Other.Fingerprint; }

	/** Record the exact input that was decoded or written, independent of timestamp resolution. */
	void Capture(const FString& Source)
	{
		Fingerprint = Digest(Source);
	}

	/** A newly created draft must never be treated as a match for an absent one. */
	bool Matches(const FString& Source) const
	{
		return Fingerprint && Fingerprint.GetValue() == Digest(Source);
	}

private:
	/** This in-memory token never crosses a process or platform boundary. */
	static FBlake3Hash Digest(const FString& Source)
	{
		return FBlake3::HashBuffer(*Source, static_cast<uint64>(Source.Len()) * sizeof(TCHAR));
	}

	TOptional<FBlake3Hash> Fingerprint;
};
