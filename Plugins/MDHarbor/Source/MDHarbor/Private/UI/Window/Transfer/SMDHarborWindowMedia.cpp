/** @file Stage media attachments and route Markdown links to documents, assets and files. */
#include "UI/Window/SMDHarborWindow.h"

#include "DesktopPlatformModule.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "GenericPlatform/GenericWindow.h"
#include "HAL/PlatformProcess.h"
#include "IDesktopPlatform.h"
#include "Integrations/MDHarborMediaFiles.h"
#include "Integrations/References/MDHarborReference.h"
#include "Markdown/Links/MDHarborWebLink.h"
#include "Markdown/MDHarborMarkdownSyntax.h"
#include "Misc/Paths.h"
#include "Storage/Drafts/MDHarborDraftFiles.h"
#include "Storage/Library/MDHarborStorageLayout.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SWindow.h"

#define LOCTEXT_NAMESPACE "SMDHarborWindow"

namespace MDHarborWindowPrivate
{
	/** Extract the trimmed payload of a recognized document or asset scheme. */
	static bool TryStripScheme(const FString& Target, const FString& Scheme, FString& OutPayload)
	{
		FString CleanTarget = Target.TrimStartAndEnd();
		if (!CleanTarget.StartsWith(Scheme, ESearchCase::IgnoreCase))
		{
			return false;
		}
		OutPayload = CleanTarget.Mid(Scheme.Len()).TrimStartAndEnd();
		return true;
	}

	/** Restrict browser navigation to HTTP and HTTPS links. */
	static bool IsExternalLinkTarget(const FString& Target)
	{
		return !MDHarborWebLink::Host(Target).IsEmpty();
	}

	/** Escape square brackets and newlines in image descriptions. */
	static FString EscapeMarkdownImageLabel(const FString& Label)
	{
		FString Result = Label;
		Result.ReplaceInline(TEXT("\\"), TEXT("\\\\"), ESearchCase::CaseSensitive);
		Result.ReplaceInline(TEXT("["), TEXT("\\["), ESearchCase::CaseSensitive);
		Result.ReplaceInline(TEXT("]"), TEXT("\\]"), ESearchCase::CaseSensitive);
		Result.ReplaceInline(TEXT("\r\n"), TEXT(" "), ESearchCase::CaseSensitive);
		Result.ReplaceInline(TEXT("\n"), TEXT(" "), ESearchCase::CaseSensitive);
		return Result;
	}

	/** Quote paths with spaces and escape the surrounding angle bracket syntax. */
	static FString FormatMarkdownLinkDestination(const FString& Target)
	{
		FString Result = Target.TrimStartAndEnd();
		Result.ReplaceInline(TEXT("\\"), TEXT("/"), ESearchCase::CaseSensitive);
		Result.ReplaceInline(TEXT("<"), TEXT("%3C"), ESearchCase::CaseSensitive);
		Result.ReplaceInline(TEXT(">"), TEXT("%3E"), ESearchCase::CaseSensitive);
		return FString::Printf(TEXT("<%s>"), *Result);
	}

	/** Compose the Markdown inserted for a successfully staged image. */
	static FString FormatMarkdownImageSnippet(const FString& Label, const FString& Target)
	{
		return FString::Printf(TEXT("![%s](%s)"),
			*EscapeMarkdownImageLabel(Label),
			*FormatMarkdownLinkDestination(Target));
	}
}

