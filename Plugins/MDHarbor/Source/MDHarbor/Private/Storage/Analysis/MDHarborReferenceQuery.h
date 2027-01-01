/** @file Compiled owner and member filters for searching one or more documents. */
#pragma once

#include "CoreMinimal.h"
#include "Integrations/References/MDHarborReference.h"

struct FMDHarborEditingSheet;

/** Match by owner or exact member. A malformed nonempty selection never becomes a wildcard. */
struct FMDHarborReferenceQuery
{
	/** Normalize the selection once for an entire library walk. Only an explicit document may request all links. */
	explicit FMDHarborReferenceQuery(const TArray<FString>& Targets, bool bDocumentScoped)
		: bAll(Targets.IsEmpty() && bDocumentScoped)
	{
		for (const FString& Target : Targets)
		{
			const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Target);
			if (!Reference)
			{
				continue;
			}
			if (Reference->Kind == EMDHarborReferenceKind::Object)
			{
				Owners.Add(Reference->Path.ToLower());
			}
			else
			{
				Members.Add(Reference->Target().ToLower());
			}
		}
	}

	/** Check whether the selection can match anything before reading sheet bodies. */
	bool IsValid() const { return bAll || !Owners.IsEmpty() || !Members.IsEmpty(); }

	/** Accept a normalized owner key, including a document's manual association. */
	bool IncludesOwner(const FString& Owner) const { return bAll || Owners.Contains(Owner); }

	/** Accept a normalized member key or a matching whole owner. */
	bool IncludesLink(const FString& Owner, const FString& Target) const
	{
		return IncludesOwner(Owner) || Members.Contains(Target);
	}

	/** Optional live text supplied by the visible editor. Never populated by MCP. */
	const FMDHarborEditingSheet* Editing = nullptr;

	/** Include local drafts only when explicitly requested. */
	bool bIncludeDrafts = false;

	/** A sheet-local interactive search displays the visible buffer in place of its published copy. */
	bool bPreferLive = false;

private:
	bool bAll = false;
	TSet<FString> Owners;
	TSet<FString> Members;
};
