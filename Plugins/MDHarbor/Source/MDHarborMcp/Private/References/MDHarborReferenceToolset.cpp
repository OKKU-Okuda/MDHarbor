/** @file Expose author-facing Unreal metadata and portable references without invoking reflected functions. */
#include "References/MDHarborReferenceToolset.h"

#include "Integrations/References/MDHarborReflection.h"
#include "Markdown/Inline/MDHarborLinkFormat.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "References/MDHarborReferenceRows.h"
#include "Storage/MDHarborService.h"
#include "Storage/Analysis/MDHarborReferenceQuery.h"
#include "Toolset/MDHarborMcpContext.h"

namespace MDHarborMcpReferences
{
	/** Keep wire-format names independent of localized picker labels. */
	static const TCHAR* KindName(EMDHarborReferenceKind Kind)
	{
		switch (Kind)
		{
		case EMDHarborReferenceKind::Property: return TEXT("property");
		case EMDHarborReferenceKind::Function: return TEXT("function");
		case EMDHarborReferenceKind::Parameter: return TEXT("parameter");
		default: return TEXT("object");
		}
	}

	/** Share stable, untranslated identity across discovery, backlink and source inspection results. */
	static void AddIdentity(FJsonObject& Row, const FMDHarborReference& Reference)
	{
		Row.SetStringField(TEXT("kind"), KindName(Reference.Kind));
		Row.SetStringField(TEXT("owner"), Reference.Path);
		if (!Reference.Member.IsEmpty())
		{
			Row.SetStringField(TEXT("member"), Reference.Member);
		}
		if (Reference.Kind == EMDHarborReferenceKind::Parameter)
		{
			Row.SetStringField(TEXT("parameter"), Reference.Parameter);
			Row.SetStringField(TEXT("functionTarget"), Reference.FunctionReference().Target());
		}
	}

	/** Return both a canonical identity and an ordinary link for external Markdown editors. */
	static TSharedRef<FJsonObject> Describe(const FMDHarborReferenceInfo& Info)
	{
		const FMDHarborReference& Reference = Info.Reference;
		const TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("target"), Reference.Target());
		Row->SetStringField(TEXT("markdown"), Reference.Markdown());
		AddIdentity(Row.Get(), Reference);
		Row->SetStringField(TEXT("ownerType"), Info.OwnerType);
		Row->SetStringField(TEXT("displayName"), Info.DisplayName);
		Row->SetStringField(TEXT("signature"), Info.Signature);
		if (Reference.Kind != EMDHarborReferenceKind::Object)
		{
			if (Reference.Kind == EMDHarborReferenceKind::Function)
			{
				Row->SetNumberField(TEXT("parameterCount"), Info.ParameterCount);
			}
			if (Info.Direction != EMDHarborParameterDirection::None)
			{
				using EDirection = EMDHarborParameterDirection;
				Row->SetStringField(TEXT("direction"), Info.Direction == EDirection::Input ? TEXT("input")
					: Info.Direction == EDirection::Output ? TEXT("output") : TEXT("return"));
			}
			Row->SetStringField(TEXT("declaredBy"), Info.DeclaringClass);
			Row->SetStringField(TEXT("category"), Info.Category);
			Row->SetBoolField(TEXT("inherited"), Info.bInherited);
			Row->SetBoolField(TEXT("editable"), Info.bEditable);
			Row->SetBoolField(TEXT("blueprintVisible"), Info.bBlueprintVisible);
			Row->SetBoolField(TEXT("callable"), Info.bCallable);
			Row->SetBoolField(TEXT("pure"), Info.bPure);
			Row->SetBoolField(TEXT("event"), Info.bEvent);
			Row->SetBoolField(TEXT("callInEditor"), Info.bCallInEditor);
		}
		return Row;
	}

	/** Resolve one explicit selection. A failed lookup still preserves the source target. */
	static TSharedRef<FJsonObject> Resolve(const FMDHarborReference& Reference)
	{
		FMDHarborReferenceInfo Info;
		FText Reason;
		const bool bValid = FMDHarborReflection::Resolve(Reference, Info, Reason);
		if (!bValid)
		{
			Info.Reference = Reference;
		}
		const TSharedRef<FJsonObject> Row = Describe(Info);
		Row->SetBoolField(TEXT("ok"), bValid);
		if (!bValid)
		{
			Row->SetStringField(TEXT("error"), Reason.ToString());
		}
		return Row;
	}

	/** Resolve duplicates once within one request. Never retain metadata across Blueprint recompiles. */
	struct FPageResolutions
	{
		TMap<FString, TSharedPtr<FJsonObject>> ByTarget;

		/** Add metadata only when the caller explicitly requests editor resolution. */
		void Attach(const TSharedRef<FJsonObject>& Row, const FString& Target, const FMDHarborReference& Reference)
		{
			TSharedPtr<FJsonObject>& Metadata = ByTarget.FindOrAdd(Target);
			if (!Metadata)
			{
				Metadata = Resolve(Reference);
			}
			Row->SetObjectField(TEXT("resolution"), Metadata);
		}
	};

	/** Describe the location without returning a draft body or local path. */
	static TSharedRef<FJsonObject> Backlink(const FMDHarborAssetHit& Hit)
	{
		const TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("target"), Hit.Target);
		if (const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Hit.Target))
		{
			AddIdentity(Row.Get(), *Reference);
		}
		Row->SetStringField(TEXT("documentId"), Hit.SpecId);
		Row->SetStringField(TEXT("sheetId"), Hit.SheetId);
		Row->SetStringField(TEXT("label"), Hit.Label);
		Row->SetNumberField(TEXT("line"), Hit.Line);
		Row->SetBoolField(TEXT("draft"), Hit.bDraft);
		Row->SetBoolField(TEXT("manual"), Hit.Line == 0);
		return Row;
	}
}