/** Open the image chooser and return Markdown snippets for successfully staged media. */
TArray<FString> SMDHarborWindow::ChooseImageFilesForMarkdown()
{
	TArray<FString> ImageSnippets;
	if (!bHasCurrentSpec || !Service.IsValid() || !bIsEditing)
	{
		return ImageSnippets;
	}

	IDesktopPlatform* DesktopPlatform = FDesktopPlatformModule::Get();
	if (DesktopPlatform == nullptr)
	{
		return ImageSnippets;
	}

	void* ParentWindowHandle = nullptr;
	TSharedPtr<SWindow> ParentWindow = FSlateApplication::Get().FindWidgetWindow(AsShared());
	if (ParentWindow.IsValid() && ParentWindow->GetNativeWindow().IsValid())
	{
		ParentWindowHandle = ParentWindow->GetNativeWindow()->GetOSWindowHandle();
	}

	TArray<FString> SelectedImageFiles;
	const bool bOpened = DesktopPlatform->OpenFileDialog(
		ParentWindowHandle,
		NSLOCTEXT("MDHarbor", "ChooseImage", "Choose image").ToString(),
		FPaths::ProjectDir(),
		TEXT(""),
		NSLOCTEXT("MDHarbor", "ImageFiles", "Images").ToString() + TEXT("|*.png;*.jpg;*.jpeg;*.webp;*.gif"),
		EFileDialogFlags::Multiple,
		SelectedImageFiles);

	return bOpened ? ImportImageFilesForMarkdown(SelectedImageFiles) : ImageSnippets;
}

/** Stage dropped or pasted images without accepting video input. */
TArray<FString> SMDHarborWindow::ImportImageFilesForMarkdown(const TArray<FString>& ImageFiles)
{
	return ImportMediaForMarkdown(ImageFiles, false);
}

/** Stage supported local media as draft attachments and report skipped files. */
TArray<FString> SMDHarborWindow::ImportMediaForMarkdown(const TArray<FString>& Files, bool bIncludeVideo)
{
	TArray<FString> Snippets;
	if (!bHasCurrentSpec || !Service || !bIsEditing || bSheetLoadFailed)
	{
		return Snippets;
	}

	for (FString Source : Files)
	{
		FPaths::NormalizeFilename(Source);
		const bool bVideo = bIncludeVideo && MDHarborMediaFiles::IsVideo(Source);
		if (!bVideo && !MDHarborMediaFiles::IsImage(Source))
		{
			continue;
		}

		FString Target;
		FString Name;
		if (!Service->StageDraftAttachment(CurrentSpec.Id, Source, Target, Name))
		{
			continue;
		}
		CurrentDraftAttachments.AddUnique(Target);
		if (bVideo)
		{
			Snippets.Add(FString::Printf(TEXT("<video controls src=\"%s\" title=\"%s\" width=\"100%%\" style=\"max-width:100%%;\"></video>"),
				*Target, *FPaths::GetBaseFilename(Name)));
		}
		else
		{
			Snippets.Add(MDHarborWindowPrivate::FormatMarkdownImageSnippet(FPaths::GetBaseFilename(Name), Target));
		}
	}

	if (Snippets.Num() < Files.Num())
	{
		FNotificationInfo Info(FText::Format(LOCTEXT("SkippedAttachments", "Files not attached: {0}. Check the format and read permissions."),
			FText::AsNumber(Files.Num() - Snippets.Num())));
		Info.bUseSuccessFailIcons = false;
		Info.ExpireDuration = 4.f;
		FSlateNotificationManager::Get().AddNotification(Info);
	}
	return Snippets;
}

/** Insert staged media at the drop location when an editor is available. */
void SMDHarborWindow::HandleImageFilesDropped(const TArray<FString>& ImageFiles, int32 InsertAt)
{
	if (!SheetEditor)
	{
		return;
	}
	const TArray<FString> Snippets = ImportMediaForMarkdown(ImageFiles, true);
	if (!Snippets.IsEmpty())
	{
		SheetEditor->InsertDroppedMedia(FString::Join(Snippets, TEXT("\n\n")), InsertAt);
	}
}

