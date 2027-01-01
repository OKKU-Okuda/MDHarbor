/** @file Import client-supplied Markdown as a new document or an additional sheet. */
#include "Library/MDHarborLibraryToolset.h"

#include "Library/MDHarborLocalLinks.h"
#include "Library/MDHarborMcpLibrary.h"
#include "Misc/Base64.h"
#include "Misc/Paths.h"
#include "Storage/Transfer/MDHarborMarkdownInput.h"
#include "Storage/Transfer/MDHarborSheetImport.h"

namespace MDHarborMcpLibrary
{
	/** A preview must reject media that this transport cannot publish, before asking for any files. */
	static bool CanUpload(const FMDHarborService& Service, const TArray<FString>& Attachments)
	{
		if (Attachments.Num() > MDHarborMcp::MaxMediaCount)
		{
			return false;
		}
		TSet<FString> Names;
		for (const FString& Path : Attachments)
		{
			const FString Name = FPaths::GetCleanFilename(Path);
			const FString Extension = FPaths::GetExtension(Name).ToLower();
			if (Names.Contains(Name.ToLower()) || Name.Len() > 240 || !Service.IsValidDocumentName(Name)
				|| (Extension != TEXT("png") && Extension != TEXT("jpg") && Extension != TEXT("jpeg") && Extension != TEXT("webp")))
			{
				return false;
			}
			Names.Add(Name.ToLower());
		}
		return true;
	}

	/** Check the file signature as well as the suffix. Never execute or decode the submitted image here. */
	static bool HasImageHeader(const FString& Name, const TArray<uint8>& Data)
	{
		if (Data.Num() < 12)
		{
			return false;
		}
		const FString Suffix = FPaths::GetExtension(Name).ToLower();
		if (Suffix == TEXT("png"))
		{
			return FMemory::Memcmp(Data.GetData(), "\x89PNG\r\n\x1a\n", 8) == 0;
		}
		if (Suffix == TEXT("jpg") || Suffix == TEXT("jpeg"))
		{
			return Data[0] == 0xff && Data[1] == 0xd8 && Data[2] == 0xff;
		}
		return Suffix == TEXT("webp") && FMemory::Memcmp(Data.GetData(), "RIFF", 4) == 0
			&& FMemory::Memcmp(Data.GetData() + 8, "WEBP", 4) == 0;
	}

	/** Enforce a per-submission budget before allocating each decoded buffer. */
	static bool DecodeMedia(const FMDHarborService& Service, const TArray<FMDHarborUpload>& Uploads,
		TMap<FString, TArray<uint8>>& Out)
	{
		if (Uploads.Num() > MDHarborMcp::MaxMediaCount)
		{
			return false;
		}
		int32 Remaining = MDHarborMcp::MaxMediaBytes;
		TSet<FString> Names;
		for (const FMDHarborUpload& File : Uploads)
		{
			const FString Key = File.Name.ToLower();
			if (Names.Contains(Key) || !Service.IsValidDocumentName(File.Name) || File.Name.TrimStartAndEnd() != File.Name
				|| File.Name.StartsWith(TEXT(".")) || File.Name.Len() > 240
				|| File.Data.IsEmpty() || File.Data.Len() > ((Remaining + 2) / 3) * 4)
			{
				return false;
			}
			TArray<uint8> Bytes;
			if (!FBase64::Decode(File.Data, Bytes) || Bytes.Num() > Remaining || !HasImageHeader(File.Name, Bytes))
			{
				return false;
			}
			Remaining -= Bytes.Num();
			Names.Add(Key);
			Out.Add(File.Name, MoveTemp(Bytes));
		}
		return true;
	}

	/** Recheck the final text after extension hooks and attachment relocation, including its transport limit. */
	static bool CheckOutput(const FString& Markdown, FString& Error)
	{
		if (Markdown.Len() <= MDHarborMcp::MaxMarkdownLength)
		{
			return CheckLocalLinks(Markdown, Error);
		}
		Error = TEXT("The transformed Markdown exceeds the text limit.");
		return false;
	}