/** Rank owner matches before formatting any user-facing results. */
FString UMDHarborReferenceToolset::FindOwners(const FString& Query, bool bNative, bool bAssets, int32 Limit)
{
	using namespace MDHarborMcp;
	if (!IsInGameThread() || (!bNative && !bAssets) || !IsPage(0, Limit) || Query.Len() > 512)
	{
		return Fail(TEXT("Select native types or assets and request 1 to 100 matches with a short query."));
	}
	// One extra match communicates truncation without scanning into an unbounded result array.
	const TArray<FMDHarborReferenceInfo> Owners = FMDHarborReflection::FindOwners(Query, bNative, bAssets, Limit + 1);
	TArray<TSharedPtr<FJsonValue>> Items;
	for (int32 Index = 0; Index < FMath::Min(Limit, Owners.Num()); ++Index)
	{
		Items.Add(MakeShared<FJsonValueObject>(MDHarborMcpReferences::Describe(Owners[Index])));
	}
	const TSharedRef<FJsonObject> Result = Success();
	Result->SetArrayField(TEXT("items"), MoveTemp(Items));
	Result->SetBoolField(TEXT("truncated"), Owners.Num() > Limit);
	return Encode(Result);
}

/** The same visibility rules and declaring types back the interactive picker. */
FString UMDHarborReferenceToolset::ListMembers(const FString& Owner, const FString& Query, const FString& Kind,
	bool bIncludeInherited, int32 Offset, int32 Limit)
{
	using namespace MDHarborMcp;
	const TOptional<FMDHarborReference> Ref = FMDHarborReference::Parse(Owner);
	if (!Ref || !IsPage(Offset, Limit) || Query.Len() > 512)
	{
		return Fail(TEXT("Supply one Unreal target, a short search query, a nonnegative offset and a limit of 1 to 100."));
	}
	const FString Filter = Kind.TrimStartAndEnd().ToLower();
	FText Error;
	TArray<FMDHarborReferenceInfo> Members;
	if (Filter == TEXT("parameter"))
	{
		if (Ref->Kind != EMDHarborReferenceKind::Function)
		{
			return Fail(TEXT("Set Owner to a complete ueasset:...#function/Name link when Kind is parameter."));
		}
		FMDHarborReferenceInfo Function;
		if (!FMDHarborReflection::Resolve(*Ref, Function, Error, &Members))
		{
			return Fail(Error.ToString());
		}
	}
	else
	{
		if (Filter != TEXT("all") && Filter != TEXT("property") && Filter != TEXT("function"))
		{
			return Fail(TEXT("Kind must be all, property, function or parameter."));
		}
		if (Ref->Kind != EMDHarborReferenceKind::Object)
		{
			return Fail(TEXT("Use an owner path for members, or Kind parameter with a function target."));
		}
		if (!FMDHarborReflection::ListMembers(Ref->Path, Members, Error))
		{
			return Fail(Error.ToString());
		}
	}
	const FString Needle = Query.TrimStartAndEnd();
	Members.RemoveAll([&](const FMDHarborReferenceInfo& Info)
	{
		if (!bIncludeInherited && Info.bInherited)
		{
			return true;
		}
		if (Filter != TEXT("all") && Filter != MDHarborMcpReferences::KindName(Info.Reference.Kind))
		{
			return true;
		}
		return !Needle.IsEmpty() && !Info.Reference.Member.Contains(Needle) && !Info.Reference.Parameter.Contains(Needle)
			&& !Info.DisplayName.Contains(Needle)
			&& !Info.Category.Contains(Needle) && !Info.Signature.Contains(Needle);
	});
	return Page(Members, Offset, Limit, MDHarborMcpReferences::Describe);
}

