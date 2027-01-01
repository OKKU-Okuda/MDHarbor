/** @file Find reflected Unreal owners and members and produce portable Markdown links. */
#pragma once

#include "CoreMinimal.h"
#include "ToolsetCore/ToolsetProvider.h"

#include "MDHarborReferenceToolset.generated.h"

/** Read reflection metadata and document backlinks without exposing instance values or executing functions. */
UCLASS()
class UMDHarborReferenceToolset final : public UObject, public IToolsetProvider
{
	GENERATED_BODY()

public:
	/** Find loaded native classes and structs or indexed assets. An empty query restricts native matches to project types. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString FindOwners(const FString& Query, bool bNative = true, bool bAssets = true, int32 Limit = 50);

	/** List exposed members. Pass an owner path for all, property or function. To list input, output and return pins, set Kind to parameter and Owner to the full ueasset:...#function/Name target. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString ListMembers(const FString& Owner, const FString& Query, const FString& Kind,
		bool bIncludeInherited = true, int32 Offset = 0, int32 Limit = 50);

	/** Resolve a ueasset destination or owner path to a canonical target, Markdown and exposed metadata. No invocation. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString ResolveReference(const FString& Target);

	/** Reverse lookup an owner or exact property, function or #function/Name/parameter/Pin in saved sheets. Include private drafts only on explicit request. Pass an empty DocumentId to search all. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString FindBacklinks(const FString& Session, const FString& Target, const FString& DocumentId,
		int32 Offset = 0, int32 Limit = 50, bool bIncludeDrafts = false);

	/** List outgoing owner and member links in one document by sheet and line. Include drafts and resolve targets only on request. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString ListReferences(const FString& Session, const FString& DocumentId, int32 Offset = 0, int32 Limit = 50,
		bool bResolve = false, bool bIncludeDrafts = false);

	/** Inspect Markdown or HTML links. Return owner, kind, caption and half-open UTF-16 ranges for the link, label and target. Optionally resolve each distinct target. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString InspectMarkdown(const FString& Markdown, bool bResolve = false, int32 Offset = 0, int32 Limit = 50);
};
