/** @file Normalize document metadata, text slices and revision checks for the library toolset. */
#include "Library/MDHarborMcpLibrary.h"

#include "HAL/FileManager.h"
#include "Storage/Revision/MDHarborFingerprint.h"

namespace MDHarborMcpLibrary
{
	/** Include the scope identifiers in the revision so two identical sheets are not interchangeable. */
	bool FSheetSnapshot::Read(const FMDHarborService& Service, const FString& DocumentId, const FString& SheetId, int32 MaxLength)
	{
		// Validate the path before reading any file, then bracket the entire deserialization with byte comparisons.
		if (!MDHarborMcp::ValidId(Service, DocumentId))
		{
			return false;
		}
		const FString Root = Service.GetRootDir() / DocumentId;
		const FString Metadata = Root / TEXT("spec.json");
		IFileManager& Files = IFileManager::Get();
		const bool bBounded = MaxLength != MAX_int32;
		if (Files.IsSymlink(*Metadata) || (bBounded && Files.FileSize(*Metadata) > 512 * 1024)
			|| !Service.ReadSpecSnapshot(DocumentId, Manifest)
			|| !MDHarborMcp::LoadDocument(Service, DocumentId, Spec, bBounded ? 128 : MAX_int32))
		{
			return false;
		}
		const FMDHarborSheet* Selected = Spec.Sheets.FindByPredicate([&SheetId](const FMDHarborSheet& Entry)
		{
			return Entry.Id.Equals(SheetId, ESearchCase::CaseSensitive);
		});
		// Allow three UTF-8 bytes per UTF-16 unit and an optional BOM. Recheck the decoded size as well.
		if (!Selected || (bBounded && Files.FileSize(*(Root / Selected->Path)) > int64(MaxLength) * 3 + 3)
			|| !Service.LoadSheetText(Spec.Id, *Selected, Text) || Text.Len() > MaxLength)
		{
			return false;
		}
		Sheet = *Selected;
		FString Latest;
		if (!Service.ReadSpecSnapshot(Spec.Id, Latest) || !Latest.Equals(Manifest, ESearchCase::CaseSensitive))
		{
			return false;
		}
		Revision = MDHarborRevision::Sheet(Spec.Id, Sheet.Id, Manifest, Text);
		return true;
	}

	/** Keep string-valued properties as real arrays in every client. */
	TArray<TSharedPtr<FJsonValue>> Strings(const TArray<FString>& Values)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		Out.Reserve(Values.Num());
		for (const FString& Name : Values)
		{
			Out.Add(MakeShared<FJsonValueString>(Name));
		}
		return Out;
	}

	/** Summaries intentionally exclude ownership, revision authors, absolute paths and source control details. */
	TSharedRef<FJsonObject> Summary(const FMDHarborSpecSummary& Spec)
	{
		const TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
		Result->SetStringField(TEXT("documentId"), Spec.Id);
		Result->SetStringField(TEXT("title"), Spec.Title);
		Result->SetStringField(TEXT("folder"), Spec.FolderPath);
		Result->SetStringField(TEXT("status"), Spec.Status);
		Result->SetStringField(TEXT("updated"), Spec.UpdatedAt);
		Result->SetArrayField(TEXT("tags"), Strings(Spec.Tags));
		Result->SetNumberField(TEXT("sheetCount"), Spec.SheetCount);
		Result->SetNumberField(TEXT("ownerCount"), Spec.AssetCount);
		Result->SetBoolField(TEXT("hasDraft"), Spec.bHasDraft);
		return Result;
	}

	/** Only return logical identifiers needed for a subsequent call. */
	TSharedRef<FJsonObject> Document(const FMDHarborService& Service, const FMDHarborSpec& Spec)
	{
		const TSharedRef<FJsonObject> Result = Summary(Spec);
		Result->SetBoolField(TEXT("ok"), true);
		TArray<TSharedPtr<FJsonValue>> Sheets;
		for (const FMDHarborSheet& Sheet : Spec.Sheets)
		{
			const TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
			Row->SetStringField(TEXT("sheetId"), Sheet.Id);
			Row->SetStringField(TEXT("title"), Sheet.Title);
			Row->SetBoolField(TEXT("hasDraft"), Service.HasDraft(Spec.Id, Sheet.Id));
			Sheets.Add(MakeShared<FJsonValueObject>(Row));
		}
		Result->SetArrayField(TEXT("sheets"), MoveTemp(Sheets));
		Result->SetArrayField(TEXT("attachments"), Strings(Spec.Attachments));
		return Result;
	}

	/** Return offsets in source code units so the next request can resume without text loss. */
	bool TextPage(const FString& Text, int32 Offset, int32 Limit, const TSharedRef<FJsonObject>& Result)
	{
		if (Offset < 0 || Offset > Text.Len() || Limit < 1 || Limit > MDHarborMcp::MaxMarkdownLength
			|| MDHarborMcp::InsideCharacter(Text, Offset))
		{
			return false;
		}
		int32 End = Offset + FMath::Min(Limit, Text.Len() - Offset);
		if (MDHarborMcp::InsideCharacter(Text, End))
		{
			--End;
		}
		if (End == Offset && Offset != Text.Len())
		{
			return false;
		}
		Result->SetStringField(TEXT("markdown"), Text.Mid(Offset, End - Offset));
		Result->SetNumberField(TEXT("length"), Text.Len());
		Result->SetNumberField(TEXT("nextOffset"), End < Text.Len() ? End : INDEX_NONE);
		Result->SetBoolField(TEXT("complete"), Offset == 0 && End == Text.Len());
		return true;
	}

	/** Keep diagnostics aligned with the source sheet, including named member fragments. */
	TSharedRef<FJsonObject> Issue(const FMDHarborLinkIssue& Problem)
	{
		const TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("sheetId"), Problem.SheetId);
		Row->SetNumberField(TEXT("line"), Problem.LineNumber);
		Row->SetStringField(TEXT("target"), Problem.Target);
		Row->SetStringField(TEXT("label"), Problem.Label);
		Row->SetStringField(TEXT("reason"), Problem.Reason);
		return Row;
	}
}
