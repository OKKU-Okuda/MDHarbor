/** @file Keep provider writes and synchronous document moves from changing the same directory tree. */
#include "Storage/Revision/MDHarborFileReservation.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Support/MDHarborTestStorage.h"

/** Exercise both operation orders without a server, another editor or timing assumptions. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborMoveReservationTest, "MDHarbor.Storage.SourceControl.MoveReservation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Verify relocation, rollback and inbound links across separate service instances sharing one workspace. */
bool FMDHarborMoveReservationTest::RunTest(const FString& Parameters)
{
	MDHarborTests::FStorage Storage;
	FMDHarborService& Service = Storage.Service;
	FMDHarborService Other(Storage.Root);
	FMDHarborSpec Live;
	FMDHarborSpec Inbound;
	const FString Body = TEXT("Original sheet");
	const FString Link = TEXT("[Live](mdharbor-spec:Team/Live)");
	if (!TestTrue(TEXT("Create two documents in folders with a common prefix"),
		Service.CreateSpec(TEXT("Team"), TEXT("Live"), Live) && !Live.Sheets.IsEmpty()
		&& Service.CreateSpec(TEXT("TeamNext"), TEXT("IndexPage"), Inbound) && !Inbound.Sheets.IsEmpty()
		&& Service.SaveSheetText(Live.Id, Live.Sheets[0], Body)
		&& Service.SaveSheetText(Inbound.Id, Inbound.Sheets[0], Link)))
	{
		return false;
	}

	const FString Source = Storage.Root / Live.Id;
	const FString Destination = Storage.Root / TEXT("Team/Renamed");
	const FString Current = Service.GetRevisionSheetPath(Live.Id, Live.Sheets[0]);
	const FString Future = Destination / Live.Sheets[0].Path;
	FMDHarborSpec Moved;
	{
		const TUniquePtr<FMDHarborFileReservation> Sync = FMDHarborFileReservation::TrySync(Current);
		if (!TestTrue(TEXT("Reserve the sheet before moving anything"), Sync.IsValid()))
		{
			return false;
		}
		TestFalse(TEXT("Reject document rename"), Other.RenameSpec(Live.Id, TEXT("Renamed"), Moved));
		TestFalse(TEXT("Reject document move"), Other.MoveSpecToFolder(Live.Id, TEXT("TeamNext"), Moved));
		TestFalse(TEXT("Reject parent rename"), Other.RenameFolder(TEXT("Team"), TEXT("Design")));
		TestFalse(TEXT("Reject parent move"), Other.MoveFolderToFolder(TEXT("Team"), TEXT("TeamNext")));
		TestTrue(TEXT("A similar folder prefix does not conflict"), Other.RenameFolder(TEXT("TeamNext"), TEXT("Other")));
		TestTrue(TEXT("A rejected operation does not release the provider's claim"),
			FMDHarborFileReservation::IsSyncing(Current) && FPaths::FileExists(Current));
	}
	{
		const TUniquePtr<FMDHarborFileReservation> Sync = FMDHarborFileReservation::TrySync(Future);
		TestTrue(TEXT("Reserve a destination even while it is absent"), Sync.IsValid());
		TestFalse(TEXT("A reserved destination blocks the rename"), Other.RenameSpec(Live.Id, TEXT("Renamed"), Moved));
		TestTrue(TEXT("The destination is still absent"), FPaths::FileExists(Current) && !FPaths::DirectoryExists(Destination));
	}
	{
		const TUniquePtr<FMDHarborFileReservation> Move = FMDHarborFileReservation::TryMove(Source, Destination);
		if (!TestTrue(TEXT("Reserve both directory names in one operation"), Move.IsValid()))
		{
			return false;
		}
		TestFalse(TEXT("A provider cannot start under the old name"), FMDHarborFileReservation::TrySync(Current.ToUpper()).IsValid());
		TestFalse(TEXT("A provider cannot start under the new name"), FMDHarborFileReservation::TrySync(Future).IsValid());
		TestFalse(TEXT("An independent batch cannot publish beneath a moving directory"),
			Other.SaveSheetText(Live.Id, Live.Sheets[0], TEXT("Conflicting edit")));
		TestFalse(TEXT("An ancestor cannot move"), Other.RenameFolder(TEXT("Team"), TEXT("Design")));
		TestFalse(TEXT("A nested destination cannot move into the reserved tree"),
			FMDHarborFileReservation::TryMove(Storage.Root / TEXT("Other"), Destination / TEXT("Child")).IsValid());
		TestTrue(TEXT("A sibling file can still sync"),
			FMDHarborFileReservation::TrySync(Storage.Root / TEXT("Team/LiveExtra/Sheets/Other.md")).IsValid());
	}
	const FString IndexId = TEXT("Other/IndexPage");
	const FString IndexFile = Other.GetRevisionSheetPath(IndexId, Inbound.Sheets[0]);
	FString Actual;
	{
		// Only the rewritten inbound link conflicts. This forces rollback after the directory was renamed.
		const TUniquePtr<FMDHarborFileReservation> Sync = FMDHarborFileReservation::TrySync(IndexFile);
		TestTrue(TEXT("Reserve the inbound link"), Sync.IsValid());
		TestFalse(TEXT("Do not publish a partial relocation"), Other.RenameSpec(Live.Id, TEXT("Renamed"), Moved));
		TestTrue(TEXT("The source was restored without rewriting the inbound link"),
			FPaths::FileExists(Current) && !FPaths::DirectoryExists(Destination)
			&& Other.LoadSheetText(IndexId, Inbound.Sheets[0], Actual) && Actual == Link);
	}
	if (!TestTrue(TEXT("The move succeeds after rollback and provider completion"),
		Other.RenameSpec(Live.Id, TEXT("Renamed"), Moved) && !Moved.Sheets.IsEmpty()))
	{
		return false;
	}
	TestTrue(TEXT("Only the new sheet remains and its contents are intact"),
		!FPaths::DirectoryExists(Source) && FPaths::FileExists(Future)
		&& Other.LoadSheetText(Moved.Id, Moved.Sheets[0], Actual) && Actual == Body);
	TestTrue(TEXT("The inbound link follows the published move"),
		Other.LoadSheetText(IndexId, Inbound.Sheets[0], Actual) && Actual == TEXT("[Live](mdharbor-spec:Team/Renamed)"));
	TestTrue(TEXT("Provider writes can resume under the new name"), FMDHarborFileReservation::TrySync(Future).IsValid());
	return true;
}

#endif
