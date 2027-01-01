/** @file Snapshot of the sheet, draft and document covered by a removal confirmation. */
#pragma once

#include "Storage/Drafts/MDHarborDraftRevision.h"
#include "Storage/MDHarborService.h"

/** Keep the exact versions presented to the user until the delete action finishes. */
struct FMDHarborSheetRemoval
{
	FString DocumentId;
	FString SheetId;
	FString Path;
	FString Manifest;
	FString Body;
	FMDHarborDraftRevision Draft;

	/** Read a valid published sheet and its draft, distinguishing an absent draft from an unreadable one. */
	bool Capture(const FMDHarborService& Service, const FString& SpecId, const FMDHarborSheet& Sheet)
	{
		DocumentId = SpecId;
		SheetId = Sheet.Id;
		Path = Sheet.Path;
		Draft = {};
		FMDHarborDraft Contents;
		if (!Service.LoadDraft(SpecId, Sheet.Id, Contents, &Draft) && !Service.MatchesDraft(SpecId, Sheet.Id, Draft))
		{
			return false;
		}
		return Service.ReadSpecSnapshot(SpecId, Manifest) && Service.LoadSheetText(SpecId, Sheet, Body);
	}

	/** A second editor can change the Markdown or draft without touching the document manifest. */
	bool Matches(const FMDHarborService& Service, const FString& SpecId, const FMDHarborSheet& Sheet) const
	{
		FString Current;
		return DocumentId.Equals(SpecId, ESearchCase::CaseSensitive) && SheetId.Equals(Sheet.Id, ESearchCase::CaseSensitive)
			&& Path.Equals(Sheet.Path, ESearchCase::CaseSensitive)
			&& Service.MatchesDraft(SpecId, Sheet.Id, Draft)
			&& Service.LoadSheetText(SpecId, Sheet, Current) && Current.Equals(Body, ESearchCase::CaseSensitive)
			&& Service.ReadSpecSnapshot(SpecId, Current) && Current.Equals(Manifest, ESearchCase::CaseSensitive);
	}
};