/** Validate the member identity, including its kind, before offering a link for insertion. */
FString UMDHarborReferenceToolset::ResolveReference(const FString& Target)
{
	const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Target);
	return Reference ? MDHarborMcp::Encode(MDHarborMcpReferences::Resolve(*Reference))
		: MDHarborMcp::Fail(TEXT("Invalid Unreal reference. Supply a path or a ueasset: destination."));
}

/** A member restriction must never degrade into a match for its entire owner. */
FString UMDHarborReferenceToolset::FindBacklinks(const FString& Session, const FString& Target,
	const FString& DocumentId, int32 Offset, int32 Limit, bool bIncludeDrafts)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::McpFindBacklinks);

	using namespace MDHarborMcp;
	const TSharedPtr<FMDHarborService> Service = Storage(Session);
	if (!Service || !IsPage(Offset, Limit))
	{
		return Fail(TEXT("Invalid library session or page."));
	}
	const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Target);
	if (!Reference)
	{
		return Fail(TEXT("Invalid Unreal reference."));
	}
	TArray<FMDHarborSpecSummary> Documents;
	if (DocumentId.IsEmpty())
	{
		if (!Service->ReadPublishedSummaries(Documents))
		{
			return Fail(TEXT("Could not read the complete document index."));
		}
	}
	else
	{
		Documents.AddDefaulted_GetRef().Id = DocumentId;
	}
	FMDHarborReferenceQuery Filter({Reference->Target()}, !DocumentId.IsEmpty());
	Filter.bIncludeDrafts = bIncludeDrafts;
	FMDHarborResultPage Range{Offset, Limit};
	TArray<FMDHarborAssetHit> Hits;
	for (const FMDHarborSpecSummary& Entry : Documents)
	{
		// Validate every manifest before following its sheet paths, even for a library-wide search.
		FMDHarborSpec Spec;
		if (!LoadDocument(*Service, Entry.Id, Spec))
		{
			return Fail(TEXT("Unknown or unreadable document."));
		}
		if (!Service->CollectAssetReferences(Spec, Filter, Range, Hits))
		{
			return Fail(TEXT("Backlink search could not read every requested sheet."));
		}
	}
	return CollectedPage(Hits, Range, MDHarborMcpReferences::Backlink);
}