/** Dispatch document, sheet, asset, web and file links to the matching open action. */
void SMDHarborWindow::OpenMarkdownLinkTarget(const FString& Target)
{
	if (!Service.IsValid())
	{
		return;
	}

	FString Payload;
	if (MDHarborWindowPrivate::TryStripScheme(Target, TEXT("ueasset:"), Payload))
	{
		const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Payload);
		if (Reference && (Reference->IsNative() || Reference->Kind != EMDHarborReferenceKind::Object))
		{
			ShowReferenceDetails(*Reference);
		}
		else
		{
			OpenAsset(Payload);
		}
		return;
	}
	const FString Address = Target.TrimStartAndEnd();
	if (const int32 Prefix = MDHarborSyntax::SpecLength(Address))
	{
		OpenSpecReference(Address.Mid(Prefix).TrimStartAndEnd());
		return;
	}
	if (const int32 Prefix = MDHarborSyntax::SheetLength(Address))
	{
		Payload = Address.Mid(Prefix).TrimStartAndEnd();
		int32 SeparatorIndex = INDEX_NONE;
		if (Payload.FindLastChar(TEXT('/'), SeparatorIndex) && SeparatorIndex > 0)
		{
			OpenSpecReference(Payload.Left(SeparatorIndex), Payload.Mid(SeparatorIndex + 1));
		}
		return;
	}
	if (MDHarborWindowPrivate::IsExternalLinkTarget(Target))
	{
		FPlatformProcess::LaunchURL(*Target, nullptr, nullptr);
		return;
	}

	const FString ResolvedFilePath = MDHarborDraftFiles::IsCellImageTarget(Target) ? ResolveActiveDraftImage(Target)
		: Service->ResolveMarkdownTargetToFile(CurrentSpec.Id, CurrentSheetId, GetCurrentSheetBaseDir(), Target);
	if (!ResolvedFilePath.IsEmpty())
	{
		FPlatformProcess::LaunchFileInDefaultExternalApplication(*ResolvedFilePath);
	}
}

/** Reveal asset and file locations while preserving normal page and web navigation. */
void SMDHarborWindow::BrowseMarkdownLinkTarget(const FString& Target)
{
	if (!Service.IsValid())
	{
		return;
	}

	FString Payload;
	if (MDHarborWindowPrivate::TryStripScheme(Target, TEXT("ueasset:"), Payload))
	{
		const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Payload);
		if (Reference && Reference->IsNative())
		{
			ShowReferenceDetails(*Reference);
		}
		else
		{
			BrowseAsset(Reference ? Reference->Path : Payload);
		}
		return;
	}
	const FString Address = Target.TrimStartAndEnd();
	if (const int32 Prefix = MDHarborSyntax::SpecLength(Address))
	{
		OpenSpecReference(Address.Mid(Prefix).TrimStartAndEnd());
		return;
	}
	if (const int32 Prefix = MDHarborSyntax::SheetLength(Address))
	{
		Payload = Address.Mid(Prefix).TrimStartAndEnd();
		int32 SeparatorIndex = INDEX_NONE;
		if (Payload.FindLastChar(TEXT('/'), SeparatorIndex) && SeparatorIndex > 0)
		{
			OpenSpecReference(Payload.Left(SeparatorIndex), Payload.Mid(SeparatorIndex + 1));
		}
		return;
	}
	if (MDHarborWindowPrivate::IsExternalLinkTarget(Target))
	{
		FPlatformProcess::LaunchURL(*Target, nullptr, nullptr);
		return;
	}

	const FString ResolvedFilePath = MDHarborDraftFiles::IsCellImageTarget(Target) ? ResolveActiveDraftImage(Target)
		: Service->ResolveMarkdownTargetToFile(CurrentSpec.Id, CurrentSheetId, GetCurrentSheetBaseDir(), Target);
	if (!ResolvedFilePath.IsEmpty())
	{
		FPlatformProcess::ExploreFolder(*ResolvedFilePath);
	}
}

