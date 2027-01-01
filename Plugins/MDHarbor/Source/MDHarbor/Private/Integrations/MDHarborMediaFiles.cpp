/** @file MDHarborMediaFiles.cpp
 * Collect copied file paths for the same attachment workflow used by drag and drop.
 */
#include "Integrations/MDHarborMediaFiles.h"

#if PLATFORM_WINDOWS
#include "Misc/ScopeExit.h"
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
THIRD_PARTY_INCLUDES_START
#include <shellapi.h>
THIRD_PARTY_INCLUDES_END
#include "Windows/HideWindowsPlatformTypes.h"
#endif

/** Return supported shell file entries in their original clipboard order. */
TArray<FString> MDHarborMediaFiles::GetCopiedFiles()
{
	TArray<FString> Files;
#if PLATFORM_WINDOWS
	if (!::IsClipboardFormatAvailable(CF_HDROP) || !::OpenClipboard(nullptr))
	{
		return Files;
	}
	ON_SCOPE_EXIT { ::CloseClipboard(); };

	// The clipboard owns the drop handle. Copy only the file names while it is open.
	const HDROP Drop = static_cast<HDROP>(::GetClipboardData(CF_HDROP));
	if (!Drop)
	{
		return Files;
	}

	// The sentinel index returns the number of entries in the shell file list.
	const uint32 Count = ::DragQueryFileW(Drop, 0xffffffff, nullptr, 0);
	TArray<WCHAR> Path;
	for (uint32 Index = 0; Index < Count; ++Index)
	{
		const uint32 Length = ::DragQueryFileW(Drop, Index, nullptr, 0);
		if (Length == 0 || Length >= 32768)
		{
			continue;
		}

		// DragQueryFileW excludes the terminator from its reported length.
		Path.SetNumUninitialized(int32(Length) + 1);
		if (::DragQueryFileW(Drop, Index, Path.GetData(), Path.Num()) != Length)
		{
			continue;
		}

		FString File(Length, Path.GetData());
		if (IsSupported(File))
		{
			Files.Add(MoveTemp(File));
		}
	}
#endif
	return Files;
}
