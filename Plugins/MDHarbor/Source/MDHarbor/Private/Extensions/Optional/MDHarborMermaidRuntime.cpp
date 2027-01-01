/** @file Verify the local Mermaid installation before the editor loads any renderer code. */
#include "Extensions/Optional/MDHarborMermaidRuntime.h"

#include "Extensions/MDHarborExtensionRegistry.h"
#include "Markdown/MDHarborMermaid.h"
#include "HAL/FileManager.h"
#include "Integrations/MDHarborPowerShell.h"
#include "Hash/Blake3.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Storage/Loading/MDHarborTextReader.h"

#define LOCTEXT_NAMESPACE "MDHarborMermaid"

namespace MDHarborRuntimePrivate
{
	// The validated script is visible only during one synchronous, game-thread handoff.
	static FString* PendingScript = nullptr;
	static TWeakPtr<FMDHarborMermaidRuntime> Current;
	// Keep the operation alive across tab changes. A terminal result is retained only by its views.
	static TSharedPtr<FMDHarborMermaidRuntime> InFlight;

	/** Prevent rendering in an editor that cannot display a local browser. */
	static bool AllowsBrowser()
	{
		bool bBrowser = true;
		if (GConfig)
		{
			GConfig->GetBool(TEXT("Browser"), TEXT("bEnabled"), bBrowser, GEngineIni);
		}
		return WITH_CEF3 && bBrowser && !IsRunningCommandlet() && FApp::CanEverRender()
			&& !FParse::Param(FCommandLine::Get(), TEXT("nullrhi"))
			&& !FParse::Param(FCommandLine::Get(), TEXT("nocef"))
			&& !FParse::Param(FCommandLine::Get(), MDHarborMermaid::DisableFlag);
	}
}

/** A preloaded module and a lazily loaded module subscribe through the same standard startup hook. */
FSimpleMulticastDelegate& MDHarborMermaid::OnRuntimeReady()
{
	static FSimpleMulticastDelegate Signal;
	return Signal;
}

/** No caller can supply JavaScript or obtain it before the paired license and script checks succeed. */
FString MDHarborMermaid::TakeVerifiedRuntime()
{
	if (!FMDHarborMermaidRuntime::IsActivating())
	{
		return {};
	}
	FString Script;
	Swap(Script, *MDHarborRuntimePrivate::PendingScript);
	return Script;
}

/** The editor thread owns both the registration window and the verified data. */
bool FMDHarborMermaidRuntime::IsActivating()
{
	return IsInGameThread() && MDHarborRuntimePrivate::PendingScript != nullptr;
}

/** Reuse a single probe and installer across the reading and editing surfaces. */
TSharedRef<FMDHarborMermaidRuntime> FMDHarborMermaidRuntime::Acquire()
{
	check(IsInGameThread());
	if (const TSharedPtr<FMDHarborMermaidRuntime> Existing = MDHarborRuntimePrivate::Current.Pin())
	{
		if (Existing->State == EState::Ready && !FMDHarborExtensionRegistry::Supports(MDHarborMermaid::Language))
		{
			Existing->Refresh();
		}
		return Existing.ToSharedRef();
	}
	const TSharedRef<FMDHarborMermaidRuntime> Result = MakeShared<FMDHarborMermaidRuntime>();
	MDHarborRuntimePrivate::Current = Result;
	FMDHarborExtensions::OnChanged().AddSP(Result, &FMDHarborMermaidRuntime::HandlePreference);
	Result->Refresh();
	return Result;
}

/** Registry registration also publishes a change. Only the preference change needs another probe. */
void FMDHarborMermaidRuntime::HandlePreference(FName Id)
{
	if (bStopped || Id != MDHarborMermaid::ExtensionId || IsBusy())
	{
		return;
	}
	if ((State == EState::Off) == FMDHarborExtensions::IsEnabled(Id))
	{
		Refresh();
	}
	else if (State == EState::Ready && !FMDHarborExtensionRegistry::Supports(MDHarborMermaid::Language))
	{
		// The module is unloading. Retain literal source and wait for the next explicit recheck.
		Finish(EState::Disabled, LOCTEXT("PreviewUnloaded", "The Mermaid preview was unloaded. Choose Check again to reload it."));
	}
}

