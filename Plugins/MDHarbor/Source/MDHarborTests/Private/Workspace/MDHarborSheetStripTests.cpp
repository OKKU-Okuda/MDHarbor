/** @file MDHarborSheetStripTests.cpp
 * Verify sheet strip pagination for narrow, wide and inline rename layouts.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Layout/ArrangedChildren.h"
#include "Misc/AutomationTest.h"
#include "Support/MDHarborSessionStorage.h"
#include "Support/MDHarborTestControls.h"
#include "UI/Theme/MDHarborSheetLayout.h"
#include "UI/Window/SMDHarborWindow.h"

/** Tab visibility in narrow and wide footers. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSheetStripTest, "MDHarbor.Slate.SheetTabs", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check scrolling, renaming and the guarantee that the active tab remains visible. */
bool FMDHarborSheetStripTest::RunTest(const FString& Parameters)
{
	using FStrip = FMDHarborSheetLayout;
	const TArray<int32> Widths = {92, 77, 62, 216, 92, 210, 195};
	const FMDHarborSheetLayout::FPage Page = FStrip::Arrange(Widths, 371, 0, 5, 5);
	TestTrue(TEXT("Page long titles instead of truncating the active title and squeezing every neighbour"),
		Page.bArrows && Page.First == 4 && Page.Last == 5 && Page.Widths[3] == 0
		&& Page.Widths[4] == Widths[4] && Page.Widths[5] == Widths[5] && Page.Widths[6] == 0);
	const FMDHarborSheetLayout::FPage Next = FStrip::Arrange(Widths, 371, Page.First, Page.Last + 1, 5);
	TestTrue(TEXT("Arrow reveals the next tab with a readable title"), Next.First == 5 && Next.Last == 6 && Next.Widths[6] >= 156);
	const FMDHarborSheetLayout::FPage Prior = FStrip::Arrange(Widths, 371, Next.First - 1, Next.First - 1, 5);
	TestTrue(TEXT("Left arrow can return to the exact starting tab"), Prior.First == Page.First && Prior.Last == Page.Last);
	const FMDHarborSheetLayout::FPage Narrow = FStrip::Arrange(Widths, 133, 0, 6, 6);
	TestTrue(TEXT("Use the remaining width for the active title"), Narrow.First == 6 && Narrow.Last == 6 && Narrow.Widths[6] == 91);
	const FMDHarborSheetLayout::FPage Wide = FStrip::Arrange(Widths, 1100, 6, 6, 6);
	TestTrue(TEXT("Restore natural sizes without arrows when widening"), !Wide.bArrows && Wide.Widths == Widths);
	const FMDHarborSheetLayout::FPage Renaming = FStrip::Arrange(Widths, 371, 0, 5, 5, true);
	TestEqual(TEXT("Show the complete name field before adding neighbors"), Renaming.Widths[5], Widths[5]);
	const FMDHarborSheetLayout::FPage TinyRename = FStrip::Arrange(Widths, 135, 0, 5, 5, true);
	TestEqual(TEXT("Keep the field inside a narrow footer"), TinyRename.Widths[5], 93);
	for (int32 Width = 65; Width < 1000; Width += 13)
	{
		for (int32 I = 0; I < Widths.Num(); ++I)
		{
			const FMDHarborSheetLayout::FPage At = FStrip::Arrange(Widths, Width, 3, I, I);
			int32 Used = At.bArrows ? FStrip::ArrowWidth * 2 : 0;
			for (const int32 Pixels : At.Widths)
			{
				Used += Pixels;
			}
			if (Used > Width || At.Widths[I] <= 0 || At.First > I || At.Last < I)
			{
				AddError(TEXT("Sheet strip clipped the selected tab"));
				return false;
			}
		}
	}
	return true;
}

namespace MDHarborSheetStripTestsPrivate
{
	/** Inspect actual hit areas. A button can survive in the tree after its width collapsed. */
	static void CollectTabWidths(const TSharedRef<SWidget>& Widget, const FGeometry& Geometry, TArray<float>& Widths)
	{
		if (Widget->GetTag() == TEXT("MDHarbor.SheetTab"))
		{
			Widths.Add(Geometry.GetLocalSize().X);
			return;
		}
		FArrangedChildren Children(EVisibility::Visible);
		Widget->ArrangeChildren(Geometry, Children);
		for (int32 Index = 0; Index < Children.Num(); ++Index)
		{
			const FArrangedWidget& Child = Children[Index];
			CollectTabWidths(Child.Widget, Child.Geometry, Widths);
		}
	}
}

/** A newly opened document must show clickable titles on the first layout. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSheetStartupTest, "MDHarbor.Slate.SheetStartup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Reproduce a sheet arriving between the window prepass and the first strip tick. */
bool FMDHarborSheetStartupTest::RunTest(const FString&)
{
	MDHarborSessionTests::FStorage Storage;
	FMDHarborSpec Spec;
	FMDHarborSheet Second;
	if (!Storage.Service->CreateSpec(FString(), TEXT("Workshop"), Spec)
		|| !Storage.Service->AddSheet(Spec.Id, TEXT("日本語"), Second))
	{
		return false;
	}
	const TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Storage.Service).WatchFiles(false).AsyncNavigation(false);
	Window->SelectSpecById(Spec.Id);
	const TSharedPtr<SWidget> Strip = MDHarborTestControls::FindControl<SWidget>(Window, NAME_None, TEXT("SMDHarborSheetStrip"));
	if (!TestTrue(TEXT("The document hosts a sheet strip"), Strip.IsValid()))
	{
		return false;
	}

	// Tick the fresh strip before its new children have received a prepass, as in async navigation.
	const auto Fit = [&Strip](float Width, float Scale)
	{
		const FGeometry Area = FGeometry::MakeRoot(FVector2f(Width, 37.f), FSlateLayoutTransform(Scale));
		Strip->Tick(Area, 0., 0.f);
		Strip->SlatePrepass(Scale);
		Strip->Tick(Area, 0., 0.f);
		Strip->SlatePrepass(Scale);
		TArray<float> Widths;
		MDHarborSheetStripTestsPrivate::CollectTabWidths(Strip.ToSharedRef(), Area, Widths);
		return Widths;
	};
	const TArray<float> Initial = Fit(551.f, 1.f);
	TestTrue(TEXT("Both titles have real hit areas without a resize"),
		Initial.Num() == 2 && Initial[0] >= 36.f && Initial[1] >= 36.f);
	const TArray<float> Narrow = Fit(70.f, 1.25f);
	TestTrue(TEXT("A narrow panel keeps the current title usable"), !Narrow.IsEmpty() && Narrow[0] >= 36.f);
	const TArray<float> Restored = Fit(551.f, 1.25f);
	TestTrue(TEXT("Widening returns both labels after a DPI change"),
		Restored.Num() == 2 && Restored[0] >= 36.f && Restored[1] >= 36.f);
	return true;
}

#endif
