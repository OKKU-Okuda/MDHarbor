/** @file Present document context menus on Slate's menu stack with a single painted surface. */
#include "UI/Controls/MDHarborMenu.h"

#include "Framework/Application/IMenu.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/ArrangedChildren.h"
#include "Layout/LayoutUtils.h"
#include "Layout/WidgetPath.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SWindow.h"

/** Host one popup in its owner's overlay. Leave clicks outside the card to the underlying window. */
class SMDHarborMenuHost final : public SCompoundWidget, public IMenuHost
{
public:
	SLATE_BEGIN_ARGS(SMDHarborMenuHost) {}
	SLATE_END_ARGS()

	/** Use the card's rounded fill and stroke instead of a second rectangular Slate background. */
	void Construct(const FArguments&, const TSharedRef<SWindow>& InWindow, FVector2D InScreenPosition)
	{
		Window = InWindow;
		// Desktop coordinates include the window origin. Slate's paint geometry is window-relative.
		Anchor = InWindow->GetLocalToScreenTransform().Inverse().TransformPoint(FVector2f(InScreenPosition));
		bShowMenuBackground = false;
		SetVisibility(EVisibility::SelfHitTestInvisible);
		SetCanTick(false);
	}

	/** Attach Slate's focus and dismissal wrapper after the stack accepts the popup. */
	void Attach(const TSharedRef<SWidget>& Wrapped)
	{
		ChildSlot[Wrapped];
	}

	/** Return the window that contains the menu. */
	virtual TSharedPtr<SWindow> GetMenuWindow() const override { return Window.Pin(); }

	/** Return whether the menu participates in the application menu stack. */
	virtual bool UsingApplicationMenuStack() const override { return true; }

	/** Detach this hosted popup when Slate dismisses its menu. */
	virtual void OnMenuDismissed() override
	{
		// A command can open another menu during dismissal. Only this overlay belongs to the outgoing menu.
		if (const TSharedPtr<SWindow> Owner = Window.Pin())
		{
			Owner->RemoveOverlaySlot(AsShared());
		}
	}

	/** Return the widget's desired size for the supplied layout scale. */
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

	/** Arrange the visible children within the geometry allotted by the parent. */
	virtual void OnArrangeChildren(const FGeometry& Geometry, FArrangedChildren& Children) const override
	{
		// Refit the live card on panel changes, window resizes and DPI changes.
		const TSharedPtr<SWindow> Owner = Window.Pin();
		const TSharedRef<SWidget> Content = ChildSlot.GetWidget();
		if (!Owner || !Children.Accepts(Content->GetVisibility()))
		{
			return;
		}

		// Resolve the client bounds in the overlay's coordinates, excluding window decorations.
		const FSlateLayoutTransform ToLocal = Owner->GetLocalToScreenTransform().Inverse();
		const FSlateRect Client = TransformRect(ToLocal, Owner->GetClientRectInScreen())
			.IntersectionWith(FSlateRect(FVector2f::ZeroVector, Geometry.GetLocalSize()));
		const FVector2f Size = FVector2f(Content->GetDesiredSize()).ComponentMin(Client.GetSize());
		if (Size.X <= 0.f || Size.Y <= 0.f)
		{
			return;
		}
		const FVector2f Position = ComputePopupFitInRect(FSlateRect(Anchor, Anchor),
			FSlateRect(Anchor, Anchor + Size), Orient_Vertical, Client);
		Children.AddWidget(Geometry.MakeChild(Content, Size, FSlateLayoutTransform(Position)));
	}

private:
	TWeakPtr<SWindow> Window; /**< The overlay owns this host, never retain the window in return. */
	FVector2f Anchor; /**< Position relative to the window, retained when the window moves. */
};

/** Keep native menu semantics while allowing the document to supply all visible chrome. */
TSharedPtr<IMenu> FMDHarborMenu::OpenContext(const TSharedRef<SWidget>& Owner,
	const TSharedRef<SWidget>& Content, FVector2D Screen, bool bFocusMenu)
{
	FSlateApplication& Slate = FSlateApplication::Get();
	FWidgetPath Path;
	if (!Slate.GeneratePathToWidgetUnchecked(Owner, Path))
	{
		return {};
	}
	const TSharedRef<SWindow> Window = Path.GetWindow();
	if (!Window->HasOverlay())
	{
		return {};
	}

	// Hosted menus opt out of Menu.Background and Menu.Outline without changing editor-wide styles.
	const TSharedRef<SMDHarborMenuHost> Host = SNew(SMDHarborMenuHost, Window, Screen);
	TSharedPtr<SWidget> Wrapped;
	const TSharedPtr<IMenu> Popup = Slate.PushHostedMenu(Owner, Path, Host, Content, Wrapped,
		FPopupTransitionEffect(FPopupTransitionEffect::ContextMenu), EShouldThrottle::Yes);
	if (!Popup || !Wrapped)
	{
		return {};
	}
	// A nested form may request focus synchronously, before the window's next layout pass.
	// Slate must already be able to build a widget path through a non-empty popup.
	Wrapped->SlatePrepass(Window->GetLocalToScreenTransform().GetScale());
	Host->Attach(Wrapped.ToSharedRef());
	Window->AddOverlaySlot()[Host];
	if (bFocusMenu)
	{
		Slate.SetKeyboardFocus(Content, EFocusCause::SetDirectly);
	}
	return Popup;
}
