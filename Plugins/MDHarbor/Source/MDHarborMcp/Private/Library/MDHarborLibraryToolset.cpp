/** @file Read-only navigation, source search, diagnostics and export for the selected MDHarbor library. */
#include "Library/MDHarborLibraryToolset.h"

#include "Extensions/MDHarborExtensions.h"
#include "Library/MDHarborMcpLibrary.h"
#include "Library/MDHarborLocalLinks.h"
#include "Misc/App.h"

/** Return stable identifiers and limits so clients can check the intended project before sending content. */
FString UMDHarborLibraryToolset::DescribeLibrary(const FString& Session)
{
	using namespace MDHarborMcp;
	const TSharedPtr<FMDHarborService> Service = Storage(Session);
	if (!Service)
	{
		return Fail(TEXT("Use the project session or a live verification token."));
	}
	const TSharedRef<FJsonObject> Result = Success();
	Result->SetStringField(TEXT("project"), FApp::GetProjectName());
	Result->SetStringField(TEXT("scope"), Session == TEXT("project") ? TEXT("project") : TEXT("verification"));
	Result->SetNumberField(TEXT("maxMarkdownLength"), MaxMarkdownLength);
	Result->SetNumberField(TEXT("maxMediaBytes"), MaxMediaBytes);
	Result->SetNumberField(TEXT("maxMediaCount"), MaxMediaCount);
	// Discovery reports registration and preference independently. Do not probe the disk or load optional DLLs.
	TArray<TSharedPtr<FJsonValue>> Providers;
	for (const FMDHarborExtensionInfo& Item : FMDHarborExtensions::List())
	{
		const TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("id"), Item.Id.ToString());
		Row->SetBoolField(TEXT("registered"), Item.bRegistered);
		Row->SetBoolField(TEXT("enabled"), Item.bEnabled);
		Row->SetArrayField(TEXT("languages"), MDHarborMcpLibrary::Strings(Item.Languages));
		Providers.Add(MakeShared<FJsonValueObject>(Row));
	}
	Result->SetArrayField(TEXT("extensions"), MoveTemp(Providers));
	Result->SetStringField(TEXT("commands"), TEXT("ListEditorCommands accepts document, inline or cell and an optional slash in the query."));
	Result->SetStringField(TEXT("offsets"), TEXT("UTF-16 code units for text. Zero-based indexes for lists. -1 ends pagination."));
	Result->SetStringField(TEXT("import"), TEXT("Submit Title, Folder and Markdown. Review documentId and attachments. Apply with ExpectedId, Revision and bApply=true."));
	Result->SetStringField(TEXT("patch"), TEXT("Use PatchSheet with a complete ReadSheet revision, a unique literal Before and its replacement After. Review offset and line before applying."));
	Result->SetStringField(TEXT("ranges"), TEXT("Use PatchRanges for 1 to 32 sorted edits with original offsets and exact text. Repeat with the reviewed previewId and bApply."));
	Result->SetStringField(TEXT("structure"), TEXT("Use Structure.Outline with source {session, documentId, sheetId} for up to 65536 units. Reuse sourceId to detect changed text."));
	Result->SetStringField(TEXT("append"), TEXT("Use ImportSheet with documentId and a title. Apply with its sheetId as ExpectedId and its Revision."));
	return Encode(Result);
}

/** Resolve only known surfaces and copy display metadata. Query text never becomes an interned Unreal name. */
FString UMDHarborLibraryToolset::ListEditorCommands(const FString& Session, const FString& Surface,
	const FString& Query, int32 Offset, int32 Limit)
{
	using namespace MDHarborMcp;
	if (!Storage(Session) || !IsPage(Offset, Limit) || Query.Len() > 512)
	{
		return Fail(TEXT("Invalid library session, page or command query."));
	}
	const FString Target = Surface.TrimStartAndEnd();
	if (Target != TEXT("document") && Target != TEXT("inline") && Target != TEXT("cell"))
	{
		return Fail(TEXT("Use document, inline or cell as the command surface."));
	}
	TArray<FMDHarborCommandInfo> Commands;
	if (!FMDHarborExtensions::ListCommands(FName(*Target), Query, Commands))
	{
		return Fail(TEXT("The command catalog is currently unavailable."));
	}

	return Page(Commands, Offset, Limit, [](const FMDHarborCommandInfo& Item)
	{
		const TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("command"), Item.Command);
		Row->SetStringField(TEXT("owner"), Item.Owner.ToString());
		Row->SetStringField(TEXT("label"), Item.Label.ToString());
		Row->SetStringField(TEXT("description"), Item.Description.ToString());
		Row->SetArrayField(TEXT("aliases"), MDHarborMcpLibrary::Strings(Item.Aliases));
		return Row;
	});
}

