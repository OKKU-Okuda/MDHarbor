/** @file Verify document controls in a detached Slate tree, including their read-only colours. */
#if WITH_DEV_AUTOMATION_TESTS

#include "InputCoreTypes.h"
#include "Markdown/MDHarborMarkdown.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UI/Controls/SMDHarborFields.h"
#include "UI/Theme/MDHarborFieldStyle.h"
#include "UI/Theme/MDHarborTheme.h"

namespace MDHarborFieldTestsPrivate
{
	/** Slate brush colours are linear, so no sRGB transfer is needed before comparing luminance. */
	static float Contrast(const FLinearColor& First, const FLinearColor& Second)
	{
		const auto Luminance = [](const FLinearColor& Value)
		{
			return .2126f * Value.R + .7152f * Value.G + .0722f * Value.B + .05f;
		};
		const float A = Luminance(First);
		const float B = Luminance(Second);
		return FMath::Max(A, B) / FMath::Min(A, B);
	}
}

/** Check task markers and the media percentage field without opening an editor window. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborFieldsTest, "MDHarbor.Slate.Fields",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Verify stable sizes, keyboard input, checked-state contrast and the native percentage scale. */
bool FMDHarborFieldsTest::RunTest(const FString& Parameters)
{
	using MDHarborFieldTestsPrivate::Contrast;
	int32 Changes = 0;
	ECheckBoxState LastState = ECheckBoxState::Unchecked;
	const TSharedRef<SMDHarborCheckBox> Task = SNew(SMDHarborCheckBox)
		.OnCheckStateChanged_Lambda([&](ECheckBoxState State)
		{
			++Changes;
			LastState = State;
		});
	Task->SlatePrepass(1.f);
	const auto Initial = Task->GetDesiredSize();
	TestTrue(TEXT("The writing target leaves room for a keyboard focus ring"), Initial.X >= 20.f && Initial.Y >= 20.f);
	const FKeyEvent Space(EKeys::SpaceBar, FModifierKeysState(), 0, false, 0, 0);
	Task->OnKeyDown(FGeometry(), Space);
	Task->OnKeyUp(FGeometry(), Space);
	TestTrue(TEXT("Space toggles a task exactly once"), Changes == 1 && LastState == ECheckBoxState::Checked && Task->IsChecked());
	Task->SetEnabled(false);
	Task->SlatePrepass(1.f);
	TestTrue(TEXT("Previewing a completed task preserves the row dimensions"),
		Task->GetDesiredSize().X == Initial.X && Task->GetDesiredSize().Y == Initial.Y);

	const TSharedRef<SMDHarborCheckBox> Compact = SNew(SMDHarborCheckBox).Compact(true);
	const TSharedRef<SMDHarborCheckBox> Labelled = SNew(SMDHarborCheckBox).Label(FText::FromString(FString::ChrN(60, TCHAR('W'))));
	Compact->SlatePrepass(1.f);
	Labelled->SlatePrepass(1.f);
	TestTrue(TEXT("Embedded checkboxes use a smaller square"), Compact->GetDesiredSize().X < Initial.X);
	TestTrue(TEXT("Long section preferences leave room for the title"),
		Labelled->GetDesiredSize().X > Initial.X && Labelled->GetDesiredSize().X <= 176.f);

	const TSharedRef<SMDHarborPercentSlider> Scale = SNew(SMDHarborPercentSlider)
		.Minimum(FMDHarborMarkdown::MediaWidthPercentMin)
		.Maximum(FMDHarborMarkdown::MediaWidthPercentMax)
		.Value(100.f);
	TestEqual(TEXT("The media value uses real percentage points"), Scale->GetValue(), 100.f);
	TestEqual(TEXT("A keyboard step moves one percentage point"), Scale->GetStepSize(), 1.f);
	Scale->SetValue(Scale->GetMinValue());
	TestEqual(TEXT("Lowest media width remains available"), Scale->GetNormalizedValue(), 0.f);
	Scale->SetValue(Scale->GetMaxValue());
	TestEqual(TEXT("Highest media width remains available"), Scale->GetNormalizedValue(), 1.f);
	const auto CheckThumb = [this](const FSlateBrush& Thumb, const FSlateBrush& Track)
	{
		const FWidgetStyle Context;
		TestTrue(TEXT("Thumb size stays fixed across interaction states"), Thumb.GetImageSize().X == 14.f && Thumb.GetImageSize().Y == 14.f);
		TestTrue(TEXT("The thumb is distinguishable from its track"), Contrast(Thumb.GetTint(Context), Track.GetTint(Context)) >= 3.f);
	};
	// Validate shipped presets independently of a user's custom palette. Restore the shared brushes as well.
	namespace Theme = MDHarborTheme;
	namespace Style = MDHarborStyle;
	const MDHarborStyle::FPalette Before = Style::Palette();
	ON_SCOPE_EXIT
	{
		Theme::Apply(Before, false);
		Style::ReferenceLabel();
		Style::PercentControl();
	};
	for (const MDHarborTheme::EPreset Preset : {Theme::EPreset::Midnight, Theme::EPreset::Paper, Theme::EPreset::Forest, Theme::EPreset::Contrast})
	{
		Theme::Apply(Theme::Preset(Preset), false);
		for (int32 Bits = 0; Bits < 8; ++Bits)
		{
			const bool bEnabled = (Bits & 1) != 0;
			const bool bHot = (Bits & 2) != 0;
			const bool bPressed = (Bits & 4) != 0;
			const MDHarborStyle::FCheckInk Empty = MDHarborStyle::FCheckInk::Resolve(false, bEnabled, bHot, bPressed);
			const MDHarborStyle::FCheckInk Checked = MDHarborStyle::FCheckInk::Resolve(true, bEnabled, bHot, bPressed);
			TestTrue(TEXT("Empty task frames remain visible"), Contrast(Empty.Frame, Empty.Interior) >= 3.f);
			TestTrue(TEXT("Completed tasks remain legible in every state"), Contrast(Checked.Frame, Checked.Mark) >= 4.5f);
		}

		const FSliderStyle* Surface = Style::PercentControl();
		CheckThumb(Surface->NormalThumbImage, Surface->NormalBarImage);
		CheckThumb(Surface->HoveredThumbImage, Surface->HoveredBarImage);
		CheckThumb(Surface->DisabledThumbImage, Surface->DisabledBarImage);

		// The code selector sits on its own neutral surface above a separately configured syntax palette.
		TestTrue(TEXT("Code language selector has its own contrasting foreground"), Contrast(Style::Text, Style::Surface) >= 4.5f);
		TestTrue(TEXT("Inline code and asset links contrast with the document"),
			Contrast(Style::Violet, Style::InlineCodeBackground()) >= 4.5f && Contrast(Style::Accent, Style::Canvas) >= 4.5f);
		for (const FLinearColor Ink : {Style::Accent, Style::Draft, Style::Danger})
		{
			TestTrue(TEXT("Selected callout labels contrast with their active background"),
				Contrast(Style::CalloutLabel(Ink), Style::Active) >= 4.5f);
		}

		const FInlineEditableTextBlockStyle* Label = Style::ReferenceLabel();
		const FWidgetStyle Context;
		TestTrue(TEXT("Reference labels retain the same ink while renaming"),
			Label->TextStyle.ColorAndOpacity.GetColor(Context) == Style::Text
			&& Label->EditableTextBoxStyle.FocusedForegroundColor.GetColor(Context) == Style::Text);
		const Style::FPrimaryFills Primary;
		for (const FLinearColor Fill : {Primary.Normal, Primary.Hovered, Primary.Pressed, Primary.Disabled})
		{
			TestTrue(TEXT("Primary button labels remain readable in all states"), Contrast(Style::OnPrimary, Fill) >= 4.5f);
		}

		const FLinearColor Fade = Style::SoftInkTint();
		const FLinearColor Hint = Style::Tint(Style::Canvas, Style::Text * Fade, Fade.A);
		const float HintContrast = Contrast(Hint, Style::Canvas);
		TestTrue(TEXT("Hints are readable but softer than the entered text"),
			HintContrast >= 4.5f && HintContrast < Contrast(Style::Text, Style::Canvas));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
