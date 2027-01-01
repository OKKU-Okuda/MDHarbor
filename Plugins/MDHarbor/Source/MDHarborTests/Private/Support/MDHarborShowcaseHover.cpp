/** @file Capture the native Slate tooltip and row actions of a visible reference, without device input. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Support/MDHarborShowcaseCapture.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Text/ILayoutBlock.h"
#include "Framework/Text/IRun.h"
#include "Framework/Text/SlateTextLayout.h"
#include "InputCoreTypes.h"
#include "Layout/Children.h"
#include "Layout/LayoutUtils.h"
#include "Misc/ScopeExit.h"
#include "Support/MDHarborTestsLog.h"
#include "UI/Controls/SMDHarborTextBox.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/IToolTip.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/SMultiLineEditableText.h"

namespace MDHarborShowcaseHoverPrivate
{
	/** Collect both standalone references and links in ordinary read-only paragraphs. */
	static void CollectFields(const TSharedRef<SWidget>& Widget, TArray<TSharedRef<SMDHarborTextBox>>& Fields)
	{
		if (!Widget->GetVisibility().IsVisible())
		{
			return;
		}
		if (Widget->GetType() == TEXT("SMDHarborTextBox"))
		{
			const TSharedRef<SMDHarborTextBox> Box = StaticCastSharedRef<SMDHarborTextBox>(Widget);
			if (Box->bClickOpensLink && Box->OnInlineLink)
			{
				Fields.Add(Box);
			}
			return;
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			CollectFields(Children->GetChildAt(Index), Fields);
		}
	}

	/** Locate a rendered member by its destination, independent of line wrapping and translated labels. */
	static TOptional<FVector2D> LinkPoint(const FSlateTextLayout& Layout, const FGeometry& Text, const FGeometry& Viewport,
		const FString& Asset, const FString& Member)
	{
		for (const FTextLayout::FLineView& View : Layout.GetLineViews())
		{
			const float Y = View.OffsetY + Layout.GetVerticalDisplayOffset() + View.TextHeight * .5f;
			for (const TSharedRef<ILayoutBlock>& Block : View.Blocks)
			{
				const FString Target = Block->GetRun()->GetRunInfo().MetaData.FindRef(TEXT("MDHarbor.Link"));
				if (!Target.EndsWith(Member) || !Target.Contains(Asset) || Block->GetBlockSize().X < 2.f)
				{
					continue;
				}
				const float X = Block->GetLocation().X + Block->GetBlockSize().X * .5f;
				const FVector2D Screen = Text.LocalToAbsolute(FVector2D(X, Y) / Layout.GetScale());
				if (Viewport.IsUnderLocation(Screen))
				{
					return Screen;
				}
			}
		}
		return {};
	}

	/** Keep the actual tooltip in the fixture's screenshot instead of opening a separate desktop window. */
	static bool CaptureTip(const TSharedRef<SWindow>& Window, const TSharedRef<IToolTip>& Tip, const FVector2D Screen,
		const FString& Label, const FMDHarborShowcaseCapture::FCapture& Capture)
	{
		Tip->OnOpening();
		ON_SCOPE_EXIT
		{
			Tip->OnClosed();
		};
		const TSharedRef<SWidget> Content = Tip->AsWidget();
		const FSlateLayoutTransform Transform = Window->GetLocalToScreenTransform();
		const FSlateLayoutTransform ToLocal = Transform.Inverse();
		const FVector2f Point = ToLocal.TransformPoint(FVector2f(Screen));
		const FSlateRect Client = TransformRect(ToLocal, Window->GetClientRectInScreen());
		Content->SlatePrepass(Transform.GetScale());
		const FVector2f Size(Content->GetDesiredSize());
		if (Size.X <= 0.f || Size.Y <= 0.f || Size.X > Client.GetSize().X || Size.Y > Client.GetSize().Y)
		{
			return false;
		}

		const FVector2f Anchor = Point + FVector2f(12.f, 20.f);
		const FVector2f Position = ComputePopupFitInRect(FSlateRect(Point, Anchor),
			FSlateRect(Anchor, Anchor + Size), Orient_Vertical, Client);
		Window->AddOverlaySlot().HAlign(HAlign_Left).VAlign(VAlign_Top)
			.Padding(FMargin(Position.X, Position.Y, 0.f, 0.f))[Content];
		ON_SCOPE_EXIT
		{
			Window->RemoveOverlaySlot(Content);
		};
		const FVector2f Pixel = Point * Transform.GetScale();
		UE_LOG(LogMDHarborTests, Display, TEXT("MDH hover %s local=(%.2f,%.2f) pixel=(%.2f,%.2f) scale=%.3f"),
			*Label, Point.X, Point.Y, Pixel.X, Pixel.Y, Transform.GetScale());
		return Capture(Label, Window);
	}
}