/** Keep discovery cheap by reading metadata independently of sheet bodies. */
FString UMDHarborLibraryToolset::ListDocuments(const FString& Session, const FString& Query, int32 Offset, int32 Limit)
{
	using namespace MDHarborMcp;
	const TSharedPtr<FMDHarborService> Service = Storage(Session);
	if (!Service || !IsPage(Offset, Limit) || Query.Len() > 512)
	{
		return Fail(TEXT("Invalid library session, page or query."));
	}
	TArray<FMDHarborSpecSummary> Summaries;
	if (!Service->ReadPublishedSummaries(Summaries))
	{
		return Fail(TEXT("Could not open the document index."));
	}
	const FString Needle = Query.TrimStartAndEnd();
	if (!Needle.IsEmpty())
	{
		Summaries.RemoveAll([&Needle](const FMDHarborSpecSummary& Spec)
		{
			return !Spec.Id.Contains(Needle) && !Spec.Title.Contains(Needle) && !Spec.Status.Contains(Needle)
				&& !Spec.Tags.ContainsByPredicate([&Needle](const FString& Tag) { return Tag.Contains(Needle); });
		});
	}
	return Page(Summaries, Offset, Limit, MDHarborMcpLibrary::Summary);
}

/** Provide sheet IDs and media names separately from potentially large Markdown bodies. */
FString UMDHarborLibraryToolset::GetDocument(const FString& Session, const FString& DocumentId)
{
	using namespace MDHarborMcp;
	const TSharedPtr<FMDHarborService> Service = Storage(Session);
	FMDHarborSpec Spec;
	if (!Service || !LoadDocument(*Service, DocumentId, Spec))
	{
		return Fail(TEXT("Invalid session or unknown document ID."));
	}
	const TSharedRef<FJsonObject> Result = MDHarborMcpLibrary::Document(*Service, Spec);
	Result->SetBoolField(TEXT("editing"), IsBusy(Session, Spec.Id));
	return Encode(Result);
}

/** Read only a stable, published version, leaving live changes and drafts private. */
FString UMDHarborLibraryToolset::ReadSheet(const FString& Session, const FString& DocumentId,
	const FString& SheetId, int32 Offset, int32 Limit)
{
	using namespace MDHarborMcp;
	const TSharedPtr<FMDHarborService> Service = Storage(Session);
	MDHarborMcpLibrary::FSheetSnapshot Snapshot;
	if (!Service || !Snapshot.Read(*Service, DocumentId, SheetId))
	{
		return Fail(TEXT("Invalid session or unavailable sheet."));
	}
	const TSharedRef<FJsonObject> Result = Success();
	if (!MDHarborMcpLibrary::TextPage(Snapshot.Text, Offset, Limit, Result))
	{
		return Fail(TEXT("Invalid Markdown page."));
	}
	Result->SetStringField(TEXT("documentId"), Snapshot.Spec.Id);
	Result->SetStringField(TEXT("sheetId"), Snapshot.Sheet.Id);
	Result->SetBoolField(TEXT("hasDraft"), Service->HasDraft(DocumentId, SheetId));
	Result->SetBoolField(TEXT("editing"), IsBusy(Session, DocumentId));
	if (Offset == 0 && Snapshot.Text.Len() <= Limit)
	{
		Result->SetStringField(TEXT("revision"), Snapshot.Revision);
	}
	return Encode(Result);
}

