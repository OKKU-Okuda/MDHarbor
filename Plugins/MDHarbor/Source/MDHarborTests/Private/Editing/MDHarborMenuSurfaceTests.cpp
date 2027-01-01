/** @file Check actual menu pixels, placement and dismissal on an isolated Slate window. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Brushes/SlateColorBrush.h"
#include "Framework/Commands/GenericCommands.h"
#include "Framework/Commands/UICommandInfo.h"
#include "Input/HittestGrid.h"
#include "InputCoreTypes.h"
#include "Layout/WidgetPath.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Support/MDHarborRenderFixture.h"
#include "Support/MDHarborTestControls.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Controls/SMDHarborTextBox.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/SMultiLineEditableText.h"

namespace MDHarborMenuSurfaceTestsPrivate
{
	/** Read only an offscreen test window. Back-buffer alpha is not meaningful on every RHI. */
	struct FPopupFrame
	{
		TArray<FColor> Pixels;
		FIntVector Size = FIntVector::ZeroValue;

		/** Capture a reference frame independently of the optional gallery files. */
		bool Read(const TSharedRef<SWindow>& Window)
		{
			return FSlateApplication::Get().TakeScreenshot(Window, Pixels, Size)
				&& Size.X > 0 && Size.Y > 0 && Pixels.Num() == Size.X * Size.Y;
		}

		/** Compare the four corners with the pixels underneath, and check that the card itself is visible. */
		bool HasRoundedCard(const TSharedRef<SWindow>& Window, const TSharedPtr<SWidget>& Card) const
		{
			FPopupFrame After;
			if (!Card || !After.Read(Window) || After.Size != Size)
			{
				return false;
			}
			const FGeometry& Geometry = Card->GetCachedGeometry();
			const FVector2D Origin = Window->GetPositionInScreen();
			const FVector2D TopLeft = Geometry.LocalToAbsolute(FVector2D::ZeroVector) - Origin;
			const FVector2D BottomRight = Geometry.LocalToAbsolute(Geometry.GetLocalSize()) - Origin;
			const int32 Left = FMath::RoundToInt(TopLeft.X);
			const int32 Right = FMath::RoundToInt(BottomRight.X) - 1;
			const int32 Top = FMath::RoundToInt(TopLeft.Y);
			const int32 Bottom = FMath::RoundToInt(BottomRight.Y) - 1;
			if (Left < 0 || Top < 0 || Right >= Size.X || Bottom >= Size.Y || Right - Left < 40 || Bottom - Top < 40)
			{
				return false;
			}

			const auto Matches = [&](int32 X, int32 Y)
			{
				const int32 Index = Y * Size.X + X;
				const FColor& A = Pixels[Index];
				const FColor& B = After.Pixels[Index];
				return FMath::Abs(A.R - B.R) <= 2 && FMath::Abs(A.G - B.G) <= 2 && FMath::Abs(A.B - B.B) <= 2;
			};
			// A stock outline or a second rectangular fill will change at least one of these pixels.
			return Matches(Left, Top) && Matches(Right, Top) && Matches(Left, Bottom) && Matches(Right, Bottom)
				&& Matches(Left + 1, Top + 1) && Matches(Right - 1, Bottom - 1)
				&& !Matches(Left + 3, (Top + Bottom) / 2);
		}
	};

	/** Route a real Slate press and release without moving the desktop pointer. */
	static bool Click(const TSharedRef<SWindow>& Window, FVector2D At, FKey Button, TSharedPtr<SButton> Hover = {})
	{
		FSlateApplication& Slate = FSlateApplication::Get();
		TArray<FWidgetAndPointer> Hit = Window->GetHittestGrid().GetBubblePath(At, 0.f, false);
		const FWidgetPath Path(Hit);
		if (!Path.IsValid())
		{
			return false;
		}
		const TSet<FKey> Pressed{Button};
		const TSet<FKey> Released;
		const FPointerEvent Down(FSlateApplication::CursorPointerIndex, At, At, Pressed, Button, 0.f, FModifierKeysState());
		const FPointerEvent Up(FSlateApplication::CursorPointerIndex, At, At, Released, Button, 0.f, FModifierKeysState());
		if (Hover && !Path.ContainsWidget(Hover.Get()))
		{
			return false;
		}
		// ProcessMouseButtonDownEvent sends outside-click notifications before calling the route API.
		Slate.GetPopupSupport().SendNotifications(Path);
		if (Hover)
		{
			Hover->OnMouseEnter(Hover->GetCachedGeometry(), Down);
		}
		const bool bPressed = Slate.RoutePointerDownEvent(Path, Down).IsEventHandled();
		const bool bReleased = Slate.RoutePointerUpEvent(Path, Up).IsEventHandled();
		if (Hover)
		{
			Hover->OnMouseLeave(Up);
		}
		return bPressed && bReleased;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborMenuSurfaceTest, "MDHarbor.Slate.PopupSurfaces",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

/** Validate both editor invocation paths and the separate combo-button host. */
bool FMDHarborMenuSurfaceTest::RunTest(const FString&)
{
	using namespace MDHarborMenuSurfaceTestsPrivate;
	using namespace MDHarborRenderTests;
	using namespace MDHarborTestControls;
	FSlateApplication& Slate = FSlateApplication::Get();
	if (!Slate.IsRenderingOffScreen() || !FParse::Param(FCommandLine::Get(), TEXT("MDHarborTestRendering")))
	{
		AddInfo(TEXT("Pass -RenderOffscreen -MDHarborTestRendering to check popup compositing."));
		return true;
	}

	FString Folder;
	if (!BeginCapture(Folder, TEXT("popup gallery")))
	{
		return false;
	}
	const TSharedRef<SMDHarborTextBox> Field = SNew(SMDHarborTextBox).Text(FText::FromString(TEXT("Bridge plans")));
	const TSharedRef<SBorder> Card = SNew(SBorder).BorderImage(MDHarborStyle::Card()).Padding(0.f)
		[SNew(SBox).WidthOverride(246.f).HeightOverride(110.f)];
	const TSharedRef<SMDHarborComboButton> Combo = SNew(SMDHarborComboButton).Text(FText::FromString(TEXT("Options")))
		.OnGetMenuContent_Lambda([Card]() -> TSharedRef<SWidget> { return Card; });
	const FSlateColorBrush Background(FLinearColor(.21f, .13f, .08f));
	const TSharedRef<SWindow> Host = SNew(SWindow).ClientSize(FVector2f(760.f, 620.f))
		.AutoCenter(EAutoCenter::None).ScreenPosition(FVector2f(120.f, 76.f))
		.AdjustInitialSizeAndPositionForDPIScale(false).CreateTitleBar(false)
		[
			SNew(SBorder).BorderImage(&Background).Padding(44.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[Combo]
				+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 18.f, 0.f, 0.f)[Field]
			]
		];
	Slate.AddWindow(Host);
	ON_SCOPE_EXIT
	{
		Slate.DismissAllMenus();
		Host->SetContent(SNullWidget::NullWidget);
		Slate.DestroyWindowImmediately(Host);
	};
	const auto Paint = [&](const FString& Name = FString())
	{
		return Draw(Host, FString(), FString()) && Draw(Host, Name.IsEmpty() ? FString() : Folder, Name);
	};
	const auto Menu = [&]() { return FindControl<SWidget>(Host, NAME_None, TEXT("SMDHarborMenu")); };
	const TSharedPtr<SMultiLineEditableText> Input = FindControl<SMultiLineEditableText>(Field, NAME_None, TEXT("SMultiLineEditableText"));
	if (!Input || !Paint())
	{
		return false;
	}
	Slate.SetKeyboardFocus(Field);
	Field->SelectText(FTextLocation(0, 0), FTextLocation(0, 6));
	FPopupFrame Before;
	if (!Paint() || !Before.Read(Host))
	{
		return false;
	}

	// The window has a nonzero desktop origin. Adding that offset twice must fail the position check.
	const FVector2D Caret = Field->TextPosition(Field->GetCursorLocation(), true);
	const FModifierKeysState Shift(true, false, false, false, false, false, false, false, false);
	const FKeyEvent Keyboard(EKeys::F10, Shift, 0, false, 0, 0);
	if (!Field->OnPreviewKeyDown(Field->GetCachedGeometry(), Keyboard).IsEventHandled() || !Paint(TEXT("Keyboard")))
	{
		return false;
	}
	const TSharedPtr<SWidget> AtCaret = Menu();
	TestTrue(TEXT("Keyboard menu begins at the caret"), AtCaret
		&& FVector2D(AtCaret->GetCachedGeometry().GetAbsolutePosition()).Equals(Caret, 1.5));
	TestTrue(TEXT("Only the rounded keyboard card covers the field"), Before.HasRoundedCard(Host, AtCaret));
	Slate.DismissAllMenus();
	if (!Paint() || !Before.Read(Host))
	{
		return false;
	}

	// Route through the native text layout, including selection, capture and the opening delegate.
	const FVector2D Point = (Field->TextPosition(FTextLocation(0, 2)) + Field->TextPosition(FTextLocation(0, 2), true)) * .5;
	if (!TestTrue(TEXT("Slate routes the native context click"), Click(Host, Point, EKeys::RightMouseButton))
		|| !Paint(TEXT("Pointer")))
	{
		return false;
	}
	const TSharedPtr<SWidget> AtPointer = Menu();
	TestTrue(TEXT("Right-click menu begins at the press"), AtPointer
		&& FVector2D(AtPointer->GetCachedGeometry().GetAbsolutePosition()).Equals(Point, 1.5));
	TestTrue(TEXT("The pointer card has four transparent corners"), Before.HasRoundedCard(Host, AtPointer));
	TestTrue(TEXT("Clicking selected text keeps focus and selection but releases capture"),
		Input->HasKeyboardFocus() && !Input->HasMouseCapture() && Field->HasOpenTextMenu()
		&& Field->GetSelectedText().ToString() == TEXT("Bridge"));

	// The visible command must be hit at its painted position without committing the field.
	if (!AtPointer)
	{
		return false;
	}
	const TSharedPtr<SButton> SelectAll = FindCommand(AtPointer.ToSharedRef(), FGenericCommands::Get().SelectAll->GetLabel());
	if (!TestTrue(TEXT("Select All is available"), SelectAll && SelectAll->IsEnabled()))
	{
		return false;
	}
	const FGeometry& Row = SelectAll->GetCachedGeometry();
	const FVector2D Center = Row.LocalToAbsolute(Row.GetLocalSize() * .5f);
	TestTrue(TEXT("The visible button handles a pointer click"), Click(Host, Center, EKeys::LeftMouseButton, SelectAll));
	if (!Paint())
	{
		return false;
	}
	TestTrue(TEXT("Choosing Select All keeps the input focused"), Input->HasKeyboardFocus()
		&& Field->GetSelectedText().ToString() == TEXT("Bridge plans"));
	TestTrue(TEXT("Dismissal removes the overlay"), !Menu() && !Slate.AnyMenusVisible() && !Field->HasOpenTextMenu());

	// A popup near both edges needs to flip and fit within the active client area.
	const FGeometry& Bounds = Input->GetCachedGeometry();
	const FVector2D Edge = Bounds.LocalToAbsolute(Bounds.GetLocalSize() - FVector2f(8.f, 8.f));
	if (!Click(Host, Edge, EKeys::RightMouseButton) || !Paint(TEXT("Edge")))
	{
		return false;
	}
	const TSharedPtr<SWidget> NearEdge = Menu();
	TestTrue(TEXT("Menu at the lower right remains inside the window"), NearEdge
		&& Host->GetClientRectInScreen().ContainsRect(NearEdge->GetCachedGeometry().GetLayoutBoundingRect()));
	// Clicking the field outside the popup must dismiss it and leave ordinary editing available.
	TestTrue(TEXT("A click outside the popup reaches the field"), Click(Host, Point, EKeys::LeftMouseButton));
	if (!Paint())
	{
		return false;
	}
	TestTrue(TEXT("An outside click dismisses the popup"), !Menu() && !Slate.AnyMenusVisible());
	Slate.DismissAllMenus();

	// A combo has a second border in addition to the optional background in the Slate menu stack.
	if (!Paint() || !Before.Read(Host))
	{
		return false;
	}
	Combo->SetIsOpen(true, false);
	if (!Paint(TEXT("Combo")))
	{
		return false;
	}
	TestTrue(TEXT("The dropdown has no rectangular combo or menu backdrop"),
		Combo->IsOpen() && Before.HasRoundedCard(Host, Card));
	Combo->SetIsOpen(false);

	// Change only the synthetic window. No global application or desktop scaling preference is touched.
	for (const float Factor : {1.25f, 1.5f})
	{
		Host->SetDPIScaleFactor(Factor);
		if (!FMath::IsNearlyEqual(Host->GetDPIScaleFactor(), Factor))
		{
			AddInfo(TEXT("This window backend does not expose a DPI override."));
			break;
		}
		Host->Invalidate(EInvalidateWidgetReason::Prepass);
		if (!Paint())
		{
			return false;
		}
		Slate.SetKeyboardFocus(Field);
		Field->SelectText(FTextLocation(0, 0), FTextLocation(0, 6));
		if (!Paint() || !Before.Read(Host))
		{
			return false;
		}
		const FVector2D Origin = Field->TextPosition(Field->GetCursorLocation(), true);
		const FString Name = FString::Printf(TEXT("Scale%d"), FMath::RoundToInt(Factor * 100.f));
		if (!Field->OnPreviewKeyDown(Field->GetCachedGeometry(), Keyboard).IsEventHandled() || !Paint(Name))
		{
			return false;
		}
		const TSharedPtr<SWidget> Scaled = Menu();
		TestTrue(Name + TEXT(" aligns the painted card with the caret"), Scaled
			&& FVector2D(Scaled->GetCachedGeometry().GetAbsolutePosition()).Equals(Origin, 1.5));
		TestTrue(Name + TEXT(" keeps the corners clear"), Before.HasRoundedCard(Host, Scaled));
		Slate.DismissAllMenus();
	}
	return true;
}

#endif
