/** @file Read the editor's block structure from one bounded published sheet or caller-supplied Markdown. */
#pragma once

#include "CoreMinimal.h"
#include "ToolsetCore/ToolsetProvider.h"

#include "MDHarborStructureToolset.generated.h"

/** Choose exactly one source. No field accepts a system path. */
USTRUCT()
struct FMDHarborStructureSource
{
	GENERATED_BODY()

	/** Use text for inline Markdown, project for published documents or a live verification token. */
	UPROPERTY()
	FString Session;

	/** Published document ID from ListDocuments. Leave empty for text. */
	UPROPERTY()
	FString DocumentId;

	/** Exact sheet ID from GetDocument. Leave empty for text. */
	UPROPERTY()
	FString SheetId;

	/** Complete source, only for the text session. */
	UPROPERTY()
	FString Markdown;

	/** Optional sourceId from a prior inspection. Reject stale block numbers and source ranges. */
	UPROPERTY()
	FString SourceId;
};

/** Navigate a single source without opening a tab, loading a reflected owner or reading drafts. */
UCLASS()
class UMDHarborStructureToolset final : public UObject, public IToolsetProvider
{
	GENERATED_BODY()

public:
	/** List zero-based block IDs, parent headings and exact source ranges. Filter by all, headings, lists, tables or diagrams. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString Outline(const FMDHarborStructureSource& Source, const FString& Filter,
		int32 Offset = 0, int32 Limit = 25);

	/** Read a heading and its descendants, or one non-heading block. Set bBlockOnly for the heading alone. Text offsets are section-relative. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString ReadSection(const FMDHarborStructureSource& Source, int32 Block, bool bBlockOnly = false,
		int32 Offset = 0, int32 Limit = 8192);

	/** Inspect up to 100 source-order cells by spreadsheet address, including merged origins and raw content boundaries. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString ReadTableRange(const FMDHarborStructureSource& Source, int32 Block, const FString& Address);

	/** Find checked or open tasks, including nested items, with checkbox positions when the original marker is available. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString ListTasks(const FMDHarborStructureSource& Source, bool bOpenOnly = false,
		int32 Offset = 0, int32 Limit = 25);

	/** Locate Unreal owner, property and function references within a heading or block. Use -1 for the entire sheet. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString ListSectionReferences(const FMDHarborStructureSource& Source, int32 Block = -1,
		int32 Offset = 0, int32 Limit = 25);
};
