/** @file MDHarborToolset.h
 * Reflection surface for repeatable editing checks through UE's own MCP server.
 */
#pragma once

#include "CoreMinimal.h"
#include "ToolsetCore/ToolsetProvider.h"

#include "MDHarborToolset.generated.h"

/** A single operation directed at an isolated editor, never the desktop input queue. */
USTRUCT()
struct FMDHarborAction
{
	GENERATED_BODY()

	/** Operation name from Describe. */
	UPROPERTY()
	FString Op;

	/** Cell address, sheet name, command ID, or key chord as defined by the operation. */
	UPROPERTY()
	FString Target;

	/** Optional literal content or expected result. */
	UPROPERTY()
	FString Text;

	/** Zero-based block or sheet index. */
	UPROPERTY()
	int32 Index = 0;

	/** List item, or -1 for ordinary paragraphs. */
	UPROPERTY()
	int32 Item = -1;

	/** UTF-16 text position, or -1 to append. */
	UPROPERTY()
	int32 Offset = -1;

	/** Selection length after Offset. */
	UPROPERTY()
	int32 Length = 0;
};

/**
 * Drive a temporary MDHarbor editor through its real widgets and document service.
 * Start a session, apply actions, inspect the document and finish the session.
 * These tools have no operation for opening or modifying a user's existing specification.
 */
UCLASS()
class UMDHarborToolset final : public UObject, public IToolsetProvider
{
	GENERATED_BODY()

public:
	/** Describe fixtures, supported actions, indexing and examples for MDHarbor verification. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString Describe();

	/** Run 1 to 64 actions on a hidden fixture, returning the final state and releasing it on both success and failure. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Write"), Category="MDHarbor")
	static FString RunScenario(const FString& Fixture, const TArray<FMDHarborAction>& Actions);

	/**
	 * Create a fresh temporary specification with a unique session ID. Only one session can run at a time.
	 * @param Fixture One of the fixture names from Describe.
	 * @param bShowWindow Show the isolated editor on the primary monitor for optional Slate inspection.
	 */
	UFUNCTION(meta=(AICallable, AIAccessMode="Write"), Category="MDHarbor")
	static FString BeginSession(const FString& Fixture, bool bShowWindow = false);

	/**
	 * Perform ordered interactions. Stop at the first failed action or assertion.
	 * Successful replies include synchronous actionsMs, inspectMs, peakMs and the zero-based peakIndex.
	 * @param Session Identifier returned by BeginSession.
	 * @param Actions Up to 64 operations. Use Describe to see the accepted operations.
	 */
	UFUNCTION(meta=(AICallable, AIAccessMode="Write"), Category="MDHarbor")
	static FString Perform(const FString& Session, const TArray<FMDHarborAction>& Actions);

	/** Read the Markdown, selection, editing mode and history of the named temporary session. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString Inspect(const FString& Session);

	/** Release the named verification session and its temporary files. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Write"), Category="MDHarbor")
	static FString EndSession(const FString& Session);

	/**
	 * Keep editor ticks responsive across short gaps between verification calls. Does not open a workspace.
	 * @param RunId Client-generated nonzero GUID in digits format. Never pass a document or session ID.
	 * @param bEnable Request or renew two seconds for this run. Pass false to release it immediately.
	 */
	UFUNCTION(meta=(AICallable, AIAccessMode="Write"), Category="MDHarbor")
	static FString SetVerificationPacing(const FString& RunId, bool bEnable);

	/** Release the temporary workspace before Slate and the document module shut down. */
	static void Shutdown();
};
