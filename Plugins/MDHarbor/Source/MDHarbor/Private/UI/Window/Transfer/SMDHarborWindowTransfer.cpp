/** @file SMDHarborWindowTransfer.cpp
 * Keep native file dialogs separate from import and export policy.
 */
#include "UI/Window/SMDHarborWindow.h"

#include "DesktopPlatformModule.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/FileManager.h"
#include "IDesktopPlatform.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "Storage/Transfer/MDHarborMarkdownFileImport.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SWindow.h"

#define LOCTEXT_NAMESPACE "SMDHarborWindow"

/** Ask for the export destination, then let the document service write the complete bundle. */
FReply SMDHarborWindow::ExportCurrentSpec() const
{
	if (!bHasCurrentSpec || !Service.IsValid())
	{
		return FReply::Handled();
	}

	IDesktopPlatform* DesktopPlatform = FDesktopPlatformModule::Get();
	if (DesktopPlatform == nullptr)
	{
		FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("ExportSpecNoDesktopPlatform", "Could not open the export destination picker."));
		return FReply::Handled();
	}

	const FString DefaultExportRoot = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("MDHarbor"), TEXT("Exports"));
	IFileManager::Get().MakeDirectory(*DefaultExportRoot, true);
	FString DestinationRootDir;
	const bool bSelected = DesktopPlatform->OpenDirectoryDialog(
		FSlateApplication::Get().FindBestParentWindowHandleForDialogs(nullptr),
		LOCTEXT("ExportSpecDialogTitle", "Choose export folder").ToString(),
		DefaultExportRoot,
		DestinationRootDir);
	if (!bSelected || DestinationRootDir.IsEmpty())
	{
		return FReply::Handled();
	}

	FString ExportDir;
	FString MarkdownPath;
	FText Error;
	if (Service->ExportSpecMarkdownBundle(CurrentSpec.Id, ExportDir, MarkdownPath, DestinationRootDir, &Error))
	{
		FMessageDialog::Open(EAppMsgType::Ok, FText::Format(
			LOCTEXT("ExportSpecSucceeded", "Document exported as Markdown.\n{0}"),
			FText::FromString(MarkdownPath)));
	}
	else
	{
		FMessageDialog::Open(EAppMsgType::Ok, Error);
	}
	return FReply::Handled();
}

/** Keep the progress notification and worker alive only as long as their owning document window. */
struct SMDHarborWindow::FMarkdownTransfer
{
	FMDHarborMarkdownFileImport Import;
	TWeakPtr<SWindow> Host;
	TWeakPtr<SNotificationItem> Notice;
	TWeakPtr<FActiveTimerHandle> Timer;
	FString FileName;
	FString InitialDocument;
	FString InitialSheet;
	uint64 Generation = 0;
	bool bPicking = false;
	bool bPolling = false;

	/** Dismiss a pending notice even if Slate destroys the widget without a tab-close callback. */
	~FMarkdownTransfer()
	{
		if (FSlateApplication::IsInitialized())
		{
			Dismiss();
		}
	}

	/** Remove the cancellation action before displaying the final result. */
	void Dismiss(const FText& Message = FText::GetEmpty(), SNotificationItem::ECompletionState State = SNotificationItem::CS_None)
	{
		if (const TSharedPtr<SNotificationItem> Item = Notice.Pin())
		{
			if (!Message.IsEmpty())
			{
				Item->SetText(Message);
			}
			Item->SetCompletionState(State);
			Item->ExpireAndFadeout();
		}
		Notice.Reset();
	}
};

