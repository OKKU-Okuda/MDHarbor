/** @file Explicit writes and navigation through the editor's own import and publish paths. */
#include "Library/MDHarborLibraryToolset.h"

#include "Extensions/MDHarborIds.h"
#include "Integrations/MDHarborModuleAccess.h"
#include "Library/MDHarborMcpLibrary.h"
#include "Library/MDHarborLocalLinks.h"
#include "Library/MDHarborRangePatch.h"
#include "Modules/ModuleManager.h"
#include "Storage/Revision/MDHarborTextPatch.h"

namespace MDHarborMcpLibrary
{
	/** Existing broken targets may survive a prose correction, but new broken targets block automated publication. */
	static TArray<FMDHarborLinkIssue> NewIssues(const FMDHarborService& Service, const FSheetSnapshot& Sheet, const FString& Markdown)
	{
		TArray<FMDHarborLinkIssue> Issues;
		Service.ValidateSheetLinks(Sheet.Spec.Id, Sheet.Sheet, Markdown, Issues);
		if (Issues.IsEmpty())
		{
			return {};
		}
		TArray<FMDHarborLinkIssue> Existing;
		Service.ValidateSheetLinks(Sheet.Spec.Id, Sheet.Sheet, Sheet.Text, Existing);
		TMap<FString, int32> Allowance;
		for (const FMDHarborLinkIssue& Item : Existing)
		{
			++Allowance.FindOrAdd(Item.Target);
		}
		Issues.RemoveAll([&Allowance](const FMDHarborLinkIssue& Item)
		{
			int32* Count = Allowance.Find(Item.Target);
			if (!Count || *Count <= 0)
			{
				return false;
			}
			--*Count;
			return true;
		});
		return Issues;
	}

	/** One optimistic edit, with identical conflict checks and publication rules for all replacement formats. */
	struct FSheetEdit
	{
		const FString& Session;
		TSharedPtr<FMDHarborService> Service;
		FSheetSnapshot Snapshot;
		TSharedRef<FJsonObject> Result = MDHarborMcp::Success();

		/** Capture the scope for this call only. Unknown tokens never select the project. */
		explicit FSheetEdit(const FString& InSession) : Session(InSession), Service(MDHarborMcp::Storage(InSession)) {}

		/** Require the published revision and a clean document before interpreting any proposed edits. */
		bool Read(const FString& DocumentId, const FString& SheetId, const FString& Revision, FString& Error, int32 MaxLength = MAX_int32)
		{
			if (!Service || !Snapshot.Read(*Service, DocumentId, SheetId, MaxLength))
			{
				Error = TEXT("Invalid library session, sheet or Markdown size.");
			}
			else if (!Snapshot.Revision.Equals(Revision, ESearchCase::CaseSensitive))
			{
				Error = TEXT("Stale revision. Read the complete sheet again.");
			}
			else if (MDHarborMcp::IsBusy(Session, DocumentId) || Service->HasDraft(DocumentId))
			{
				Error = TEXT("An edit or draft is active. No changes were made.");
			}
			else
			{
				return true;
			}
			return false;
		}

		/** Validate the proposed sheet in full and publish only on explicit apply. */
		FString Submit(const FString& Markdown, bool bApply);
	};

	/** Check links and commit one coherent body through the same service transaction as the editor. */
	FString FSheetEdit::Submit(const FString& Markdown, bool bApply)
	{
		using namespace MDHarborMcp;
		FString LinkError;
		if (!CheckLocalLinks(Snapshot.Text, LinkError) || !CheckLocalLinks(Markdown, LinkError))
		{
			return Fail(LinkError);
		}
		const TArray<FMDHarborLinkIssue> Problems = NewIssues(*Service, Snapshot, Markdown);
		if (!Problems.IsEmpty())
		{
			const TSharedRef<FJsonObject> Problem = Issue(Problems[0]);
			Problem->SetBoolField(TEXT("ok"), false);
			Problem->SetStringField(TEXT("error"), TEXT("Resolve the new broken links before publishing."));
			Problem->SetNumberField(TEXT("newIssueCount"), Problems.Num());
			return Encode(Problem);
		}

		const bool bChanged = !Markdown.Equals(Snapshot.Text, ESearchCase::CaseSensitive);
		Result->SetBoolField(TEXT("changed"), bChanged);
		Result->SetBoolField(TEXT("applied"), bApply && bChanged);
		Result->SetNumberField(TEXT("beforeLength"), Snapshot.Text.Len());
		Result->SetNumberField(TEXT("afterLength"), Markdown.Len());
		if (bApply && bChanged)
		{
			// Never create a persistent draft just to publish an external edit.
			FMDHarborDraft Edit;
			Edit.SpecId = Snapshot.Spec.Id;
			Edit.SheetId = Snapshot.Sheet.Id;
			Edit.BaseText = MoveTemp(Snapshot.Text);
			Edit.DraftText = Markdown;
			FString Saved;
			FText Error;
			if (!Service->ApplyDraft(Snapshot.Spec, Snapshot.Sheet, Edit, Snapshot.Manifest, Saved, Error, true))
			{
				return Fail(Error.ToString());
			}
			if (!Error.IsEmpty())
			{
				Result->SetStringField(TEXT("warning"), Error.ToString());
			}
			NotifyPublished(Session, Snapshot.Spec.Id);
		}
		return Encode(Result);
	}
}