	/** Validate identifiers, limits and the submitted link syntax before decoding attachments. */
	static bool Prepare(const FMDHarborService& Service, const FMDHarborSubmission& Source,
		FMDHarborMarkdownInput& Input, FString& Error)
	{
		using namespace MDHarborMcp;
		Error = TEXT("Invalid title, library folder or Markdown size.");
		if (Source.Markdown.Len() > MaxMarkdownLength || Source.Title.Contains(TEXT("/"))
			|| !Service.IsValidDocumentName(Source.Title) || !ValidId(Service, Source.Title)
			|| (!Source.Folder.IsEmpty() && !ValidId(Service, Source.Folder)))
		{
			return false;
		}

		if (Source.bApply && (!ValidId(Service, Source.ExpectedId) || Source.Revision.IsEmpty()))
		{
			Error = TEXT("Preview first. Apply requires the reviewed expectedId and revision.");
			return false;
		}
		if (!Source.bApply && !Source.Media.IsEmpty())
		{
			Error = TEXT("Do not send attachments during preview.");
			return false;
		}
		if (!CheckLocalLinks(Source.Markdown, Error))
		{
			return false;
		}
		if (!DecodeMedia(Service, Source.Media, Input.Media))
		{
			Error = TEXT("Supply named PNG, JPEG or WebP attachments within the preview limits.");
			return false;
		}
		Input.Title = Source.Title;
		Input.Folder = Source.Folder;
		Input.Markdown = Source.Markdown;
		Input.CheckLinks = &CheckOutput;
		Input.ExpectedId = Source.ExpectedId;
		Input.ExpectedRevision = Source.Revision;
		Input.bPreview = !Source.bApply;
		return true;
	}

	/** Only notify an interactive library after a completed write. */
	static FString Finish(const FString& Session, const FString& DocumentId, const FString& Revision,
		bool bApply, const TSharedRef<FJsonObject>& Result)
	{
		if (bApply)
		{
			MDHarborMcp::NotifyPublished(Session, DocumentId);
		}
		Result->SetStringField(TEXT("revision"), Revision);
		Result->SetBoolField(TEXT("applied"), bApply);
		return MDHarborMcp::Encode(Result);
	}
}

/** Accept text and explicitly supplied bytes only. The server never opens a client-supplied source path. */
FString UMDHarborLibraryToolset::ImportMarkdown(const FString& Session, const FMDHarborSubmission& Submission)
{
	using namespace MDHarborMcp;
	const TSharedPtr<FMDHarborService> Service = Storage(Session);
	if (!Service)
	{
		return Fail(TEXT("Invalid library session."));
	}
	FMDHarborMarkdownInput Input;
	FString Message;
	if (!MDHarborMcpLibrary::Prepare(*Service, Submission, Input, Message))
	{
		return Fail(Message);
	}
	FMDHarborSpec Spec;
	FText Error;
	FString Revision;
	if (!Service->ImportMarkdown(MoveTemp(Input), Spec, Error, &Revision))
	{
		return Fail(Error.ToString());
	}
	if (!Submission.bApply && !MDHarborMcpLibrary::CanUpload(*Service, Spec.Attachments))
	{
		return Fail(TEXT("Use the editor file picker for videos, unsupported files, duplicate names or more than 32 attachments."));
	}
	const TSharedRef<FJsonObject> Result = MDHarborMcpLibrary::Document(*Service, Spec);
	return MDHarborMcpLibrary::Finish(Session, Spec.Id, Revision, Submission.bApply, Result);
}

/** Keep the published document in place. The reply describes only the additional sheet and its new media. */
FString UMDHarborLibraryToolset::ImportSheet(const FString& Session, const FString& DocumentId,
	const FMDHarborSubmission& Submission)
{
	using namespace MDHarborMcp;
	const TSharedPtr<FMDHarborService> Service = Storage(Session);
	FMDHarborSpec Spec;
	if (!Service || !Submission.Folder.IsEmpty() || !LoadDocument(*Service, DocumentId, Spec))
	{
		return Fail(TEXT("Select an existing document by ID and omit the folder."));
	}
	if (IsBusy(Session, Spec.Id) || Service->HasDraft(Spec.Id))
	{
		return Fail(TEXT("An edit or draft is active. No changes were made."));
	}

	FMDHarborMarkdownInput Input;
	FString Message;
	if (!MDHarborMcpLibrary::Prepare(*Service, Submission, Input, Message))
	{
		return Fail(Message);
	}
	FMDHarborSheetImport Plan;
	FText Error;
	if (!Service->ImportMarkdownSheet(Spec.Id, MoveTemp(Input), Submission.Revision, Plan, Error))
	{
		return Fail(Error.ToString());
	}
	if (!Submission.bApply && !MDHarborMcpLibrary::CanUpload(*Service, Plan.Attachments))
	{
		return Fail(TEXT("Unsupported, duplicate or excessive attachments. Preview fewer PNG, JPEG or WebP images."));
	}
	const TSharedRef<FJsonObject> Result = Success();
	Result->SetStringField(TEXT("documentId"), Spec.Id);
	Result->SetStringField(TEXT("sheetId"), Plan.Sheet.Id);
	Result->SetStringField(TEXT("title"), Plan.Sheet.Title);
	Result->SetArrayField(TEXT("attachments"), MDHarborMcpLibrary::Strings(Plan.Attachments));
	Result->SetNumberField(TEXT("ownerCount"), Plan.OwnerCount);
	return MDHarborMcpLibrary::Finish(Session, Spec.Id, Plan.Revision, Submission.bApply, Result);
}