/** Stop the weakly shared renderer probe before its host code is unloaded. */
void FMDHarborMermaidRuntime::Shutdown()
{
	if (TSharedPtr<FMDHarborMermaidRuntime> Active = MDHarborRuntimePrivate::Current.Pin())
	{
		FMDHarborExtensions::OnChanged().RemoveAll(Active.Get());
		Active->Stop();
	}
	MDHarborRuntimePrivate::Current.Reset();
	MDHarborRuntimePrivate::InFlight.Reset();
}

/** Stop verification and polling, leaving any running installer free to finish. */
FMDHarborMermaidRuntime::~FMDHarborMermaidRuntime()
{
	// The last window can close while the installer is replacing verified files.
	Stop();
}

/** Cancel only work owned by the plugin. The installer finishes its atomic file moves independently. */
void FMDHarborMermaidRuntime::Stop()
{
	if (bStopped)
	{
		return;
	}
	bStopped = true;
	State = EState::Disabled;
	if (Ticker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
	}
	Ticker.Reset();
	Reads.Drain();
	if (Installer.IsValid())
	{
		FPlatformProcess::CloseProc(Installer);
		Installer.Reset();
	}
}

/** Poll at a low rate until the current operation completes. */
void FMDHarborMermaidRuntime::Begin(EState Next)
{
	MDHarborRuntimePrivate::InFlight = AsShared();
	State = Next;
	// The offer, preferences and read-only inspection must agree while the installer is running.
	Message = Next == EState::Installing
		? LOCTEXT("Installing", "Installing and verifying Mermaid…")
		: LOCTEXT("Checking", "Checking the local preview extension…");
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateSP(this, &FMDHarborMermaidRuntime::Poll), .05f);
	OnChanged.Broadcast();
}

/** Publish a terminal state. Poll returns false to release its ticker. */
void FMDHarborMermaidRuntime::Finish(EState Next, FText Reason)
{
	if (bStopped)
	{
		return;
	}
	Ticker.Reset();
	State = Next;
	bInstallFailed = false;
	if (Next == EState::Off)
	{
		// Disabling the extension deliberately skips the file check. Never assume a missing installation.
		Reason = LOCTEXT("PreviewOff", "Mermaid is off. Turn it on in Preferences under General and extensions to see diagrams.");
	}
	Message = MoveTemp(Reason);
	// A notification may replace the last view or start a fresh operation synchronously.
	const TSharedRef<FMDHarborMermaidRuntime> KeepAlive = AsShared();
	if (MDHarborRuntimePrivate::InFlight.Get() == this)
	{
		MDHarborRuntimePrivate::InFlight.Reset();
	}
	OnChanged.Broadcast();
}

