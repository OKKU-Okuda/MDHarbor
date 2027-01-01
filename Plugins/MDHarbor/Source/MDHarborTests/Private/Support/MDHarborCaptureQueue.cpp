/** @file Test-only image writer using the engine's image write queue. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Support/MDHarborCaptureQueue.h"

#include "ImageWriteQueue.h"
#include "ImageWriteTask.h"
#include "Modules/ModuleManager.h"

/** Do not leave outstanding jobs on an assertion failure. */
FMDHarborCaptureQueue::~FMDHarborCaptureQueue()
{
	Finish();
}

/** Submit a lossless frame and retain the result until it is checked. */
bool FMDHarborCaptureQueue::Write(const FString& Path, const FIntPoint& Size, TArray<FColor>&& Pixels)
{
	TFuture<bool>& Slot = Pending[Next];
	if (Slot.IsValid() && !Slot.Get())
	{
		return false;
	}
	TUniquePtr<FImageWriteTask> Task = MakeUnique<FImageWriteTask>();
	Task->Filename = Path;
	Task->Format = EImageFormat::PNG;
	Task->bOverwriteFile = false;
	Task->PixelData = MakeUnique<TImagePixelData<FColor>>(Size, TArray64<FColor>(MoveTemp(Pixels)));
	Task->AddPreProcessorToSetAlphaOpaque();
	IImageWriteQueue& Writer = FModuleManager::LoadModuleChecked<IImageWriteQueueModule>(TEXT("ImageWriteQueue")).GetWriteQueue();
	Slot = Writer.Enqueue(MoveTemp(Task));
	Next = (Next + 1) % UE_ARRAY_COUNT(Pending);
	return Slot.IsValid();
}

/** Wait only for this fixture's outputs, including after a failed write. */
bool FMDHarborCaptureQueue::Finish()
{
	bool bSuccess = true;
	for (TFuture<bool>& Slot : Pending)
	{
		if (Slot.IsValid())
		{
			bSuccess &= Slot.Get();
			Slot = TFuture<bool>();
		}
	}
	return bSuccess;
}

#endif // WITH_DEV_AUTOMATION_TESTS
