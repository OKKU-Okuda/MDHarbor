/** @file Item actions, checkbox isolation and compact list geometry in an unmounted Slate editor. */
#if WITH_DEV_AUTOMATION_TESTS

#include "InputCoreTypes.h"
#include "Layout/ArrangedChildren.h"
#include "Misc/AutomationTest.h"
#include "Support/MDHarborTestControls.h"
#include "UI/Editor/Lists/SMDHarborListMarker.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"

namespace MDHarborListMarkerTestsPrivate
{
	/** Measure the actual arranged control, including the fixed button box and padding. */
	static TOptional<FGeometry> Locate(const TSharedRef<SWidget>& Root, const FGeometry& Geometry, const TSharedPtr<SWidget>& Target)
	{
		if (Root == Target)
		{
			return Geometry;
		}
		FArrangedChildren Children(EVisibility::Visible);
		Root->ArrangeChildren(Geometry, Children);
		for (int32 Index = 0; Index < Children.Num(); ++Index)
		{
			const FArrangedWidget& Child = Children[Index];
			if (const TOptional<FGeometry> Found = Locate(Child.Widget, Child.Geometry, Target))
			{
				return Found;
			}
		}
		return {};
	}
}

/** Verify both the ordinary prose layout and the smaller table cell variant. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborListMarkerTest, "MDHarbor.Slate.ListItemControls",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Send events directly to the controls without changing desktop focus or opening a menu. */
bool FMDHarborListMarkerTest::RunTest(const FString&)
{
	using namespace MDHarborTestControls;
	using MDHarborListMarkerTestsPrivate::Locate;
	using SMarker = SMDHarborListMarker;
	const FString Markdown = TEXT("- [ ] Item\n    - [x] Child");
	for (const bool bCompact : {false, true})
	{
		int32 Opens = 0;
		const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor).MinimumMode(bCompact).TableCellEditor(bCompact);
		Editor->SetMarkdownText(Markdown);
		const TSharedPtr<SWidget> Marker = FindControl<SWidget>(Editor, TEXT("MDHarbor.List.Marker"), TEXT("SMDHarborListMarker"));
		if (!TestTrue(TEXT("A task has its own action area"), Marker.IsValid()))
		{
			return false;
		}
		const TSharedPtr<SButton> Actions = FindButton(Marker.ToSharedRef(), TEXT("MDHarbor.List.Actions"));
		const TSharedPtr<SWidget> Task = FindControl<SWidget>(Marker.ToSharedRef(), TEXT("MDHarbor.List.Task"), TEXT("SMDHarborCheckBox"));
		if (!TestTrue(TEXT("Both independent targets are present"), Actions && Task))
		{
			return false;
		}

		// Suppress only the actual popup. Retain the editor generation and text composition guards.
		StaticCastSharedPtr<SMarker>(Marker)->OnOpen = FOnMDHarborListMenu::CreateLambda([&Opens](FVector2D)
		{
			++Opens;
			return FReply::Handled();
		});
		Marker->SlatePrepass(1.f);
		const FGeometry Root = FGeometry::MakeRoot(Marker->GetDesiredSize(), FSlateLayoutTransform(1.f));
		const TOptional<FGeometry> ButtonLayout = Locate(Marker.ToSharedRef(), Root, Actions);
		const TOptional<FGeometry> TaskLayout = Locate(Marker.ToSharedRef(), Root, Task);
		if (!TestTrue(TEXT("Both actions are visible at rest"), ButtonLayout.IsSet() && TaskLayout.IsSet()))
		{
			return false;
		}
		const FSlateRect Button = ButtonLayout->GetLayoutBoundingRect();
		const FSlateRect Check = TaskLayout->GetLayoutBoundingRect();
		TestTrue(TEXT("The menu has a dedicated target and cannot overlap the checkbox"),
			Button.Right - Button.Left >= (bCompact ? 20.f : 24.f) && Button.Bottom - Button.Top >= (bCompact ? 18.f : 22.f)
			&& Check.Left - Button.Right >= (bCompact ? 3.f : 5.f) && Check.Right - Check.Left >= (bCompact ? 16.f : 20.f));

		const auto Press = [&](float X, FKey Key)
		{
			const FVector2D Point(X, (Button.Top + Button.Bottom) * .5f);
			const TSet<FKey> Pressed{Key};
			return Marker->OnPreviewMouseButtonDown(Root,
				FPointerEvent(0, Point, Point, Pressed, Key, 0.f, FModifierKeysState())).IsEventHandled();
		};
		TestTrue(TEXT("A missed click in the gap is consumed without changing the document"),
			Press((Button.Right + Check.Left) * .5f, EKeys::LeftMouseButton) && Opens == 0 && Editor->GetMarkdownText() == Markdown);
		TestTrue(TEXT("A primary click on the checkbox reaches the checkbox"),
			!Press((Check.Left + Check.Right) * .5f, EKeys::LeftMouseButton) && Opens == 0);
		Actions->SimulateClick();
		TestTrue(TEXT("The leading button opens one item menu without toggling a task"),
			Opens == 1 && Editor->GetMarkdownText() == Markdown);
		TestTrue(TEXT("Secondary clicks on a task still open item actions"),
			Press((Check.Left + Check.Right) * .5f, EKeys::RightMouseButton) && Opens == 2 && Editor->GetMarkdownText() == Markdown);
		const FModifierKeysState Shift(true, false, false, false, false, false, false, false, false);
		TestTrue(TEXT("A focused checkbox has the same Shift+F10 menu"),
			Marker->OnPreviewKeyDown(Root, FKeyEvent(EKeys::F10, Shift, 0, false, 0, 0)).IsEventHandled() && Opens == 3);
		const FKeyEvent Space(EKeys::SpaceBar, FModifierKeysState(), 0, false, 0, 0);
		Task->OnKeyDown(*TaskLayout, Space);
		Task->OnKeyUp(*TaskLayout, Space);
		TestTrue(TEXT("Toggling the task does not open a menu or alter its child"),
			Opens == 3 && Editor->GetMarkdownText() == TEXT("- [x] Item\n    - [x] Child"));

		// Preserve the text column while shrinking the indent proportionally at every level.
		const float Narrow = bCompact ? 106.f : 146.f;
		const float Step = SMarker::IndentStep(Narrow, 6, bCompact);
		const float Body = Narrow - 6.f * Step - Root.GetLocalSize().X - (bCompact ? 2.f : 4.f);
		TestTrue(TEXT("Deep indentation adapts before wrapping text down to one character"),
			Step > 0.f && Step < SMarker::IndentStep(800.f, 6, bCompact) && Body >= (bCompact ? 48.f : 72.f));
		TestTrue(TEXT("Even a much narrower column retains a visible hierarchy cue"),
			SMarker::IndentStep(86.f, 2, bCompact) >= 2.f);
		Editor->SetMarkdownText(Markdown, true);
		Actions->SimulateClick();
		TestTrue(TEXT("Reading has no item buttons and a stale action cannot open its menu"),
			!FindButton(Editor, TEXT("MDHarbor.List.Actions")) && Opens == 3 && Editor->GetMarkdownText() == Markdown);
	}
	return true;
}

#endif