/** Resolve each distinct target at most once per requested page, never during the document walk. */
FString UMDHarborReferenceToolset::ListReferences(const FString& Session, const FString& DocumentId,
	int32 Offset, int32 Limit, bool bResolve, bool bIncludeDrafts)
{
	using namespace MDHarborMcp;
	const TSharedPtr<FMDHarborService> Service = Storage(Session);
	FMDHarborSpec Spec;
	if (!Service || !IsPage(Offset, Limit) || !LoadDocument(*Service, DocumentId, Spec))
	{
		return Fail(TEXT("Supply a valid library session, document ID and page."));
	}

	FMDHarborReferenceQuery Filter({}, true);
	Filter.bIncludeDrafts = bIncludeDrafts;
	FMDHarborResultPage Range{Offset, Limit};
	TArray<FMDHarborAssetHit> Hits;
	if (!Service->CollectAssetReferences(Spec, Filter, Range, Hits))
	{
		return Fail(TEXT("Could not inspect every requested sheet."));
	}
	MDHarborMcpReferences::FPageResolutions Metadata;
	return CollectedPage(Hits, Range, [bResolve, &Metadata](const FMDHarborAssetHit& Hit)
	{
		const TSharedRef<FJsonObject> Row = MDHarborMcpReferences::Backlink(Hit);
		Row->SetStringField(TEXT("owner"), Hit.Path);
		if (bResolve)
		{
			if (const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Hit.Target))
			{
				Metadata.Attach(Row, Hit.Target, *Reference);
			}
		}
		return Row;
	});
}

namespace MDHarborMcpReferences
{
	/** Return source coordinates and identity without resolving a class or running Blueprint code. */
	TSharedRef<FJsonObject> SourceReference(const FMDHarborAssetReference& Link)
	{
		const TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("label"), Link.Label);
		Row->SetStringField(TEXT("caption"), Link.IsHtml() ? Link.Label : MDHarborInline::UnescapeLabel(Link.Label));
		Row->SetStringField(TEXT("syntax"), Link.IsHtml() ? TEXT("html") : TEXT("markdown"));
		Row->SetStringField(TEXT("owner"), Link.Path);
		Row->SetStringField(TEXT("target"), Link.Target);
		Row->SetNumberField(TEXT("line"), Link.Line);
		Row->SetNumberField(TEXT("start"), Link.Start);
		Row->SetNumberField(TEXT("end"), Link.End);
		// Source spans refer to the exact input. The destination includes its scheme, without a title or brackets.
		Row->SetNumberField(TEXT("labelStart"), Link.LabelStart);
		Row->SetNumberField(TEXT("labelEnd"), Link.LabelEnd);
		Row->SetNumberField(TEXT("targetStart"), Link.PathStart - FStringView(TEXT("ueasset:")).Len());
		Row->SetNumberField(TEXT("targetEnd"), Link.PathEnd);
		if (const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Link.Target))
		{
			AddIdentity(Row.Get(), *Reference);
		}
		return Row;
	}
}

/** Inspect arbitrary supplied text without opening a workspace or navigating to any link. */
FString UMDHarborReferenceToolset::InspectMarkdown(const FString& Markdown, bool bResolve, int32 Offset, int32 Limit)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::McpInspectMarkdown);

	using namespace MDHarborMcp;
	if (!IsPage(Offset, Limit) || Markdown.Len() > MaxMarkdownLength)
	{
		return Fail(TEXT("Markdown or page exceeds the tool limits."));
	}
	const TArray<FMDHarborAssetReference> References = FMDHarborAssetLinks::Parse(Markdown);
	MDHarborMcpReferences::FPageResolutions Metadata;
	return Page(References, Offset, Limit, [bResolve, &Metadata](const FMDHarborAssetReference& Link)
	{
		const TSharedRef<FJsonObject> Row = MDHarborMcpReferences::SourceReference(Link);
		if (bResolve)
		{
			if (const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Link.Target))
			{
				Metadata.Attach(Row, Link.Target, *Reference);
			}
		}
		return Row;
	});
}
