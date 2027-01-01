/** @file MDHarborPowerShell.cpp
 * Resolve installed system hosts without a shell, profile, project configuration or PATH search.
 */
#include "Integrations/MDHarborPowerShell.h"

#include "Misc/Paths.h"

#if PLATFORM_WINDOWS
#include "HAL/PlatformMisc.h"
#include "Windows/WindowsHWrapper.h"
#endif

namespace MDHarborPowerShell
{
	/** Resolve a known PowerShell installation without searching the project or the current directory. */
	FString FindHost()
	{
		TArray<FString> Candidates;
#if PLATFORM_WINDOWS
		// Project launchers can override environment variables. Query Windows for its trusted roots.
		TCHAR Directory[512]{};
		const uint32 Count = ::GetSystemDirectoryW(Directory, UE_ARRAY_COUNT(Directory));
		if (Count > 0 && Count < UE_ARRAY_COUNT(Directory))
		{
			FString Base(Directory);
			FPaths::NormalizeDirectoryName(Base);
			Candidates.Add(Base / TEXT("WindowsPowerShell/v1.0/powershell.exe"));
		}
		FString ProgramFiles;
		if (FPlatformMisc::QueryRegKey(HKEY_LOCAL_MACHINE, TEXT("SOFTWARE\\Microsoft\\Windows\\CurrentVersion"),
			TEXT("ProgramFilesDir"), ProgramFiles))
		{
			FPaths::NormalizeDirectoryName(ProgramFiles);
			Candidates.Add(ProgramFiles / TEXT("PowerShell/7/pwsh.exe"));
		}
#else
		Candidates = { TEXT("/usr/bin/pwsh"), TEXT("/usr/local/bin/pwsh"), TEXT("/opt/homebrew/bin/pwsh") };
#endif
		for (const FString& Item : Candidates)
		{
#if PLATFORM_WINDOWS
			// A missing installation root must never fall back to the working folder or a network share.
			if (Item.Len() < 3 || !FChar::IsAlpha(Item[0]) || Item[1] != TCHAR(':') || Item[2] != TCHAR('/')
				|| ::GetDriveTypeW(*(Item.Left(2) + TEXT("\\"))) != DRIVE_FIXED)
			{
				continue;
			}
#endif
			if (!FPaths::IsRelative(Item) && FPaths::FileExists(Item))
			{
				return Item;
			}
		}
		return {};
	}

	/** Accept a single local path argument. CreateProc receives no shell command or document text. */
	bool IsLocalArgument(const FString& Path)
	{
		return !Path.IsEmpty() && !FPaths::IsRelative(Path) && !Path.StartsWith(TEXT("//"))
			&& !Path.StartsWith(TEXT("\\\\")) && !Path.Contains(TEXT("\""))
			&& !Path.Contains(TEXT("\n")) && !Path.Contains(TEXT("\r"));
	}

	/** Keep signature checks on downloaded scripts and respect managed execution policies. */
	FString ScriptArguments(const FString& Executable, const FString& Script)
	{
		check(IsLocalArgument(Script));
		FString Arguments = TEXT("-NoLogo -NoProfile -NonInteractive");
#if PLATFORM_WINDOWS
		if (Executable.EndsWith(TEXT("/powershell.exe")))
		{
			Arguments += TEXT(" -ExecutionPolicy RemoteSigned");
		}
#endif
		Arguments += FString::Printf(TEXT(" -File \"%s\""), *Script);
		return Arguments;
	}
}