/** Submit a complete replacement without creating a draft in the user's editor. */
FString UMDHarborLibraryToolset::UpdateSheet(const FString& Session, const FString& DocumentId, const FString& SheetId,
	const FString& Revision, const FString& Markdown, bool bApply)
{
	using namespace MDHarborMcp;
	if (Markdown.Len() > MaxMarkdownLength || !MDHarborTextPatch::IsValidText(Markdown))
	{
		return Fail(TEXT("Supply complete Unicode text within the Markdown size limit."));
	}
	MDHarborMcpLibrary::FSheetEdit Edit(Session);
	FString Error;
	if (!Edit.Read(DocumentId, SheetId, Revision, Error))
	{
		return Fail(Error);
	}
	return Edit.Submit(Markdown, bApply);
}

/** Require an exact, unique anchor for a narrow edit to one published sheet. */
FString UMDHarborLibraryToolset::PatchSheet(const FString& Session, const FString& DocumentId, const FString& SheetId,
	const FString& Revision, const FString& Before, const FString& After, bool bApply)
{
	using namespace MDHarborMcp;
	using MDHarborTextPatch::EResult;
	MDHarborMcpLibrary::FSheetEdit Edit(Session);
	FString Error;
	if (!Edit.Read(DocumentId, SheetId, Revision, Error))
	{
		return Fail(Error);
	}
	MDHarborTextPatch::FChange Change;
	switch (MDHarborTextPatch::Prepare(Edit.Snapshot.Text, Before, After, MaxMarkdownLength, Change))
	{
	case EResult::Missing: return Fail(TEXT("No exact match for Before. Read the current sheet and include the exact text."));
	case EResult::Ambiguous: return Fail(TEXT("Before matches more than once. Include additional context."));
	case EResult::InvalidText: return Fail(TEXT("Before must be nonempty. Supply complete Unicode text."));
	case EResult::TooLarge: return Fail(TEXT("The edit exceeds the Markdown size limit."));
	case EResult::Ready: break;
	}
	Edit.Result->SetNumberField(TEXT("offset"), Change.Offset);
	Edit.Result->SetNumberField(TEXT("line"), Change.Line);
	return Edit.Submit(Change.Text, bApply);
}

/** Resolve all edits on the original revision and call the publisher once, after the complete batch is valid. */
FString UMDHarborLibraryToolset::PatchRanges(const FString& Session, const FString& DocumentId, const FString& SheetId,
	const FMDHarborRangePatch& Patch)
{
	using namespace MDHarborMcp;
	if (Patch.Edits.IsEmpty() || Patch.Edits.Num() > 32 || Patch.Revision.IsEmpty()
		|| (Patch.bApply && Patch.PreviewId.IsEmpty()))
	{
		return Fail(TEXT("Supply 1 to 32 edits, the complete sheet revision and a previewId for apply."));
	}
	MDHarborMcpLibrary::FSheetEdit Edit(Session);
	FString Error;
	if (!Edit.Read(DocumentId, SheetId, Patch.Revision, Error, MaxMarkdownLength))
	{
		return Fail(Error);
	}
	FString Replacement;
	const FString Failure = MDHarborMcpLibrary::PrepareRanges(Session, Edit.Snapshot.Text, Patch, Replacement, Edit.Result);
	if (!Failure.IsEmpty())
	{
		return Failure;
	}
	return Edit.Submit(Replacement, Patch.bApply);
}

/** Navigation is opt-in even after a successful import. */
FString UMDHarborLibraryToolset::OpenDocument(const FString& Session, const FString& DocumentId)
{
	return OpenSheet(Session, DocumentId, FString());
}

/** The host confirms that the requested page loaded successfully without entering edit mode. */
FString UMDHarborLibraryToolset::OpenSheet(const FString& Session, const FString& DocumentId, const FString& SheetId)
{
	using namespace MDHarborMcp;
	if (!Session.Equals(TEXT("project"), ESearchCase::CaseSensitive))
	{
		return Fail(TEXT("Only the project session has an interactive library."));
	}
	const TSharedPtr<FMDHarborService> Service = Storage(Session);
	FMDHarborSpec Spec;
	if (!Service || !LoadDocument(*Service, DocumentId, Spec))
	{
		return Fail(TEXT("Unknown document ID."));
	}
	if (!SheetId.IsEmpty() && !FMDHarborService::ResolveSheetReference(Spec, SheetId, false))
	{
		return Fail(TEXT("Unknown sheet ID."));
	}
	IMDHarborModule* Module = FModuleManager::GetModulePtr<IMDHarborModule>(MDHarbor::ModuleName);
	if (!Module || !Module->OpenDocument(Spec.Id, SheetId))
	{
		return Fail(TEXT("The library is unavailable or an edit is active."));
	}
	const TSharedRef<FJsonObject> Result = Success();
	Result->SetStringField(TEXT("documentId"), Spec.Id);
	Result->SetStringField(TEXT("sheetId"), SheetId.IsEmpty() ? Spec.Sheets[0].Id : SheetId);
	return Encode(Result);
}