/** Snapshot the destination before the native picker can dispatch another window event. */
FReply SMDHarborWindow::ImportMarkdownFile()
{
	if (!Service || bMarkdownImportShutdown || !FSlateApplication::IsInitialized())
	{
		return FReply::Handled();
	}
	if (!MarkdownTransfer)
	{
		MarkdownTransfer = MakeShared<FMarkdownTransfer>();
	}
	const TSharedPtr<SMDHarborWindow::FMarkdownTransfer> State = MarkdownTransfer;
	if (State->bPicking || State->bPolling || State->Import.IsBusy())
	{
		return FReply::Handled();
	}
	const TSharedPtr<SWindow> Host = FSlateApplication::Get().FindWidgetWindow(AsShared());
	if (!Host)
	{
		return FReply::Handled();
	}
	IDesktopPlatform* DesktopPlatform = FDesktopPlatformModule::Get();
	if (!DesktopPlatform)
	{
		FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("ImportMarkdownNoDesktopPlatform", "Could not open the file picker."));
		return FReply::Handled();
	}

	const FString Folder = GetSelectedFolderForCreation();
	const TSharedPtr<FMDHarborService> Owner = Service;
	const uint64 Before = State->Generation;
	TArray<FString> SourcePaths;
	{
		TGuardValue<bool> Picking(State->bPicking, true);
		const bool bSelected = DesktopPlatform->OpenFileDialog(
			FSlateApplication::Get().FindBestParentWindowHandleForDialogs(AsShared()),
			LOCTEXT("ImportMarkdownDialogTitle", "Choose Markdown file to import").ToString(),
			Owner->GetRootDir(), TEXT(""), TEXT("Markdown (*.md, *.markdown)|*.md;*.markdown"),
			EFileDialogFlags::None, SourcePaths);
		if (!bSelected || SourcePaths.Num() != 1)
		{
			return FReply::Handled();
		}
	}
	if (State->Generation != Before || Service != Owner || !FSlateApplication::IsInitialized()
		|| FSlateApplication::Get().FindWidgetWindow(AsShared()) != Host)
	{
		return FReply::Handled();
	}
	const uint64 Request = BeginMarkdownImport(SourcePaths[0], Folder, Host.ToSharedRef());
	if (!Request)
	{
		return FReply::Handled();
	}
	FNotificationInfo Info(FText::Format(LOCTEXT("ImportReading", "Reading {0}…"), FText::FromString(State->FileName)));
	Info.bFireAndForget = false;
	Info.bUseThrobber = true;
	Info.bUseSuccessFailIcons = true;
	Info.ExpireDuration = 4.f;
	Info.ButtonDetails.Emplace(LOCTEXT("CancelImport", "Cancel"), LOCTEXT("CancelImportTip", "Stop reading without creating a document."),
		FSimpleDelegate::CreateSP(this, &SMDHarborWindow::CancelMarkdownImport, Request), SNotificationItem::CS_Pending);
	State->Notice = FSlateNotificationManager::Get().AddNotification(Info);
	if (const TSharedPtr<SNotificationItem> Notice = State->Notice.Pin())
	{
		Notice->SetCompletionState(SNotificationItem::CS_Pending);
	}
	State->Timer = RegisterActiveTimer(.05f, FWidgetActiveTimerDelegate::CreateSP(this, &SMDHarborWindow::PollMarkdownImport, Request));
	return FReply::Handled();
}

/** Bind one file selection to its host without retaining a widget on the worker. */
uint64 SMDHarborWindow::BeginMarkdownImport(const FString& File, const FString& Folder, const TSharedRef<SWindow>& Host)
{
	if (!Service || bMarkdownImportShutdown)
	{
		return 0;
	}
	if (!MarkdownTransfer)
	{
		MarkdownTransfer = MakeShared<FMarkdownTransfer>();
	}
	const TSharedPtr<SMDHarborWindow::FMarkdownTransfer> State = MarkdownTransfer;
	if (State->bPicking || State->bPolling || !State->Import.Start(Service.ToSharedRef(), File, Folder))
	{
		return 0;
	}
	State->Host = Host;
	State->FileName = FPaths::GetCleanFilename(File);
	State->InitialDocument = CurrentSpec.Id;
	State->InitialSheet = CurrentSheetId;
	return ++State->Generation;
}

