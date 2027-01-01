/** @file Verify that controls and formatted text stay distinguishable after Slate rasterization. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Framework/Application/SlateApplication.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/ScopeExit.h"
#include "UI/Controls/SMDHarborIcon.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SWindow.h"

namespace MDHarborGlyphTestsPrivate
{
	using EIcon = EMDHarborIcon;

	/** Count contiguous spans along a single axis, ignoring the space between dots. */
	static int32 Groups(const TArray<bool>& Marked)
	{
		int32 Count = 0;
		bool bPrevious = false;
		for (const bool bHere : Marked)
		{
			if (!bPrevious && bHere)
			{
				++Count;
			}
			bPrevious = bHere;
		}
		return Count;
	}

	/** Keep the same drawing rectangle for glyphs with different optical sizes. */
	struct FSample
	{
		EIcon Icon;
		float Size;
	};

	/** Compare ink coverage in paired Markdown previews without assuming a particular fallback font. */
	static void CheckBoldCoverage(FAutomationTestBase& Test, const TSharedRef<SWindow>& Host)
	{
		// Keeping Noon bold on both sides isolates the CJK part of a mixed-script bold run.
		const TCHAR* Samples[][2] = {
			{TEXT("正午までに"), TEXT("**正午までに**")},
			{TEXT("Noon"), TEXT("**Noon**")},
			{TEXT("正午までに **Noon**"), TEXT("**正午までに Noon**")},
			{TEXT("交接时间"), TEXT("**交接时间**")},
			{TEXT("인계 시간"), TEXT("**인계 시간**")}
		};
		constexpr int32 Rows = UE_ARRAY_COUNT(Samples);
		const bool bLightInk = MDHarborStyle::Text.GetLuminance() > .42f;
		FSlateApplication& Slate = FSlateApplication::Get();
		for (const float Scale : {1.f, 1.5f})
		{
			const TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel);
			for (int32 Row = 0; Row < Rows; ++Row)
			{
				for (int32 Column = 0; Column < 2; ++Column)
				{
					const TSharedRef<SMDHarborMarkdownEditor> Preview = SNew(SMDHarborMarkdownEditor).MinimumMode(true);
					Preview->SetMarkdownText(Samples[Row][Column], true);
					Grid->AddSlot(Column, Row)[SNew(SDPIScaler).DPIScale(Scale)[Preview]];
				}
			}
			const TSharedRef<SBorder> Surface = SNew(SBorder).Padding(0.f).BorderImage(MDHarborStyle::Solid())
				.BorderBackgroundColor(bLightInk ? FLinearColor::Black : FLinearColor::White)[Grid];
			Host->SetContent(Surface);
			Host->SlatePrepass(Host->GetDPIScaleFactor());
			Slate.ForceRedrawWindow(Host);
			TArray<FColor> Pixels;
			FIntVector Size;
			if (!Test.TestTrue(TEXT("Read the paired Markdown previews"), Slate.TakeScreenshot(Surface, Pixels, Size)
				&& Size.X > 0 && Size.Y >= Rows && Pixels.Num() == Size.X * Size.Y))
			{
				return;
			}

			// Ignore back-buffer alpha and measure total contrast so subpixel shifts alone cannot pass.
			for (int32 Row = 0; Row < Rows; ++Row)
			{
				int64 Ink[2] = {};
				for (int32 Y = Row * Size.Y / Rows; Y < (Row + 1) * Size.Y / Rows; ++Y)
				{
					for (int32 X = 0; X < Size.X; ++X)
					{
						const FColor Pixel = Pixels[Y * Size.X + X];
						const int32 RGB = Pixel.R + Pixel.G + Pixel.B;
						Ink[X < Size.X / 2 ? 0 : 1] += bLightInk ? RGB : 3 * 255 - RGB;
					}
				}
				Test.TestTrue(FString::Printf(TEXT("Bold adds visible ink to %s at %.0f%% (%lld to %lld)"),
					Samples[Row][0], Scale * 100.f, Ink[0], Ink[1]), Ink[0] > 0 && Ink[1] > Ink[0] * 1.01);
			}
		}
	}
}

