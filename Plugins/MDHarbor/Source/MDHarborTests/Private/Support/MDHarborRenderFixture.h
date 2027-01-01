/** @file Opt-in rendering of purpose-built Slate test windows only. */
#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Support/MDHarborCaptureQueue.h"
#include "Support/MDHarborTestsLog.h"
#include "Widgets/SWindow.h"

namespace MDHarborRenderTests
{
	/** Confirm that Chromium's next texture has arrived after its DOM acknowledgement. */
	inline bool DiagramPixels(const TSharedRef<SWidget>& Widget, uint32& Surface, const FIntRect& Crop = FIntRect())
	{
		TArray<FColor> Pixels;
		FIntVector Size;
		if (!FSlateApplication::Get().TakeScreenshot(Widget, Crop, Pixels, Size)
			|| Size.X < 100 || Size.Y < 100 || Pixels.Num() != Size.X * Size.Y)
		{
			return false;
		}
		// Ignore the header and the outer border. The dark canvas and a blank texture
		// contain no bright ink in this area. A rendered decision contains several nodes.
		int32 Ink = 0;
		for (int32 Row = FMath::Max(55, Size.Y / 5); Row < Size.Y * 9 / 10; Row += 2)
		{
			for (int32 Col = Size.X / 10; Col < Size.X * 9 / 10; Col += 2)
			{
				const FColor& Pixel = Pixels[Row * Size.X + Col];
				if (FMath::Max3(Pixel.R, Pixel.G, Pixel.B) > 124 && ++Ink >= 60)
				{
					// A DOM acknowledgement can precede Chromium's next texture by one frame.
					// Compare the canvas only. The status badge changes before the diagram.
					const int32 Begin = Size.Y / 4 * Size.X;
					Surface = FCrc::MemCrc32(Pixels.GetData() + Begin, (Size.Y / 2) * Size.X * sizeof(FColor));
					return true;
				}
			}
		}
		return false;
	}

	/** Keep each run isolated and never write an image without an explicit fixture flag. */
	inline bool BeginCapture(FString& Folder, const TCHAR* Name)
	{
		Folder.Reset();
		if (!FParse::Param(FCommandLine::Get(), TEXT("MDHarborCaptureFixtures")))
		{
			return true;
		}
		const FString Id = FGuid::NewGuid().ToString(EGuidFormats::Digits);
		Folder = FPaths::Combine(FPlatformProcess::UserTempDir(), TEXT("MDHarborFixtures"), Id);
		if (!IFileManager::Get().MakeDirectory(*Folder, true))
		{
			return false;
		}
		UE_LOG(LogMDHarborTests, Display, TEXT("MDH %s %s"), Name, *Id);
		return true;
	}

	/** Capture only windows created by this test. No operating system screenshot or clipboard is involved. */
	inline bool Draw(const TSharedRef<SWindow>& Window, const FString& Folder, const FString& Name,
		FMDHarborCaptureQueue* Writer = nullptr)
	{
		FSlateApplication& Slate = FSlateApplication::Get();
		Window->SlatePrepass(Window->GetDPIScaleFactor());
		Slate.ForceRedrawWindow(Window);
		if (Folder.IsEmpty())
		{
			return true;
		}
		TArray<FColor> Pixels;
		FIntVector Size;
		if (!Slate.TakeScreenshot(Window, Pixels, Size) || Size.X <= 0 || Size.Y <= 0 || Pixels.Num() != Size.X * Size.Y)
		{
			return false;
		}
		const FString Path = Folder / (Name + TEXT(".png"));
		if (Writer)
		{
			return Writer->Write(Path, FIntPoint(Size.X, Size.Y), MoveTemp(Pixels));
		}
		// The Slate back buffer may contain undefined alpha.
		for (FColor& Pixel : Pixels)
		{
			Pixel.A = 255;
		}
		return FImageUtils::SaveImageByExtension(*Path, FImageView(Pixels.GetData(), Size.X, Size.Y));
	}
}

#endif