/** Compare both files with their pinned identities before accepting any JavaScript. */
FMDHarborMermaidRuntime::EState FMDHarborMermaidRuntime::ReadRuntime(const FString& Directory, FString& Library, FText& OutError)
{
	Library.Reset();
	OutError = FText::GetEmpty();
	const FString ScriptPath = Directory / TEXT("mermaid.min.js");
	const FString LicensePath = Directory / TEXT("LICENSE");
	IFileManager& Files = IFileManager::Get();
	const bool bScript = FPaths::FileExists(ScriptPath);
	const bool bLicense = FPaths::FileExists(LicensePath);

	// Pin both files from mermaid@11.14.0. The installer independently checks npm integrity and SHA-256.
	const auto ReadVerified = [](const FString& Path, int32 Size, const FBlake3Hash& Expected, TArray<uint8>& Data)
	{
		// Bound reads by the verified size on this handle even if the path is concurrently replaced.
		const TUniquePtr<IFileHandle, TDefaultDelete<IFileHandle>> Input = FMDHarborTextReader::Open(Path);
		if (!Input || Input->Size() != Size)
		{
			return false;
		}
		Data.SetNumUninitialized(Size);
		return Input->Read(Data.GetData(), Size) && FBlake3::HashBuffer(Data.GetData(), Size) == Expected;
	};
	static const FBlake3Hash LicenseHash(TEXT("cc01a77172d0a88d13745b99de248b91c460122ad7e142e50a56bfe2633732d4"));
	static const FBlake3Hash ScriptHash(TEXT("2f3e93b547ef65e30ee334de62e3f5b25e23e5b4d7fc614ca4dfe9973eb48cc8"));
	const auto Invalid = [&OutError](const TCHAR* Name)
	{
		OutError = FText::Format(LOCTEXT("InvalidLibrary", "Mermaid 11.14.0 could not verify {0}. Move the conflicting item outside the plugin, reinstall, then choose Check again."), FText::FromString(Name));
		return EState::Invalid;
	};
	// Check directories and each expected filename before offering a repair that could never succeed.
	if (Files.IsSymlink(*Directory) || FPaths::FileExists(Directory))
	{
		return Invalid(TEXT("mermaid"));
	}
	if (Files.IsSymlink(*LicensePath) || FPaths::DirectoryExists(LicensePath))
	{
		return Invalid(TEXT("LICENSE"));
	}
	if (Files.IsSymlink(*ScriptPath) || FPaths::DirectoryExists(ScriptPath))
	{
		return Invalid(TEXT("mermaid.min.js"));
	}
	TArray<uint8> Data;
	if (bLicense && !ReadVerified(LicensePath, 1089, LicenseHash, Data))
	{
		return Invalid(TEXT("LICENSE"));
	}
	if (bScript && !ReadVerified(ScriptPath, 3164970, ScriptHash, Data))
	{
		return Invalid(TEXT("mermaid.min.js"));
	}
	if (!bScript || !bLicense)
	{
		OutError = bScript || bLicense
			? LOCTEXT("MissingLibrary", "One Mermaid file is missing. Run the installer again to restore it. The verified file will be kept.")
			: LOCTEXT("Recommend", "Mermaid 11.14.0 is not installed. Use the local cache, a .tgz file or an approved download.");
		return EState::Missing;
	}
	FFileHelper::BufferToString(Library, Data.GetData(), Data.Num());
	return EState::Ready;
}

/** Treat the runtime as data until the editor, module and both local files are available. */
void FMDHarborMermaidRuntime::Refresh()
{
	check(IsInGameThread());
	if (bStopped || IsBusy())
	{
		return;
	}
	if (!FMDHarborExtensions::IsEnabled(MDHarborMermaid::ExtensionId))
	{
		return Finish(EState::Off);
	}
	if (FMDHarborExtensionRegistry::Supports(MDHarborMermaid::Language))
	{
		return Finish(EState::Ready);
	}
	if (!MDHarborRuntimePrivate::AllowsBrowser())
	{
		return Finish(EState::Disabled, LOCTEXT("BrowserDisabled", "Mermaid needs an editor with the web browser enabled. You can still edit the diagram source."));
	}

	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(MDHarbor::ModuleName);
	if (!Plugin)
	{
		return Finish(EState::Disabled, LOCTEXT("MissingPlugin", "Cannot locate the MDHarbor plugin."));
	}
	BaseDir = FPaths::ConvertRelativePathToFull(Plugin->GetBaseDir());
	FModuleManager& Modules = FModuleManager::Get();
	if (!Modules.ModuleExists(MDHarborMermaid::ModuleName))
	{
		return Finish(EState::Disabled, LOCTEXT("MissingModule", "Build the MDHarborMermaid editor module to enable previews."));
	}
	if (!Modules.ModuleExists(TEXT("WebBrowser")))
	{
		return Finish(EState::Disabled, LOCTEXT("BrowserUnavailable", "The editor could not load its web browser. You can still edit the diagram source."));
	}

	// Do not read or hash three megabytes in a Slate construction pass.
	Reads.Submit([Directory = BaseDir / TEXT("Resources/ThirdParty/mermaid")](const std::atomic<bool>& Cancelled)
	{
		FPayload Data;
		if (!Cancelled.load())
		{
			Data.State = ReadRuntime(Directory, Data.Script, Data.Error);
		}
		return Data;
	});
	Begin(EState::Checking);
}