/** Render each grid in one test-only window. No part of the desktop is captured. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborGlyphRenderTest, "MDHarbor.Slate.OffscreenGlyphs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

/** A widget existing in the tree does not guarantee that its brush paints any pixels. */
bool FMDHarborGlyphRenderTest::RunTest(const FString&)
{
	using namespace MDHarborGlyphTestsPrivate;
	FSlateApplication& Slate = FSlateApplication::Get();
	if (!Slate.IsRenderingOffScreen() || !FParse::Param(FCommandLine::Get(), TEXT("MDHarborTestRendering")))
	{
		AddInfo(TEXT("Use -RenderOffscreen -MDHarborTestRendering to exercise glyph rasterization."));
		return true;
	}

	constexpr int32 Columns = 12;
	TArray<FSample> Samples;
	for (int32 Index = 1; Index < static_cast<int32>(EIcon::Count); ++Index)
	{
		Samples.Add({static_cast<EIcon>(Index), 16.f});
	}
	for (float Size : {10.f, 12.f, 14.f, 18.f})
	{
		Samples.Add({EIcon::Plus, Size});
	}
	Samples.Add({EIcon::More, 14.f});
	Samples.Add({EIcon::Dot, 7.f});

	// A single back-buffer read covers every icon, including empty padding between cells.
	const int32 Rows = FMath::DivideAndRoundUp(Samples.Num(), Columns);
	const TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel);
	for (int32 Index = 0; Index < Samples.Num(); ++Index)
	{
		const MDHarborGlyphTestsPrivate::FSample Sample = Samples[Index];
		Grid->AddSlot(Index % Columns, Index / Columns).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[SNew(SMDHarborIcon).Icon(Sample.Icon).Size(Sample.Size).ColorAndOpacity(FLinearColor::White)];
	}
	const TSharedRef<SBorder> Canvas = SNew(SBorder).Padding(0.f).BorderImage(MDHarborStyle::Solid())
		.BorderBackgroundColor(FLinearColor::Black)[Grid];
	const TSharedRef<SWindow> Host = SNew(SWindow).ClientSize(FVector2f(Columns * 40.f, Rows * 40.f))
		.AutoCenter(EAutoCenter::None).ScreenPosition(FVector2f(64.f, 42.f))
		.AdjustInitialSizeAndPositionForDPIScale(false).CreateTitleBar(false)[Canvas];
	Slate.AddWindow(Host);
	ON_SCOPE_EXIT { Slate.DestroyWindowImmediately(Host); };
	Host->SlatePrepass(Host->GetDPIScaleFactor());
	Slate.ForceRedrawWindow(Host);
	TArray<FColor> Pixels;
	FIntVector Size;
	if (!TestTrue(TEXT("Read the offscreen control surface"), Slate.TakeScreenshot(Canvas, Pixels, Size)
		&& Size.X >= Columns * 16 && Size.Y >= Rows * 16 && Pixels.Num() == Size.X * Size.Y))
	{
		return false;
	}

	for (int32 Index = 0; Index < Samples.Num(); ++Index)
	{
		const MDHarborGlyphTestsPrivate::FSample Sample = Samples[Index];
		const int32 X = Index % Columns;
		const int32 Y = Index / Columns;
		const FIntPoint Start(X * Size.X / Columns, Y * Size.Y / Rows);
		const FIntPoint End((X + 1) * Size.X / Columns, (Y + 1) * Size.Y / Rows);
		TArray<bool> Across;
		TArray<bool> Down;
		Across.Init(false, End.X - Start.X);
		Down.Init(false, End.Y - Start.Y);
		for (int32 Row = Start.Y; Row < End.Y; ++Row)
		{
			for (int32 Column = Start.X; Column < End.X; ++Column)
			{
				if (Pixels[Row * Size.X + Column].R < 96)
				{
					continue;
				}
				Across[Column - Start.X] = true;
				Down[Row - Start.Y] = true;
			}
		}
		const FString Label = FString::Printf(TEXT("Glyph %d at %.0f units"), static_cast<int32>(Sample.Icon), Sample.Size);
		const int32 Width = Across.FilterByPredicate([](bool bSet) { return bSet; }).Num();
		const int32 Height = Down.FilterByPredicate([](bool bSet) { return bSet; }).Num();
		if (!TestTrue(Label + TEXT(" is visible"), Width && Height))
		{
			continue;
		}
		if (Sample.Icon == EIcon::Plus)
		{
			TestTrue(Label + TEXT(" has two equally long bars"), FMath::Abs(Width - Height) <= 1 && Width >= 4 && Height >= 4);
		}
		if (Sample.Icon == EIcon::More || Sample.Icon == EIcon::Grip)
		{
			TestEqual(Label + TEXT(" has distinct dot columns"), Groups(Across), Sample.Icon == EIcon::More ? 3 : 2);
			TestEqual(Label + TEXT(" has distinct dot rows"), Groups(Down), Sample.Icon == EIcon::More ? 1 : 3);
		}
	}
	CheckBoldCoverage(*this, Host);
	return true;
}

#endif
