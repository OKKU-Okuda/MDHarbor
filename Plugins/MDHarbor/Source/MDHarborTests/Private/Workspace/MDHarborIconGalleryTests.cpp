/** @file Verify plugin icon resources and optical detail in a synthetic, offscreen Slate window. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Support/MDHarborTestsLog.h"
#include "UI/Controls/MDHarborIcons.h"
#include "UI/Theme/MDHarborTheme.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

/** Missing icons in a source distribution must fail even a run without a graphics device. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborIconResourcesTest, "MDHarbor.Slate.VectorIconResources",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check menu lookup, brush sharing, vector mode and the local asset behind every public identifier. */
bool FMDHarborIconResourcesTest::RunTest(const FString&)
{
	using EIcon = EMDHarborIcon;
	using namespace MDHarborIcons;
	TestNull(TEXT("No brush is needed for an empty icon"), Brush(EIcon::None));
	TestNull(TEXT("The count sentinel is never painted"), Brush(EIcon::Count));
	TestNull(TEXT("Unknown extension values are safe"), Brush(static_cast<EIcon>(255)));

	TSet<FName> Paths;
	for (int32 Index = 1; Index < static_cast<int32>(EIcon::Count); ++Index)
	{
		const EIcon Id = static_cast<EIcon>(Index);
		const FSlateBrush* Vector = Brush(Id);
		if (!TestNotNull(FString::Printf(TEXT("Registered glyph %d"), Index), Vector))
		{
			continue;
		}
		const FName Path = Vector->GetResourceName();
		const FString File = Path.ToString();
		const FString Label = FPaths::GetCleanFilename(File);
		const FSlateIcon MenuIcon = ForMenu(Id);
		TestTrue(Label + TEXT(" is a bundled vector"), Vector->GetImageType() == ESlateBrushImageType::Vector
			&& File.EndsWith(TEXT(".svg")) && FPaths::FileExists(File));
		TestTrue(Label + TEXT(" is shared by menu and canvas"), MenuIcon.GetIcon() == Vector && MenuIcon.GetSmallIcon() == Vector);
		Paths.Add(Path);
	}
	TestEqual(TEXT("All symbols have their own resource"), Paths.Num(), static_cast<int32>(EIcon::Count) - 1);
	return true;
}

namespace MDHarborIconGalleryPrivate
{
	using EIcon = EMDHarborIcon;
	namespace Theme = MDHarborTheme;

	/** Retain the real geometry, including the actual Slate application and window scales. */
	struct FSample
	{
		EIcon Id; /**< Glyph to inspect. */
		TSharedRef<SMDHarborIcon> Widget; /**< Source of the actual painted bounds. */
		bool bDark; /**< Select the foreground polarity for pixel comparison. */
		int32 Percent; /**< Requested DPI scale for the failure message. */
	};

	/** Show a palette without changing the user's current editor theme. */
	static TSharedRef<SWidget> BuildPanel(bool bDark, TArray<FSample>& Samples)
	{
		const MDHarborTheme::FPalette Colors = Theme::Preset(bDark ? Theme::EPreset::Midnight : Theme::EPreset::Paper);
		const TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel);
		constexpr int32 Columns = 12;
		constexpr int32 Glyphs = static_cast<int32>(EIcon::Count) - 1;
		constexpr int32 LastRow = Glyphs % Columns;
		for (int32 Id = 1; Id <= Glyphs; ++Id)
		{
			// Centre a short final row when new commands extend the public enum.
			const int32 Inset = Id > Glyphs - LastRow ? (Columns - LastRow) / 2 : 0;
			Grid->AddSlot(Inset + (Id - 1) % Columns, (Id - 1) / Columns).HAlign(HAlign_Center).VAlign(VAlign_Center)
				[SNew(SMDHarborIcon).Icon(static_cast<EIcon>(Id)).Size(22.f).ColorAndOpacity(Colors.Text)];
		}

