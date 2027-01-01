/** @file Locate source-control clients independently of document text and project configuration. */
#pragma once

#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

#if PLATFORM_WINDOWS
#include "HAL/PlatformMisc.h"
#include "Windows/WindowsHWrapper.h"
#endif

namespace MDHarborLocalClient
{
	/** Reject remote paths and links through any parent directory of the executable. */
	inline bool IsLocalClient(const FString& Client)
	{
		if (Client.IsEmpty() || FPaths::IsRelative(Client) || Client.StartsWith(TEXT("//")) || Client.StartsWith(TEXT("\\\\")))
		{
			return false;
		}
#if PLATFORM_WINDOWS
		if (Client.Len() < 3 || Client[1] != TEXT(':') || ::GetDriveTypeW(*(Client.Left(2) + TEXT("\\"))) != DRIVE_FIXED)
		{
			return false;
		}
#endif
		IFileManager& Files = IFileManager::Get();
		for (FString Path = Client; Path.Len() > 2; Path = FPaths::GetPath(Path))
		{
			if (Files.IsSymlink(*Path))
			{
				return false;
			}
		}
		return Files.FileExists(*Client);
	}

	/** Try system installs only. Avoid both PATH lookup and the developer-tools launcher on macOS. */
	inline FString Find(const TArray<FString>& WindowsInstalls, const TCHAR* LinuxInstall)
	{
#if PLATFORM_WINDOWS
		constexpr const TCHAR* Key = TEXT("SOFTWARE\\Microsoft\\Windows\\CurrentVersion");
		// QueryRegKey can read the WOW64 view first. ProgramW6432Dir still identifies the native installation there.
		for (const TCHAR* Value : {TEXT("ProgramW6432Dir"), TEXT("ProgramFilesDir"), TEXT("ProgramFilesDir (x86)")})
		{
			FString Base;
			if (!FPlatformMisc::QueryRegKey(HKEY_LOCAL_MACHINE, Key, Value, Base))
			{
				continue;
			}
			FPaths::NormalizeDirectoryName(Base);
			for (const FString& Relative : WindowsInstalls)
			{
				const FString Client = Base / Relative;
				if (IsLocalClient(Client))
				{
					return Client;
				}
			}
		}
#elif PLATFORM_LINUX
		if (IsLocalClient(LinuxInstall))
		{
			return LinuxInstall;
		}
#endif
		return {};
	}
}
