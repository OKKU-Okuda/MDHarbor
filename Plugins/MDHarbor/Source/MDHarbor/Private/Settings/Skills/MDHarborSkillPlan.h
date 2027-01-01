/** @file MDHarborSkillPlan.h
 * Project-local skill review, installation and version checks.
 */
#pragma once

#include "CoreMinimal.h"
#include <atomic>

/** A review of the packaged skills and their matching project copies for the current editor. */
class MDHARBOR_API FMDHarborSkillPlan final
{
public:
	/** Each skill has independent installation and review actions. */
	enum class ESkill : uint8 { Import, Export, Mcp, References, Count };

	/** A joint update is valid only if neither client has conflicting files. */
	enum class EClient : uint8 { Codex, Claude, Both };

	/** In increasing priority for a client containing several files. */
	enum class EStatus : uint8 { Pending, Unchanged, Create, Update, Conflict, Package, Blocked };

	/** Installation is complete only after rereading the selected files. */
	enum class EResult : uint8 { Idle, Checked, Applied, Changed, Failed, Unavailable };

	/** Return the stable order used in the preferences page. */
	static TConstArrayView<ESkill> Skills();

	/** Return the exact discovery folder name for a supported skill. */
	static const TCHAR* Id(ESkill Skill);

	/** A displayable project path and its last reviewed state, without local file contents. */
	struct FFileStatus
	{
		FString RelativePath;
		EStatus State = EStatus::Pending;
	};

	/** List the selected files and identify exactly which ones need attention. */
	TArray<FFileStatus> FileStatuses(ESkill Skill, EClient Client) const;

	/** Resolve the project containing the loaded copy of Plugins/MDHarbor on the game thread. */
	static FString ProjectRoot();

	/** Compare the project and packaged files without creating any files or folders. */
	static FMDHarborSkillPlan Inspect(const FString& Project, const std::atomic<bool>& Cancelled);

	/** Apply the reviewed selection, leaving an altered destination or package untouched. */
	FMDHarborSkillPlan Apply(ESkill Skill, EClient Client, const std::atomic<bool>& Cancelled) const;

	/** Return the most important status for one skill and client. */
	EStatus Status(ESkill Skill, EClient Client) const;

	/** Return true for a reviewed selection with at least one safe, necessary change. */
	bool CanApply(ESkill Skill, EClient Client) const;

	/** Count skills with a known installed version that can be upgraded, once per skill. */
	int32 UpdateCount() const;

	/** Describe the outcome of the last review or deployment. */
	EResult Result() const { return LastResult; }

private:
	/** Only known release fingerprints are retained. Custom file contents remain private. */
	struct FReviewedFile
	{
		EStatus State = EStatus::Pending;
		FString Installed;
	};

	/** Compare the selected files with this review, including their exact release fingerprints. */
	bool StillMatches(const FMDHarborSkillPlan& Other, ESkill Skill, EClient Client) const;

	FString Root;
	TArray<FReviewedFile> Files;
	EResult LastResult = EResult::Idle;
};