		// Scale whole controls rather than scaling a pre-rendered screenshot.
		const TSharedRef<SUniformGridPanel> Matrix = SNew(SUniformGridPanel);
		int32 Row = 0;
		for (const int32 Percent : {75, 100, 125, 150, 200})
		{
			Matrix->AddSlot(0, Row).HAlign(HAlign_Center).VAlign(VAlign_Center)
				[SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d%%"), Percent)))
					.Font(MDHarborStyle::Font(9)).ColorAndOpacity(Colors.Muted)];
			int32 Column = 1;
			for (const EIcon Id : {EIcon::Anchor, EIcon::Book, EIcon::Library, EIcon::Bold, EIcon::Up, EIcon::MoveTop,
				EIcon::Down, EIcon::MoveBottom, EIcon::BoxChecked, EIcon::BoxEmpty})
			{
				const TSharedRef<SMDHarborIcon> Widget = SNew(SMDHarborIcon).Icon(Id).ColorAndOpacity(Colors.Text);
				Samples.Add({Id, Widget, bDark, Percent});
				Matrix->AddSlot(Column++, Row).HAlign(HAlign_Center).VAlign(VAlign_Center)
					[SNew(SDPIScaler).DPIScale(Percent / 100.f)[Widget]];
			}
			++Row;
		}

		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(9.f)
			[SNew(SBorder).BorderImage(MDHarborStyle::Solid()).BorderBackgroundColor(Colors.Canvas)
				.Padding(16.f)[Grid]]
			+ SVerticalBox::Slot().FillHeight(5.f)
			[SNew(SBorder).BorderImage(MDHarborStyle::Solid()).BorderBackgroundColor(Colors.Tools)
				.Padding(16.f, 10.f)[Matrix]];
	}

	/** Compare the ink of a stem with nearby negative space at the same optical height. */
	static bool HasStrokeAndGap(const FSample& Sample, const FVector2f& Origin, const TArray<FColor>& Pixels,
		FIntVector Size, float StemX, float GapX, float Height)
	{
		const FGeometry& Geometry = Sample.Widget->GetCachedGeometry();
		const FVector2f Start = FVector2f(Geometry.GetAbsolutePosition()) - Origin;
		const FVector2f Scale = FVector2f(Geometry.GetDrawSize()) / 16.f;
		const int32 Row = FMath::FloorToInt(Start.Y + Height * Scale.Y);
		if (Row < 0 || Row >= Size.Y || Scale.X <= 0.f)
		{
			return false;
		}
		const auto Ink = [&](int32 X)
		{
			const FColor& Pixel = Pixels[Row * Size.X + FMath::Clamp(X, 0, Size.X - 1)];
			return Sample.bDark ? int32(Pixel.R) : 255 - int32(Pixel.R);
		};
		// A central stem may straddle two physical pixels at a fractional scale.
		const int32 Spine = FMath::FloorToInt(Start.X + StemX * Scale.X);
		const int32 Gap = FMath::FloorToInt(Start.X + GapX * Scale.X);
		const int32 Strongest = FMath::Max3(Ink(Spine - 1), Ink(Spine), Ink(Spine + 1));
		const int32 Lightest = FMath::Min3(Ink(Gap - 1), Ink(Gap), Ink(Gap + 1));
		return Strongest - Lightest >= 45;
	}

	/** Export only this generated surface on an explicit fixture run, never the desktop or a live sheet. */
	static bool SaveGallery(TArray<FColor>& Pixels, FIntVector Size)
	{
		const FString Id = FGuid::NewGuid().ToString(EGuidFormats::Digits);
		const FString Folder = FPaths::Combine(FPlatformProcess::UserTempDir(), TEXT("MDHarborFixtures"), Id);
		if (!IFileManager::Get().MakeDirectory(*Folder, true))
		{
			return false;
		}
		UE_LOG(LogMDHarborTests, Display, TEXT("MDH icon gallery %s"), *Id);
		for (FColor& Pixel : Pixels)
		{
			Pixel.A = 255;
		}
		return FImageUtils::SaveImageByExtension(*(Folder / TEXT("IconGallery.png")), FImageView(Pixels.GetData(), Size.X, Size.Y));
	}
}