/** Search source lines as published, ignoring transient editors and private draft text. */
FString UMDHarborLibraryToolset::SearchText(const FString& Session, const FString& Query,
	const FString& DocumentId, int32 Offset, int32 Limit)
{
	using namespace MDHarborMcp;
	const TSharedPtr<FMDHarborService> Service = Storage(Session);
	const FString Needle = Query.TrimStartAndEnd();
	if (!Service || !IsPage(Offset, Limit) || Needle.IsEmpty() || Needle.Len() > 512)
	{
		return Fail(TEXT("Supply a nonempty query of at most 512 characters, a valid session and a valid page."));
	}
	TArray<FMDHarborSpecSummary> Documents;
	if (!DocumentId.IsEmpty())
	{
		Documents.AddDefaulted_GetRef().Id = DocumentId;
	}
	else if (!Service->ReadPublishedSummaries(Documents))
	{
		return Fail(TEXT("Could not open the document index."));
	}

	FMDHarborResultPage Range{Offset, Limit};
	TArray<FMDHarborSearchResult> Hits;
	for (const FMDHarborSpecSummary& Entry : Documents)
	{
		FMDHarborSpec Spec;
		if (!LoadDocument(*Service, Entry.Id, Spec) || !Service->SearchPublishedText(Spec, Needle, Range, Hits))
		{
			return Fail(TEXT("Search could not read every requested document. Refresh the library and try again."));
		}
	}
	return CollectedPage(Hits, Range, [](const FMDHarborSearchResult& Hit)
	{
		const TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("documentId"), Hit.SpecId);
		Row->SetStringField(TEXT("sheetId"), Hit.SheetId);
		Row->SetStringField(TEXT("snippet"), BoundedPrefix(Hit.Snippet, 512));
		Row->SetNumberField(TEXT("line"), Hit.LineNumber);
		return Row;
	});
}

/** Use the same link checker as interactive saves and preserve member-specific diagnostics. */
FString UMDHarborLibraryToolset::ValidateLinks(const FString& Session, const FString& DocumentId, int32 Offset, int32 Limit)
{
	using namespace MDHarborMcp;
	const TSharedPtr<FMDHarborService> Service = Storage(Session);
	FMDHarborSpec Spec;
	if (!Service || !IsPage(Offset, Limit) || !LoadDocument(*Service, DocumentId, Spec))
	{
		return Fail(TEXT("Invalid session, page or document ID."));
	}
	TArray<FMDHarborLinkIssue> Issues;
	for (const FMDHarborSheet& Sheet : Spec.Sheets)
	{
		FString Body, Error;
		if (!Service->LoadSheetText(Spec.Id, Sheet, Body))
		{
			return Fail(TEXT("Could not inspect every sheet."));
		}
		if (!MDHarborMcpLibrary::CheckLocalLinks(Body, Error))
		{
			return Fail(Error);
		}
		Service->ValidateSheetLinks(Spec.Id, Sheet, Body, Issues);
	}
	return Page(Issues, Offset, Limit, MDHarborMcpLibrary::Issue);
}

/** Compose the same final Markdown as a desktop export without granting access to an arbitrary destination. */
FString UMDHarborLibraryToolset::ExportMarkdown(const FString& Session, const FString& DocumentId, int32 Offset, int32 Limit)
{
	using namespace MDHarborMcp;
	const TSharedPtr<FMDHarborService> Service = Storage(Session);
	FMDHarborSpec Spec;
	if (!Service || !LoadDocument(*Service, DocumentId, Spec))
	{
		return Fail(TEXT("Invalid session or document ID."));
	}
	FString Title, Markdown;
	TSet<FString> Files;
	FText Error;
	if (!Service->ComposeMarkdown(Spec.Id, Title, Markdown, Files, Error))
	{
		return Fail(Error.ToString());
	}
	const TSharedRef<FJsonObject> Result = Success();
	if (!MDHarborMcpLibrary::TextPage(Markdown, Offset, Limit, Result))
	{
		return Fail(TEXT("Invalid Markdown page."));
	}
	TArray<FString> Names;
	for (const FString& File : Files)
	{
		Names.Add(TEXT("Attachments/") + File);
	}
	Names.Sort();
	Result->SetStringField(TEXT("fileName"), Title + TEXT(".md"));
	Result->SetArrayField(TEXT("attachments"), MDHarborMcpLibrary::Strings(Names));
	return Encode(Result);
}
