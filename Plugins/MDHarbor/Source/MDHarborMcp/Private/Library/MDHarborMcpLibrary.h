/** @file Project-safe Markdown snapshots, reply formatting and optimistic editing. */
#pragma once

#include "Storage/MDHarborService.h"
#include "Toolset/MDHarborMcpContext.h"

namespace MDHarborMcpLibrary
{
	/** Metadata and text from a single published revision, never a user's private working copy. */
	struct FSheetSnapshot
	{
		FMDHarborSpec Spec;
		FMDHarborSheet Sheet;
		FString Manifest;
		FString Text;
		FString Revision;

		/** Recheck the manifest after loading the sheet. A bounded read limits both file sizes and sibling checks. */
		bool Read(const FMDHarborService& Service, const FString& DocumentId, const FString& SheetId,
			int32 MaxLength = MAX_int32);
	};

	/** Convert controlled library names to a JSON list, preserving the published order. */
	TArray<TSharedPtr<FJsonValue>> Strings(const TArray<FString>& Values);

	/** Expose navigation and draft status without workstation or author fields. */
	TSharedRef<FJsonObject> Summary(const FMDHarborSpecSummary& Spec);

	/** Include ordered sheet identities and attachment names in a library response. */
	TSharedRef<FJsonObject> Document(const FMDHarborService& Service, const FMDHarborSpec& Spec);

	/** Slice large results on UTF-16 boundaries, returning -1 when the client has the last page. */
	bool TextPage(const FString& Text, int32 Offset, int32 Limit, const TSharedRef<FJsonObject>& Result);

	/** Represent a diagnostic using the original line number and the link target. */
	TSharedRef<FJsonObject> Issue(const FMDHarborLinkIssue& Problem);
}
