/** @file Local ignore-file selection for independent document libraries. */
#pragma once

#include "CoreMinimal.h"
#include <atomic>

class FMDHarborSubversionIgnore;

/** Maintain private file exclusions using the local conventions of each revision control client. */
struct MDHARBOR_API FMDHarborIgnoreFiles
{
	FString ConfigName;
	FString IgnoreNames;

	/** Read process settings, client environment files and Windows Perforce settings without running p4. */
	static FMDHarborIgnoreFiles ReadSettings();
	/** Resolve the nearest workspace override and return one safe local filename, or empty for external lists. */
	FString ResolvePerforceName(const FString& Root) const;
	/** Add Git and Perforce rules without deleting an earlier file or changing a parent directory. */
	bool Ensure(const FString& Root) const;
	/** On a worker, inspect the project library for a Mercurial or Subversion working copy. */
	static bool EnsureWorkspace(const FString& Root, FMDHarborSubversionIgnore& Subversion, const std::atomic<bool>& Cancelled);

private:
	friend class FMDHarborMercurialIgnoreTest;
	/** Only one provider may own a working copy boundary. */
	enum class ERepository : uint8 { None, Git, Mercurial, Subversion, Ambiguous };
	/** Stop at the closest working copy marker, including a Git worktree file. */
	static ERepository FindRepository(const FString& Root, FString& OutDirectory);
	/** Add only patterns anchored to this library in its nearest Mercurial repository. */
	static bool EnsureMercurial(const FString& Root, const FString& Repository);
};