/** Give the initiating tab exclusive permission to publish a pending read. */
EActiveTimerReturnType SMDHarborWindow::PollMarkdownImport(double CurrentTime, float DeltaTime, uint64 Generation)
{
	using EStatus = FMDHarborMarkdownFileImport::EStatus;
	const TSharedPtr<SMDHarborWindow::FMarkdownTransfer> State = MarkdownTransfer;
	if (!State || Generation != State->Generation)
	{
		return EActiveTimerReturnType::Stop;
	}
	if (State->bPolling)
	{
		return EActiveTimerReturnType::Continue;
	}
	TGuardValue<bool> Polling(State->bPolling, true);
	const TSharedPtr<FMDHarborService> Owner = Service;
	const auto HasOwner = [&]()
	{
		const TSharedPtr<SWindow> Parent = State->Host.Pin();
		return Parent && !bMarkdownImportShutdown && Generation == State->Generation && Owner && Service == Owner
			&& FSlateApplication::IsInitialized() && FSlateApplication::Get().FindWidgetWindow(AsShared()) == Parent;
	};
	FText Error;
	FMDHarborSpec Imported;
	const EStatus Status = State->Import.Poll(Owner, Imported, Error, FPlatformTime::Seconds(), HasOwner);
	if (Status == EStatus::Cancelled)
	{
		CancelMarkdownImport(Generation);
		return EActiveTimerReturnType::Stop;
	}
	if (Status == EStatus::Reading)
	{
		return EActiveTimerReturnType::Continue;
	}
	if (Status == EStatus::ConfirmSize)
	{
		const FText Question = FText::Format(LOCTEXT("ImportLargeFile",
			"{0} is {1} bytes. Opening a large document can take time and use significant memory. Continue?"),
			FText::FromString(State->FileName), FText::AsNumber(State->Import.GetPendingSize()));
		// The modal prompt pumps Slate. Recheck the request after the user responds.
		if (FMessageDialog::Open(EAppMsgType::YesNo, Question) == EAppReturnType::Yes && HasOwner() && State->Import.ConfirmSize())
		{
			return EActiveTimerReturnType::Continue;
		}
		CancelMarkdownImport(Generation);
		return EActiveTimerReturnType::Stop;
	}
	if (!HasOwner())
	{
		CancelMarkdownImport(Generation);
		return EActiveTimerReturnType::Stop;
	}
	State->Timer.Reset();
	if (Status == EStatus::Imported)
	{
		// Never navigate away from a page or an edit started during the read.
		const bool bOpen = CurrentSpec.Id == State->InitialDocument && CurrentSheetId == State->InitialSheet
			&& !IsEditingDocument(FString()) && !HasPendingPageLoad();
		RefreshSpecList();
		if (bOpen)
		{
			RequestPage({Imported.Id, FString()});
		}
		State->Dismiss(FText::Format(LOCTEXT("ImportMarkdownSucceeded", "Markdown imported as a document.\n{0}"),
			FText::FromString(Imported.Id)), SNotificationItem::CS_Success);
	}
	else if (Status == EStatus::Failed)
	{
		// Notification delivery may be disabled in the editor. Keep errors and timeouts visible.
		if (State->Notice.IsValid())
		{
			State->Dismiss(Error, SNotificationItem::CS_Fail);
		}
		else
		{
			FMessageDialog::Open(EAppMsgType::Ok, Error);
		}
	}
	else
	{
		State->Dismiss();
	}
	return EActiveTimerReturnType::Stop;
}

/** Withdraw a picker, pending read or size prompt. Stale notification buttons are harmless. */
void SMDHarborWindow::CancelMarkdownImport(uint64 Generation)
{
	const TSharedPtr<SMDHarborWindow::FMarkdownTransfer> State = MarkdownTransfer;
	if (!State || (Generation && State->Generation != Generation))
	{
		return;
	}
	++State->Generation;
	State->Import.Cancel();
	if (FSlateApplication::IsInitialized())
	{
		if (const TSharedPtr<FActiveTimerHandle> Timer = State->Timer.Pin(); Timer && !State->bPolling)
		{
			UnRegisterActiveTimer(Timer.ToSharedRef());
		}
		State->Dismiss(LOCTEXT("ImportCancelled", "Markdown import cancelled."));
	}
	State->Timer.Reset();
	State->Host.Reset();
}

/** Join any outstanding file read even if a closed tab still owns a reference to this window. */
void SMDHarborWindow::ShutdownMarkdownImport()
{
	bMarkdownImportShutdown = true;
	CancelMarkdownImport();
	MarkdownTransfer.Reset();
}

/** Import a document folder without reusing an existing document identity. */
FReply SMDHarborWindow::ImportSpecFolder()
{
	if (!Service.IsValid())
	{
		return FReply::Handled();
	}

	IDesktopPlatform* DesktopPlatform = FDesktopPlatformModule::Get();
	if (DesktopPlatform == nullptr)
	{
		FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("ImportSpecNoDesktopPlatform", "Could not open the folder picker."));
		return FReply::Handled();
	}

	FString SourceDir;
	const bool bSelected = DesktopPlatform->OpenDirectoryDialog(
		FSlateApplication::Get().FindBestParentWindowHandleForDialogs(nullptr),
		LOCTEXT("ImportSpecDialogTitle", "Choose document folder to import").ToString(),
		Service->GetRootDir(),
		SourceDir);
	if (!bSelected || SourceDir.IsEmpty())
	{
		return FReply::Handled();
	}

	FText Error;
	FMDHarborSpec ImportedSpec;
	if (!Service->ImportSpecFolder(SourceDir, GetSelectedFolderForCreation(), ImportedSpec, Error))
	{
		FMessageDialog::Open(EAppMsgType::Ok, Error);
		return FReply::Handled();
	}

	RefreshSpecList();
	SelectSpecById(ImportedSpec.Id);
	const FString TargetDir = Service->GetRootDir() / ImportedSpec.Id;
	FMessageDialog::Open(EAppMsgType::Ok, FText::Format(
		LOCTEXT("ImportSpecSucceeded", "Document folder imported.\n{0}"),
		FText::FromString(TargetDir)));
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