/** Exercise actual vector rasterization in a test-only window. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborIconGalleryTest, "MDHarbor.Slate.OffscreenIconGallery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

/** Confirm small text features and the differences between similar commands survive changes in DPI. */
bool FMDHarborIconGalleryTest::RunTest(const FString&)
{
	using namespace MDHarborIconGalleryPrivate;
	FSlateApplication& Slate = FSlateApplication::Get();
	if (!Slate.IsRenderingOffScreen() || !FParse::Param(FCommandLine::Get(), TEXT("MDHarborTestRendering")))
	{
		AddInfo(TEXT("Use -RenderOffscreen -MDHarborTestRendering to exercise the icon gallery."));
		return true;
	}

	TArray<FSample> Samples;
	const TSharedRef<SHorizontalBox> Canvas = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f)[BuildPanel(false, Samples)]
		+ SHorizontalBox::Slot().FillWidth(1.f)[BuildPanel(true, Samples)];
	const TSharedRef<SWindow> Host = SNew(SWindow).ClientSize(FVector2f(1024.f, 672.f))
		.AutoCenter(EAutoCenter::None).ScreenPosition(FVector2f(64.f, 42.f))
		.AdjustInitialSizeAndPositionForDPIScale(false).CreateTitleBar(false)[Canvas];
	Slate.AddWindow(Host);
	ON_SCOPE_EXIT { Slate.DestroyWindowImmediately(Host); };
	Host->SlatePrepass(Host->GetDPIScaleFactor());
	Slate.ForceRedrawWindow(Host);

	TArray<FColor> Pixels;
	FIntVector Size;
	if (!TestTrue(TEXT("Read the gallery"), Slate.TakeScreenshot(Canvas, Pixels, Size)
		&& Size.X > 0 && Size.Y > 0 && Pixels.Num() == Size.X * Size.Y))
	{
		return false;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("MDHarborCaptureFixtures")))
	{
		TestTrue(TEXT("Save the opt-in gallery"), SaveGallery(Pixels, Size));
	}
	const FVector2f Origin(Canvas->GetCachedGeometry().GetAbsolutePosition());
	for (const MDHarborIconGalleryPrivate::FSample& Sample : Samples)
	{
		const FString Label = FString::Printf(TEXT("%s %d%% "), Sample.bDark ? TEXT("Midnight") : TEXT("Paper"), Sample.Percent);
		if (Sample.Id == EIcon::Bold)
		{
			TestTrue(Label + TEXT("bold upper counter"), HasStrokeAndGap(Sample, Origin, Pixels, Size, 4.8f, 8.1f, 5.5f));
			TestTrue(Label + TEXT("bold lower counter"), HasStrokeAndGap(Sample, Origin, Pixels, Size, 4.8f, 8.1f, 10.4f));
		}
		else if (Sample.Id == EIcon::Anchor)
		{
			// The shank and the right fluke must both stand out from the open space between them.
			TestTrue(Label + TEXT("anchor shank"), HasStrokeAndGap(Sample, Origin, Pixels, Size, 8.f, 5.1f, 9.f));
			TestTrue(Label + TEXT("anchor fluke"), HasStrokeAndGap(Sample, Origin, Pixels, Size, 13.6f, 10.6f, 9.f));
		}
		else if (Sample.Id == EIcon::Book)
		{
			TestTrue(Label + TEXT("book fold"), HasStrokeAndGap(Sample, Origin, Pixels, Size, 8.f, 11.1f, 8.f));
		}
		else if (Sample.Id == EIcon::Library)
		{
			TestTrue(Label + TEXT("sidebar divider"), HasStrokeAndGap(Sample, Origin, Pixels, Size, 6.f, 10.5f, 8.f));
		}
		else if (Sample.Id == EIcon::BoxChecked || Sample.Id == EIcon::BoxEmpty)
		{
			const bool bTick = HasStrokeAndGap(Sample, Origin, Pixels, Size, 7.f, 10.8f, 10.f);
			TestEqual(Label + TEXT("task action shows the destination state"), bTick, Sample.Id == EIcon::BoxChecked);
		}
		else
		{
			// A single-step chevron must never look like a jump to the top or bottom edge.
			const bool bUp = Sample.Id == EIcon::Up || Sample.Id == EIcon::MoveTop;
			const bool bBar = HasStrokeAndGap(Sample, Origin, Pixels, Size, 6.f, .4f, bUp ? 2.f : 14.f);
			TestEqual(Label + (bUp ? TEXT("upper stop bar") : TEXT("lower stop bar")), bBar,
				Sample.Id == EIcon::MoveTop || Sample.Id == EIcon::MoveBottom);
		}
	}
	return true;
}

#endif