/** Hover the highlighted property and following function on the same fixture page as the asset jump. */
bool FMDHarborShowcaseCapture::HoverReferences()
{
	using namespace MDHarborShowcaseHoverPrivate;
	const TSharedPtr<SWindow> Window = FSlateApplication::Get().FindWidgetWindow(Hub);
	const TSharedPtr<SMDHarborMarkdownEditor> Editor = Hub->SheetEditor->Blocks;
	if (!Window || !Window->HasOverlay() || !Editor || !AssetVisible())
	{
		return false;
	}

	TArray<TSharedRef<SMDHarborTextBox>> Fields;
	for (int32 Index = Editor->JumpHighlightBlockIndex; Index < Editor->BlockWidgetsByIndex.Num(); ++Index)
	{
		if (const TSharedPtr<SWidget> Block = Editor->BlockWidgetsByIndex[Index].Pin())
		{
			CollectFields(Block.ToSharedRef(), Fields);
		}
	}
	const auto Hover = [&](const FString& Asset, const FString& Member, const FString& Label)
	{
		for (const TSharedRef<SMDHarborTextBox>& Box : Fields)
		{
			const TSharedPtr<FSlateTextLayout> Layout = Box->VisualLayout.Pin();
			if (!Layout || !Box->EditableText || Layout->GetScale() <= 0.f)
			{
				continue;
			}
			const TOptional<FVector2D> Screen = LinkPoint(*Layout, Box->EditableText->GetCachedGeometry(),
				Editor->BlockList->GetCachedGeometry(), Asset, Member);
			if (!Screen)
			{
				continue;
			}
			// Exercise the real hit test, including the same IME and glyph guards as GetToolTip.
			TGuardValue<FString> PreviousTarget(Box->HoveredReference, FString());
			TGuardValue<TSharedPtr<IToolTip>> PreviousTip(Box->ReferenceTip, nullptr);
			const TSharedPtr<IToolTip> Tip = Box->InlineToolTipAt(*Screen);
			if (!Tip || Tip->IsEmpty() || !Box->HoveredReference.EndsWith(Member) || !Box->HoveredReference.Contains(Asset))
			{
				continue;
			}

			TSharedPtr<SWidget> Row = Box->GetParentWidget();
			while (Row && Row->GetTag() != TEXT("MDHarbor.Reference.Row"))
			{
				Row = Row->GetParentWidget();
			}
			const TSet<FKey> Pressed;
			const FPointerEvent Mouse(0, *Screen, *Screen, Pressed, EKeys::Invalid, 0.f, FModifierKeysState());
			const bool bEnterRow = Row && !Row->IsHovered();
			if (bEnterRow)
			{
				Row->OnMouseEnter(Row->GetCachedGeometry(), Mouse);
			}
			ON_SCOPE_EXIT
			{
				if (bEnterRow)
				{
					Row->OnMouseLeave(Mouse);
				}
			};
			return CaptureTip(Window.ToSharedRef(), Tip.ToSharedRef(), *Screen, Label, Capture);
		}
		UE_LOG(LogMDHarborTests, Error, TEXT("Showcase could not hover the visible reference %s."), *Member);
		return false;
	};

	const bool bProperty = Hover(TEXT("DA_RelayTuning"), TEXT("#property/PulseRadius"), TEXT("HoverProperty"));
	const bool bFunction = Hover(TEXT("BP_Courier"), TEXT("#function/Pulse"), TEXT("HoverFunction"));
	return bProperty && bFunction;
}

#endif // WITH_DEV_AUTOMATION_TESTS
