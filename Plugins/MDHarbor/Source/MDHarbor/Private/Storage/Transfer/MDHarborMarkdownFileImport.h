/** @file Read an external Markdown file before committing it through the normal import service. */
#pragma once

#include "CoreMinimal.h"
#include "Storage/Loading/MDHarborReadQueue.h"

class FMDHarborService;
struct FMDHarborSpec;

/** Own one interactive file selection. Only Poll may run extensions or create a document. */
class MDHARBOR_API FMDHarborMarkdownFileImport final
{
public:
	/** Keep a large file at the metadata stage until its size is explicitly acknowledged. */
	enum class EStatus : uint8 { Idle, Reading, ConfirmSize, Cancelled, Failed, Imported };
	static constexpr int64 ConfirmBytes = 8 * 1024 * 1024;
	static constexpr double TimeoutSeconds = 30.0;

	/** Create an idle Markdown file importer. */
	FMDHarborMarkdownFileImport();
	/** Join outstanding I/O before the owning module can unload. */
	~FMDHarborMarkdownFileImport();
	/** Reject duplicate requests until the active import is delivered or cancelled. */
	bool Start(const TSharedRef<FMDHarborService>& Owner, FString SourceFile, FString FolderPath);
	/** Only read the exact size that the user just approved. */
	bool ConfirmSize();
	/** Consume at most one result. Recheck the optional window owner after extension callbacks. */
	EStatus Poll(const TSharedPtr<FMDHarborService>& Owner, FMDHarborSpec& OutSpec, FText& OutError,
		double Now = FPlatformTime::Seconds(), TFunction<bool()> HasOwner = nullptr);
	/** Discard even a completed read if its owner has closed or the user has cancelled. */
	void Cancel();
	/** Include the size prompt and the synchronous publication phase in the duplicate guard. */
	bool IsBusy() const { return bReading || PendingSize > 0 || bApplying; }
	/** Return the measured on-disk byte count while a large file awaits approval. */
	int64 GetPendingSize() const { return PendingSize; }
#if WITH_DEV_AUTOMATION_TESTS
	/** Await an import worker when a test drives the picker without a Slate timer. */
	bool WaitForWorkerUntil(double Deadline) { return Queue.WaitForWorkerUntil(Deadline); }
#endif
	/** Support synchronous service clients with the same validation and decoding as the file picker. */
	static bool ImportNow(FMDHarborService& Service, const FString& SourceFile, const FString& FolderPath,
		FMDHarborSpec& OutSpec, FText& OutError);

private:
	/** Worker results contain ordinary values only, with no Slate or service ownership. */
	enum class ERead : uint8 { Unreadable, InvalidType, InvalidEncoding, Confirm, TooLarge, Changed, Timeout, Ready };
	/** Transport one immutable file snapshot, or a size for the confirmation prompt. */
	struct FReadResult
	{
		ERead Status = ERead::Unreadable;
		int64 Size = 0;
		FString Source;
		FString Markdown;
	};

	/** Read on a worker without accessing a service, Slate, extensions or localized text. */
	static FReadResult Read(const FString& File, int64 ApprovedSize, double Deadline, const std::atomic<bool>& Cancelled);
	/** Translate errors or run the normal game-thread import exactly once. */
	static bool Apply(FMDHarborService& Service, FReadResult Result, const FString& FolderPath,
		FMDHarborSpec& OutSpec, FText& OutError, TFunction<bool()> CanPublish = nullptr);
	/** Start a fresh timeout after the picker or size prompt returns. */
	void Submit(int64 ApprovedSize);

	TMDHarborReadQueue<FReadResult> Queue;
	TWeakPtr<FMDHarborService> Destination;
	FString Source;
	FString Folder;
	double ExpiresAt = 0.;
	int64 PendingSize = 0;
	bool bReading = false;
	bool bApplying = false;
};
