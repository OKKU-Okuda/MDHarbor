/** @file Optional developer captures of the edit and preview presentations. */
#include "UI/Window/SMDHarborWindow.h"

#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Settings/MDHarborEditorSettings.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/SWindow.h"

#define LOCTEXT_NAMESPACE "SMDHarborWindow"

/** Start a paired capture in response to the optional developer menu action. */
FReply SMDHarborWindow::SavePreviewAndEditScreenshots()
{
	RequestPreviewAndEditScreenshots();
	return FReply::Handled();
}

/** Queue editor and preview captures after verifying the selected document and settings. */
bool SMDHarborWindow::RequestPreviewAndEditScreenshots()
{
	if (!bHasCurrentSpec || !SheetEditor.IsValid() || ScreenshotReadOnlyQueueIndex != INDEX_NONE)
	{
		return false;
	}

	if (!AreScreenshotToolsEnabled())
	{
		return false;
	}

	ScreenshotTimestamp = FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"));
	bScreenshotRestoreReadOnly = !bIsEditing;
	ScreenshotReadOnlyQueue.Reset();
	ScreenshotReadOnlyQueue.Add(false);
	ScreenshotReadOnlyQueue.Add(true);
	ScreenshotReadOnlyQueueIndex = 0;

	SheetEditor->SetReadOnly(ScreenshotReadOnlyQueue[ScreenshotReadOnlyQueueIndex]);
	RegisterActiveTimer(0.1f, FWidgetActiveTimerDelegate::CreateSP(this, &SMDHarborWindow::CaptureQueuedScreenshot));
	return true;
}

/** Capture the owning Slate window and save the bitmap under the project screenshot directory. */
bool SMDHarborWindow::SaveMDHarborScreenshot(const FString& ModeName, const FString& Timestamp)
{
	TSharedPtr<SWindow> TargetWindow = FSlateApplication::Get().FindWidgetWindow(AsShared());
	if (!TargetWindow.IsValid())
	{
		return false;
	}

	TArray<FColor> Bitmap;
	FIntVector BitmapSize;
	if (!FSlateApplication::Get().TakeScreenshot(TargetWindow.ToSharedRef(), Bitmap, BitmapSize)
		|| Bitmap.IsEmpty()
		|| BitmapSize.X <= 0
		|| BitmapSize.Y <= 0)
	{
		return false;
	}

	const FString ScreenshotDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("MDHarbor"));
	IFileManager::Get().MakeDirectory(*ScreenshotDir, true);
	const FString FilePattern = FPaths::Combine(
		ScreenshotDir,
		FString::Printf(TEXT("MDHarbor_%s_%s"), *ModeName, *Timestamp));

	FString WrittenFilename;
	FFileHelper::CreateBitmap(*FilePattern, BitmapSize.X, BitmapSize.Y, Bitmap.GetData(), nullptr, &IFileManager::Get(), &WrittenFilename, true);
	return !WrittenFilename.IsEmpty();
}

/** Advance one presentation state per timer callback, restoring the original state at the end. */
EActiveTimerReturnType SMDHarborWindow::CaptureQueuedScreenshot(double InCurrentTime, float InDeltaTime)
{
	(void)InCurrentTime;
	(void)InDeltaTime;

	if (bShuttingDown || !SheetEditor.IsValid() || !ScreenshotReadOnlyQueue.IsValidIndex(ScreenshotReadOnlyQueueIndex))
	{
		ScreenshotReadOnlyQueue.Reset();
		ScreenshotReadOnlyQueueIndex = INDEX_NONE;
		return EActiveTimerReturnType::Stop;
	}

	const bool bCaptureReadOnly = ScreenshotReadOnlyQueue[ScreenshotReadOnlyQueueIndex];
	SaveMDHarborScreenshot(bCaptureReadOnly ? TEXT("Preview") : TEXT("Edit"), ScreenshotTimestamp);

	++ScreenshotReadOnlyQueueIndex;
	if (ScreenshotReadOnlyQueue.IsValidIndex(ScreenshotReadOnlyQueueIndex))
	{
		SheetEditor->SetReadOnly(ScreenshotReadOnlyQueue[ScreenshotReadOnlyQueueIndex]);
		return EActiveTimerReturnType::Continue;
	}

	SheetEditor->SetReadOnly(bScreenshotRestoreReadOnly);
	ScreenshotReadOnlyQueue.Reset();
	ScreenshotReadOnlyQueueIndex = INDEX_NONE;
	ScreenshotTimestamp.Reset();
	return EActiveTimerReturnType::Stop;
}

/** Read the opt-in editor setting before exposing any capture commands. */
bool SMDHarborWindow::AreScreenshotToolsEnabled() const
{
	const UMDHarborEditorSettings* Settings = GetDefault<UMDHarborEditorSettings>();
	return Settings != nullptr && Settings->bEnableScreenshotTools;
}

#undef LOCTEXT_NAMESPACE
