/** @file Exercise UE's wrapped-line offset invariant at several editor scale factors. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Framework/Text/PlainTextLayoutMarshaller.h"
#include "Framework/Text/SlateTextLayout.h"
#include "Misc/AutomationTest.h"
#include "Styling/CoreStyle.h"
#include "UI/Theme/MDHarborTextMetrics.h"
#include "Widgets/Layout/SBox.h"

/** Regress a fractional vertical offset mismatch when a narrow source pane reflows. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborWrappedSpacingTest, "MDHarbor.Slate.WrappedSpacing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Verify native wrapped views and model boundaries without suppressing Slate's own validation. */
bool FMDHarborWrappedSpacingTest::RunTest(const FString&)
{
	const TSharedRef<SBox> Owner = SNew(SBox);
	const FTextBlockStyle Style = FTextBlockStyle().SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Mono"), 11));
	const TSharedRef<FSlateTextLayout> Layout = FSlateTextLayout::Create(&Owner.Get(), Style);
	const TSharedRef<FPlainTextLayoutMarshaller> Marshaller = FPlainTextLayoutMarshaller::Create();
	FString Source;
	for (int32 Row = 0; Row < 16; ++Row)
	{
		Source += TEXT("臨時テスト　左の橋と右の橋で発光を確認。Pulse radius / destination / second attempt.\n");
	}
	Marshaller->SetText(Source, *Layout);
	for (int32 Percent = 100; Percent <= 240; ++Percent)
	{
		const float Factor = MDHarborTextMetrics::LineHeight(Percent);
		if (!TestTrue(TEXT("The displayed percentage rounds to the authored value within one point"),
			FMath::Abs(Factor * 100.f - Percent) <= .79f && Factor * 64.f == FMath::RoundToFloat(Factor * 64.f)))
		{
			return false;
		}
	}
	int32 NarrowViews = 0;
	for (const float Scale : {1.f, 1.25f, 1.5f, 2.f})
	{
		Layout->SetScale(Scale);
		for (const float Spacing : {MDHarborTextMetrics::Body, MDHarborTextMetrics::Cell,
			MDHarborTextMetrics::LineHeight(115), MDHarborTextMetrics::LineHeight(175)})
		{
			Layout->SetLineHeightPercentage(Spacing);
			for (const float Width : {121.f, 480.f})
			{
				Layout->SetWrappingWidth(Width);
				Layout->UpdateIfNeeded();
				if (!TestTrue(TEXT("Consecutive Slate views have matching vertical boundaries"), Layout->ValidateLineLayout()))
				{
					return false;
				}
				NarrowViews = FMath::Max(NarrowViews, Layout->GetLineViews().Num());
			}
		}
	}
	TestTrue(TEXT("The fixture covers wrapped views past the affected offset"), NarrowViews > 61);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
