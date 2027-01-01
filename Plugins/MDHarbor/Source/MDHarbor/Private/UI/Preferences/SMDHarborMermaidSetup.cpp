/** @file Explicit installation choices for the optional Mermaid extension. */
#include "UI/Preferences/SMDHarborPreferences.h"
#include "UI/Theme/MDHarborTextMetrics.h"

#include "DesktopPlatformModule.h"
#include "Extensions/Optional/MDHarborMermaidRuntime.h"
#include "Framework/Application/SlateApplication.h"
#include "IDesktopPlatform.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborMermaid"

/** Display a single source of verification state. A conflicting file is never offered an overwrite. */
TSharedRef<SWidget> SMDHarborPreferences::BuildMermaidSetup()
{
	using EState = FMDHarborMermaidRuntime::EState;
	using EIcon = EMDHarborIcon;
	namespace Style = MDHarborStyle;
	const FMDHarborMermaidRuntime::EState State = Runtime->GetState();
	FText Message = Runtime->GetMessage();
	if (State == EState::Ready)
	{
		Message = LOCTEXT("Ready", "Mermaid 11.14.0 is ready. Use /mermaid or a mermaid or mmd code block.");
	}
	const TSharedRef<SVerticalBox> Group = SNew(SVerticalBox);
	Group->AddSlot().AutoHeight()
	[
		SNew(STextBlock).Text(Message).AutoWrapText(true).LineHeightPercentage(MDHarborTextMetrics::LineHeight(130)).Font(Style::Font(10))
		.ColorAndOpacity(State == EState::Ready ? Style::Saved : State == EState::Invalid ? Style::Danger : Style::Text)
	];
	if (Runtime->IsBusy() || State == EState::Ready || State == EState::Off)
	{
		return Group;
	}

	const TSharedRef<SWrapBox> Actions = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6, 6));
	if (State == EState::Missing)
	{
		Actions->AddSlot()
		[
			SNew(SMDHarborButton).Tag(TEXT("MDHarbor.GetMermaid")).Icon(EIcon::Download)
			.Text(LOCTEXT("Install", "Install Mermaid…")).Tone(EMDHarborTone::Primary)
			.ToolTipText(LOCTEXT("DownloadTip", "Check the local npm cache first. Ask before allowing a download from registry.npmjs.org."))
			.OnClicked(this, &SMDHarborPreferences::InstallMermaid, false, true)
		];
		Actions->AddSlot()
		[
			SNew(SMDHarborButton).Tag(TEXT("MDHarbor.InstallMermaid")).Icon(EIcon::Folder)
			.Text(LOCTEXT("InstallCache", "Install from cache")).Tone(EMDHarborTone::Neutral)
			.OnClicked(this, &SMDHarborPreferences::InstallMermaid, false, false)
		];
		Actions->AddSlot()
		[
			SNew(SMDHarborButton).Tag(TEXT("MDHarbor.ChooseMermaid")).Icon(EIcon::Upload)
			.Text(LOCTEXT("ChooseArchive", "Choose .tgz…")).Tone(EMDHarborTone::Neutral)
			.OnClicked(this, &SMDHarborPreferences::InstallMermaid, true, false)
		];
	}
	Actions->AddSlot()
	[
		SNew(SMDHarborButton).Tag(TEXT("MDHarbor.RecheckMermaid")).Icon(EIcon::Refresh)
		.Text(LOCTEXT("Recheck", "Check again")).OnClicked(FOnClicked::CreateSPLambda(this, [this]()
		{
			Runtime->Refresh();
			return FReply::Handled();
		}))
	];
	Group->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[Actions];
	return Group;
}

/** No implicit network requests on page open, content import, verification, cache or file selection. */
FReply SMDHarborPreferences::InstallMermaid(bool bChooseFile, bool bAllowDownload)
{
	if (Runtime->IsBusy() || (bChooseFile && bAllowDownload))
	{
		return FReply::Handled();
	}
	if (bAllowDownload && FMessageDialog::Open(EAppMsgType::YesNo, EAppReturnType::No,
		LOCTEXT("ApproveDownload", "Install Mermaid 11.14.0? If the local cache is empty, download the pinned package from registry.npmjs.org (about 16 MB). The installer checks the archive and both files before use. No document text is sent.")) != EAppReturnType::Yes)
	{
		return FReply::Handled();
	}

	FString Path;
	if (bChooseFile)
	{
		IDesktopPlatform* Desktop = FDesktopPlatformModule::Get();
		TArray<FString> Paths;
		if (!Desktop || !Desktop->OpenFileDialog(FSlateApplication::Get().FindBestParentWindowHandleForDialogs(AsShared()),
			LOCTEXT("ChoosePackage", "Choose the Mermaid 11.14.0 npm package").ToString(), FString(), FString(),
			TEXT("mermaid-11.14.0.tgz|*.tgz"), EFileDialogFlags::None, Paths) || Paths.Num() != 1)
		{
			return FReply::Handled();
		}
		Path = FPaths::ConvertRelativePathToFull(Paths[0]);
	}
	Runtime->Install(Path, bAllowDownload);
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