/** Only a deliberate button press may run this fixed local installer with the reviewed input. */
void FMDHarborMermaidRuntime::Install(const FString& Archive, bool bAllowDownload)
{
	check(IsInGameThread());
	if (bStopped || IsBusy() || State != EState::Missing || (bAllowDownload && !Archive.IsEmpty())
		|| !FMDHarborExtensions::IsEnabled(MDHarborMermaid::ExtensionId))
	{
		return;
	}
	const FString Executable = MDHarborPowerShell::FindHost();
	const FString Script = BaseDir / TEXT("Tools/Mermaid/Install-Mermaid.ps1");
	const auto Failed = [this]()
	{
		Finish(EState::Missing, LOCTEXT("InstallFailed", "Could not install Mermaid. Choose the original mermaid-11.14.0.tgz or run Install-Mermaid.bat for details."));
	};
	if (Executable.IsEmpty() || !MDHarborPowerShell::IsLocalArgument(Script)
		|| !FPaths::FileExists(Script) || IFileManager::Get().IsSymlink(*Script))
	{
		return Failed();
	}

	FString Arguments = MDHarborPowerShell::ScriptArguments(Executable, Script);
	if (Archive.IsEmpty())
	{
		Arguments += bAllowDownload ? TEXT(" -AllowDownload") : TEXT(" -FromCache");
	}
	else
	{
		if (!MDHarborPowerShell::IsLocalArgument(Archive) || FPaths::GetExtension(Archive) != TEXT("tgz"))
		{
			return Failed();
		}
		Arguments += FString::Printf(TEXT(" -ArchivePath \"%s\""), *Archive);
	}
	Installer = FPlatformProcess::CreateProc(*Executable, *Arguments, false, true, true, nullptr, 0, *BaseDir, nullptr);
	if (!Installer.IsValid())
	{
		return Failed();
	}
	Begin(EState::Installing);
}

/** The installer exit code is insufficient by itself. Recheck the actual pair before loading the module. */
bool FMDHarborMermaidRuntime::Poll(float)
{
	check(IsInGameThread());
	if (bStopped)
	{
		return false;
	}
	if (State == EState::Installing)
	{
		if (FPlatformProcess::IsProcRunning(Installer))
		{
			return true;
		}
		int32 Code = INDEX_NONE;
		const bool bInstalled = FPlatformProcess::GetProcReturnCode(Installer, &Code) && Code == 0;
		FPlatformProcess::CloseProc(Installer);
		Installer.Reset();
		Ticker.Reset();
		// Even on failure a parallel installer may have completed, or a conflicting file may have appeared.
		bInstallFailed = !bInstalled;
		Refresh();
		return false;
	}

	FPayload Data;
	if (!Reads.Poll(Data))
	{
		return Reads.HasWork();
	}
	if (!FMDHarborExtensions::IsEnabled(MDHarborMermaid::ExtensionId))
	{
		Finish(EState::Off);
		return false;
	}
	if (Data.State != EState::Ready)
	{
		if (bInstallFailed && Data.State == EState::Missing)
		{
			Data.Error = LOCTEXT("InstallFailed", "Could not install Mermaid. Choose the original mermaid-11.14.0.tgz or run Install-Mermaid.bat for details.");
		}
		Finish(Data.State, MoveTemp(Data.Error));
		return false;
	}

	// Load only the compiled-in module name. A preloaded module already has its listener installed.
	if (MDHarborRuntimePrivate::AllowsBrowser()
		&& FModuleManager::LoadModulePtr<IModuleInterface>(MDHarborMermaid::ModuleName))
	{
		TGuardValue<FString*> Guard(MDHarborRuntimePrivate::PendingScript, &Data.Script);
		MDHarborMermaid::OnRuntimeReady().Broadcast();
	}
	if (FMDHarborExtensionRegistry::Supports(MDHarborMermaid::Language))
	{
		Finish(EState::Ready);
	}
	else
	{
		if (Data.Error.IsEmpty())
		{
			Data.Error = LOCTEXT("BrowserUnavailable", "The editor could not load its web browser. You can still edit the diagram source.");
		}
		Finish(EState::Disabled, MoveTemp(Data.Error));
	}
	return false;
}

#undef LOCTEXT_NAMESPACE