/** Resolve the document token before navigating to an optional sheet. */
bool SMDHarborWindow::OpenSpecReference(const FString& SpecToken, const FString& SheetToken)
{
	FString ResolvedSpecId;
	if (!ResolveSpecToken(SpecToken, ResolvedSpecId))
	{
		return false;
	}

	return NavigateToPage({ResolvedSpecId, SheetToken, INDEX_NONE, bIsEditing && ResolvedSpecId == CurrentSpec.Id}, true);
}

/** Match a document token against storage, then look up its ID or title in the cached library. */
bool SMDHarborWindow::ResolveSpecToken(const FString& SpecToken, FString& OutSpecId) const
{
	if (!Service.IsValid())
	{
		return false;
	}

	FString CleanSpecToken = SpecToken.TrimStartAndEnd();
	if (CleanSpecToken.IsEmpty())
	{
		return false;
	}

	FMDHarborSpec LoadedSpec;
	if (Service->LoadSpec(CleanSpecToken, LoadedSpec))
	{
		OutSpecId = LoadedSpec.Id;
		return true;
	}

	FString MatchingId;
	for (const TSharedPtr<FMDHarborSpecSummary>& Summary : AllSpecRows)
	{
		if (Summary.IsValid()
			&& (Summary->Id.Equals(CleanSpecToken, ESearchCase::IgnoreCase)
				|| Summary->Title.Equals(CleanSpecToken, ESearchCase::IgnoreCase)))
		{
			if (!MatchingId.IsEmpty() && MatchingId != Summary->Id)
			{
				return false;
			}
			MatchingId = Summary->Id;
		}
	}
	OutSpecId = MoveTemp(MatchingId);
	return !OutSpecId.IsEmpty();
}

/** Resolve the sheet directory for relative Markdown references. */
FString SMDHarborWindow::GetCurrentSheetBaseDir() const
{
	if (!bHasCurrentSpec || !Service.IsValid())
	{
		return FString();
	}

	const FMDHarborSheet* Sheet = FindSheetById(CurrentSheetId);
	if (Sheet == nullptr)
	{
		return Service->GetRootDir();
	}

	return FPaths::GetPath(FPaths::Combine(Service->GetRootDir(), CurrentSpec.Id, Sheet->Path));
}

/** Follow a document link through the regular navigation path. */
void SMDHarborWindow::OpenLinkedSpec(const FString& SpecId)
{
	SelectSpecById(SpecId);
}

/** Exclude staged draft attachments before validating a Markdown target. */
bool SMDHarborWindow::IsMarkdownLinkTargetBroken(const FString& Target) const
{
	if (!bHasCurrentSpec || !Service.IsValid())
	{
		return false;
	}

	if (MDHarborStorageLayout::ContainsDraftPath(Target))
	{
		return !IsDraftAttachmentTarget(Target);
	}
	return Service->IsLinkTargetBroken(CurrentSpec.Id, CurrentSheetId, GetCurrentSheetBaseDir(), Target, nullptr,
		FMDHarborService::EReferenceCheck::Display);
}

/** Check whether a link resolves to a staged attachment in the active draft. */
bool SMDHarborWindow::IsDraftAttachmentTarget(const FString& Target) const
{
	if (!MDHarborStorageLayout::ContainsDraftPath(Target))
	{
		return false;
	}
	if (MDHarborMediaFiles::IsVideo(Target))
	{
		return CurrentDraftAttachments.ContainsByPredicate([&](const FString& Path) { return Target.Equals(Path, ESearchCase::CaseSensitive); });
	}
	return !ResolveActiveDraftImage(Target).IsEmpty();
}

/** A matching filename or a path with a different query is not an active attachment. */
FString SMDHarborWindow::ResolveActiveDraftImage(const FString& Target) const
{
	if (!bHasCurrentSpec || !bIsEditing || bSheetLoadFailed || CurrentSheetId.IsEmpty() || !Service)
	{
		return {};
	}
	return Service->ResolveDraftImage(CurrentSpec.Id, Target, CurrentDraftAttachments, AttachmentHistory);
}

#undef LOCTEXT_NAMESPACE
