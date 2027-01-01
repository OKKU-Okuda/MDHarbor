/** @file Exercise Microsoft IME on fixed phrases in an explicitly requested Windows test. */
#include "Editing/Windows/MDHarborJapaneseInput.h"

#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS

#include "Async/Async.h"
#include "Misc/ScopeExit.h"
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
THIRD_PARTY_INCLUDES_START
// The Windows SDK declares the IME identifiers but uuid.lib omits them. Limit
// their definitions to this header so a unity build keeps its normal GUID policy.
#pragma push_macro("INITGUID")
#pragma push_macro("DEFINE_GUID")
#include <initguid.h>
#include <msime.h>
#pragma pop_macro("DEFINE_GUID")
#pragma pop_macro("INITGUID")
THIRD_PARTY_INCLUDES_END
#include "Windows/HideWindowsPlatformTypes.h"

namespace MDHarborJapaneseInput
{
	/** Use the formatter's first result only. Never log candidates, inspect dictionaries or retain alternative results. */
	static void Convert(IFELanguage& Language, const FString& Input, const FString& Expected, TArray<FConversion>& Out)
	{
		MORRSLT* Data = nullptr;
		const HRESULT Result = Language.GetJMorphResult(FELANG_REQ_CONV, FELANG_CMODE_BESTFIRST,
			Input.Len(), *Input, nullptr, &Data);
		if (!Data)
		{
			return;
		}
		ON_SCOPE_EXIT { ::CoTaskMemFree(Data); };
		if (FAILED(Result) || !Data->pwchOutput || Data->cchOutput != Expected.Len())
		{
			return;
		}
		const FString Converted(Data->cchOutput, Data->pwchOutput);
		if (Converted.Equals(Expected, ESearchCase::CaseSensitive))
		{
			Out.Add({Input, Converted});
		}
	}

	/** Keep COM initialization and release on one worker and keep Slate on the game thread. */
	TArray<FConversion> Generate()
	{
		return Async(EAsyncExecution::Thread, []()
		{
			TArray<FConversion> Samples;
			if (FAILED(::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE)))
			{
				return Samples;
			}
			ON_SCOPE_EXIT { ::CoUninitialize(); };

			IFELanguage* Language = nullptr;
			if (FAILED(::CoCreateInstance(CLSID_VERSION_DEPENDENT_MSIME_JAPANESE, nullptr, CLSCTX_INPROC_SERVER,
				IID_IFELanguage, reinterpret_cast<void**>(&Language))) || !Language)
			{
				return Samples;
			}
			ON_SCOPE_EXIT { Language->Release(); };
			if (FAILED(Language->Open()))
			{
				return Samples;
			}
			ON_SCOPE_EXIT { Language->Close(); };

			// Candidate order can vary between installations. Only known pairs may leave the worker.
			Convert(*Language, TEXT("にほんご"), TEXT("日本語"), Samples);
			Convert(*Language, TEXT("ひょうのへんしゅう"), TEXT("表の編集"), Samples);
			Convert(*Language, TEXT("せいぞうこうてい"), TEXT("製造工程"), Samples);
			Convert(*Language, TEXT("せっけいしようしょ"), TEXT("設計仕様書"), Samples);
			Convert(*Language, TEXT("へんかんちゅう"), TEXT("変換中"), Samples);
			return Samples;
		}).Get();
	}
}

#endif
