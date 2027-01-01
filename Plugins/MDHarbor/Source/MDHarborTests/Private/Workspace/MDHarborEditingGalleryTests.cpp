/** @file Exercise responsive editing and actual menu anchors in private, offscreen Slate windows. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Input/HittestGrid.h"
#include "Layout/WidgetPath.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Misc/ScopeExit.h"
#include "Support/MDHarborRenderFixture.h"
#include "Support/MDHarborTestControls.h"
#include "Support/MDHarborTestStorage.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Theme/MDHarborTheme.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Layout/SBorder.h"

namespace MDHarborEditingGalleryPrivate
{
	/** Create a private, deterministic image with obvious aspect ratio and edge landmarks. */
	static bool SaveSample(const FString& Path)
	{
		constexpr int32 Width = 640;
		constexpr int32 Height = 246;
		TArray<FColor> Pixels;
		Pixels.Reserve(Width * Height);
		const FColor Ink(39, 71, 79);
		const FColor Sky(187, 224, 222);
		const FColor Sun(255, 236, 179);
		const FColor Far(112, 179, 170);
		const FColor Near(49, 120, 118);
		for (int32 Y = 0; Y < Height; ++Y)
		{
			for (int32 X = 0; X < Width; ++X)
			{
				const int32 Dx = X - 453;
				const int32 Dy = Y - 93;
				FColor Pixel = Dx * Dx + Dy * Dy < 1936 ? Sun : Sky;
				if (Y >= 128.f + 41.f * FMath::Cos(X / 49.f))
				{
					Pixel = Far;
				}
				if (Y >= 165.f - 27.f * FMath::Cos(X / 61.f))
				{
					Pixel = Near;
				}
				if (Y >= 216.f - 29.f * FMath::Sin(X / 78.f))
				{
					Pixel = Ink;
				}
				Pixels.Add(Pixel);
			}
		}
		return FImageUtils::SaveImageByExtension(*Path, FImageView(Pixels.GetData(), Width, Height));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborEditingGalleryTest, "MDHarbor.Slate.OffscreenEditing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

/** Inspect real clipped geometry and menu states at laptop, docked and narrow widths. */
bool FMDHarborEditingGalleryTest::RunTest(const FString&)
{
	using namespace MDHarborRenderTests;
	using namespace MDHarborTestControls;
	namespace Theme = MDHarborTheme;
	using FEditor = SMDHarborMarkdownEditor;
	FSlateApplication& Slate = FSlateApplication::Get();
	if (!Slate.IsRenderingOffScreen() || !FParse::Param(FCommandLine::Get(), TEXT("MDHarborTestRendering")))
	{
		AddInfo(TEXT("Pass -RenderOffscreen -MDHarborTestRendering to exercise real popups."));
		return true;
	}
	FString Folder;
	if (!BeginCapture(Folder, TEXT("edit gallery")))
	{
		return false;
	}
	const MDHarborStyle::FPalette Original = MDHarborStyle::Palette();
	ON_SCOPE_EXIT { Theme::Apply(Original, false); };
	MDHarborTests::FStorage Images;
	if (!MDHarborEditingGalleryPrivate::SaveSample(Images.Root / TEXT("ridge.png")))
	{
		return false;
	}
	const TSharedRef<SWindow> Host = SNew(SWindow).ClientSize(FVector2f(994.f, 684.f))
		.AutoCenter(EAutoCenter::None).ScreenPosition(FVector2f(62.f, 44.f))
		.AdjustInitialSizeAndPositionForDPIScale(false).CreateTitleBar(false);
	Slate.AddWindow(Host);
	ON_SCOPE_EXIT
	{
		Slate.DismissAllMenus();
		Host->SetContent(SNullWidget::NullWidget);
		Slate.DestroyWindowImmediately(Host);
	};
	const auto DrawState = [&](const FString& Name)
	{
		// Slate needs a measurement pass before AutoWrapText and content-sized toolbars settle.
		Draw(Host, FString(), FString());
		Draw(Host, FString(), FString());
		return Draw(Host, Folder, Name);
	};
	const bool bJapanese = FInternationalization::Get().GetCurrentLanguage()->GetTwoLetterISOLanguageName() == TEXT("ja");
	const FString Source = bJapanese
		? TEXT("# 湖畔の工房\n\n**橋の修理**に必要な資材を集め、<u>夕方までに</u>届ける。\n\n")
			TEXT("<!-- mdharbor-text:line=150;after=8 -->\n<mark>設計メモ</mark>　<span style=\"font-size:130%\">設置場所</span>は [地図](map.md) で確認できます。\n\n")
			TEXT("1. 木材を運ぶ\n    - [x] 板を加工する\n    - [ ] 金具を取り付ける\n2. 橋を渡る\n\n")
			TEXT("<img src=\"../ridge.png\" width=\"60%\" alt=\"湖畔\" align=\"center\" />\n\n> 湖の対岸に灯りが見えたら工事完了です。")
		: TEXT("# Lakeside workshop\n\nGather supplies for the **bridge repair** and deliver them <u>before sunset</u>.\n\n")
			TEXT("<!-- mdharbor-text:line=150;after=8 -->\n<mark>Field note</mark>   Check the [map](map.md) for the <span style=\"font-size:130%\">building site</span>.\n\n")
			TEXT("1. Deliver timber\n    - [x] Cut the boards\n    - [ ] Fit the braces\n2. Cross the bridge\n\n")
			TEXT("<img src=\"../ridge.png\" width=\"60%\" alt=\"Lake\" align=\"center\" />\n\n> The work is complete when the lights come on across the lake.");
	for (const bool bDark : {true, false})
	{
		Theme::Apply(Theme::Preset(bDark ? Theme::EPreset::Midnight : Theme::EPreset::Paper), false);
		const TSharedRef<FEditor> Editor = SNew(FEditor);
		Host->Resize(FVector2f(994.f, 684.f));
		Host->SetContent(SNew(SBorder).BorderImage(MDHarborStyle::Solid()).BorderBackgroundColor(MDHarborStyle::Canvas)
			.Padding(0.f)[Editor]);
		Editor->SetImageBaseDir(Images.Root / TEXT("Sheets"));
		Editor->SetMarkdownText(Source);
		if (!TestTrue(TEXT("All six fixture blocks parse independently"), Editor->Blocks.Num() == 6
			&& Editor->Blocks[4].Type == EMDHarborMarkdownBlockType::Image))
		{
			return false;
		}
		const FString Prefix = bDark ? TEXT("Dark") : TEXT("Light");
		const auto Combo = [&](const TCHAR* Tag, const TCHAR* Filename)
		{
			const TSharedPtr<SComboButton> Button = FindControl<SComboButton>(Editor, Tag, TEXT("SMDHarborComboButton"));
			if (!TestTrue(FString(Filename) + TEXT(" has a reachable anchor"), Button && Button->GetVisibility().IsVisible()
				&& Button->GetCachedGeometry().GetLocalSize().X >= 14.f))
			{
				return;
			}
			Button->SetIsOpen(true, true);
			const TSharedPtr<SWindow> Popup = Button->GetMenuWindow();
			if (TestTrue(FString(Filename) + TEXT(" opens an actual menu"), Button->IsOpen() && Popup))
			{
				Draw(Popup.ToSharedRef(), FString(), FString());
				TestTrue(TEXT("Capture popup in isolation"), Draw(Popup.ToSharedRef(), Folder, Prefix + Filename));
			}
			Button->SetIsOpen(false);
			Draw(Host, FString(), FString());
			TestTrue(TEXT("Looking at a command never changes the document"), Editor->GetMarkdownText() == Source);
		};
		if (!TestTrue(TEXT("First paint of a styled sheet"), DrawState(Prefix + TEXT("Page"))))
		{
			return false;
		}
		const auto Select = [&](int32 Index, int32 Line, int32 Start, int32 End)
		{
			Editor->MarkEditingBlock(Index, Line);
			const TSharedPtr<SMDHarborTextBox> Field = Editor->ProseBox({Index, Line});
			if (!Field)
			{
				return false;
			}
			Slate.SetKeyboardFocus(Field);
			Field->SelectText(FTextLocation(0, Start), FTextLocation(0, End));
			Draw(Host, FString(), FString());
			Editor->PositionSelectionTools(Editor->GetCachedGeometry());
			return true;
		};
		if (!TestTrue(TEXT("Select Japanese or Latin text"), Select(1, INDEX_NONE, bJapanese ? 0 : 24, bJapanese ? 4 : 37)))
		{
			return false;
		}
		TestTrue(TEXT("A prose selection has visible actions"), DrawState(Prefix + TEXT("Selection"))
			&& (Editor->SelectionTools->GetVisibility().IsVisible() || Editor->FormatTools->GetVisibility().IsVisible()));
		Combo(TEXT("MDHarbor.Text.Format"), TEXT("Format"));
		if (!TestTrue(TEXT("Select a nested checklist label"), Select(3, 2, 0, bJapanese ? 2 : 14)))
		{
			return false;
		}
		TestTrue(TEXT("Capture nested list selection"), DrawState(Prefix + TEXT("List")));
		// Capture an embeddable, path-free overview directly from Slate for the getting-started page.
		Host->Resize(FVector2f(994.f, 570.f));
		Editor->PositionSelectionTools(Editor->GetCachedGeometry());
		TestTrue(TEXT("A compact introductory view keeps the item commands visible"), DrawState(Prefix + TEXT("Workshop"))
			&& Editor->SelectionTools->GetVisibility().IsVisible());
		Host->Resize(FVector2f(994.f, 684.f));
		Draw(Host, FString(), FString());
		Combo(TEXT("MDHarbor.List.Tools"), TEXT("ListMenu"));
		Editor->SelectSingleBlock(4);
		TestTrue(TEXT("Capture image tools"), DrawState(Prefix + TEXT("Image")));
		Combo(TEXT("MDHarbor.Image.Menu"), TEXT("ImageMenu"));
		Combo(TEXT("MDHarbor.Block.Move"), TEXT("MoveMenu"));
		Combo(TEXT("MDHarbor.Block.Actions"), TEXT("BlockMenu"));
		Host->Resize(FVector2f(360.f, 642.f));
		TestTrue(TEXT("Narrow image still has a move menu"), DrawState(Prefix + TEXT("DockedImage")));
		const TSharedPtr<SWidget> MoveMenu = FindControl<SWidget>(Editor, TEXT("MDHarbor.Block.Move"), TEXT("SMDHarborComboButton"));
		const TSharedPtr<SWidget> MoreMenu = FindControl<SWidget>(Editor, TEXT("MDHarbor.Block.Actions"), TEXT("SMDHarborComboButton"));
		TestTrue(TEXT("A narrow toolbar keeps a labelled Move command and the full actions button"), MoveMenu && MoreMenu
			&& MoveMenu->GetCachedGeometry().GetLocalSize().X > 55.f && MoreMenu->GetCachedGeometry().GetLocalSize().X >= 20.f
			&& MoreMenu->GetCachedGeometry().GetAbsolutePosition().X >= MoveMenu->GetCachedGeometry().GetAbsolutePosition().X
				+ MoveMenu->GetCachedGeometry().GetAbsoluteSize().X - 1.f);
		Combo(TEXT("MDHarbor.Block.Move"), TEXT("DockedMove"));
		Editor->ClearBlockSelection();
		if (!Select(1, INDEX_NONE, 0, 4))
		{
			return false;
		}
		TestTrue(TEXT("Narrow layout keeps a floating bar"), DrawState(Prefix + TEXT("DockedText"))
			&& Editor->SelectionTools->GetVisibility().IsVisible());
		TestTrue(TEXT("Selections with no free side space dock above the content"), Editor->bDockSelectionTools);
		const FGeometry& View = Editor->GetCachedGeometry();
		const FGeometry& Bar = Editor->SelectionTools->GetCachedGeometry();
		const auto TopLeft = View.AbsoluteToLocal(Bar.LocalToAbsolute(FVector2D::ZeroVector));
		const auto BottomRight = View.AbsoluteToLocal(Bar.LocalToAbsolute(Bar.GetLocalSize()));
		TestTrue(TEXT("Selection tools fit inside the narrow viewport"), TopLeft.X >= 0 && TopLeft.Y >= 0
			&& BottomRight.X <= View.GetLocalSize().X + 1 && BottomRight.Y <= View.GetLocalSize().Y + 1);
		Editor->SelectSingleBlock(4);
		Editor->SetImageLayout(4, {FMDHarborImageLayout::EMode::Fill});
		TestTrue(TEXT("Narrow fit-to-width image"), DrawState(Prefix + TEXT("DockedFill")));
		Host->Resize(FVector2f(994.f, 684.f));
		TestTrue(TEXT("Wide fit-to-width image"), DrawState(Prefix + TEXT("WideFill")));

		// Route both halves of a click through Slate with a layout update between press and release.
		// The editor must not remove the captured button as keyboard focus changes.
		const auto ClickMarker = [&](const TSharedPtr<SWidget>& Tools, bool bFloating)
		{
			const TSharedPtr<SButton> Button = FindButton(Tools.ToSharedRef(), TEXT("MDHarbor.Text.Highlight"));
			if (!TestTrue(TEXT("The selected text has a clickable marker"), Button && Button->IsEnabled()))
			{
				return false;
			}
			const FGeometry& Geometry = Button->GetCachedGeometry();
			const FVector2D At = Geometry.LocalToAbsolute(Geometry.GetLocalSize() * .5f);
			// The hit-test grid supplies both geometry and the per-widget pointer positions required by the router.
			TArray<FWidgetAndPointer> Hit = Host->GetHittestGrid().GetBubblePath(At, 0.f, false);
			const FWidgetPath Path(Hit);
			if (!TestTrue(TEXT("Hit the visible marker, not an overlapping control"), Path.ContainsWidget(Button.Get())))
			{
				return false;
			}
			const TSet<FKey> Pressed{EKeys::LeftMouseButton};
			const TSet<FKey> Released;
			const FPointerEvent Down(FSlateApplication::CursorPointerIndex, At, At, Pressed, EKeys::LeftMouseButton, 0.f, FModifierKeysState());
			const FPointerEvent Up(FSlateApplication::CursorPointerIndex, At, At, Released, EKeys::LeftMouseButton, 0.f, FModifierKeysState());
			Button->OnMouseEnter(Geometry, Down);
			const bool bHandled = Slate.RoutePointerDownEvent(Path, Down).IsEventHandled();
			Editor->PositionSelectionTools(Editor->GetCachedGeometry());
			const bool bStable = Tools->GetVisibility().IsVisible() && Button->HasMouseCapture()
				&& Editor->SelectionTools->GetVisibility().IsVisible() == bFloating;
			const bool bReleased = Slate.RoutePointerUpEvent(Path, Up).IsEventHandled();
			Button->OnMouseLeave(Up);
			return bHandled && bStable && bReleased && !Button->HasMouseCapture();
		};
		// A long line fills the page. Keep the full toolbar at its existing position.
		const FString Long = TEXT("確認用の控えは正午までに。") + FString::ChrN(110, TEXT('A'));
		Editor->SetMarkdownText(Long);
		Draw(Host, FString(), FString());
		if (!Select(0, INDEX_NONE, 0, 6))
		{
			return false;
		}
		Draw(Host, FString(), FString());
		TestTrue(TEXT("Wide selections leave existing commands in place"),
			!Editor->bDockSelectionTools && !Editor->SelectionTools->GetVisibility().IsVisible()
			&& ClickMarker(Editor->FormatTools, false) && Editor->GetMarkdownText().StartsWith(TEXT("<mark>確認用の控え</mark>")));

		// A short line has room for a side palette. The click must apply to the original range exactly once.
		Editor->SetMarkdownText(TEXT("Apply once"));
		Draw(Host, FString(), FString());
		if (!Select(0, INDEX_NONE, 0, 5))
		{
			return false;
		}
		Draw(Host, FString(), FString());
		TestTrue(TEXT("A floating marker survives mouse-down and applies on release"),
			!Editor->bDockSelectionTools && ClickMarker(Editor->SelectionTools, true)
			&& Editor->GetMarkdownText() == TEXT("<mark>Apply</mark> once"));
	}
	return true;
}

#endif
