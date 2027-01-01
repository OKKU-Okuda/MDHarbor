/** @file Resolves docked and temporary panels from the available space and user choices. */
#pragma once

#include "CoreMinimal.h"
#include "Layout/Margin.h"

/** Shared arrangement policy for the main window and side-by-side Markdown preview. */
struct FMDHarborLayout
{
	/** The two inspector views share a single right-hand slot. */
	enum class EPanel : uint8 { None, Outline, References };

	/** A drawer keeps the document at its existing width to avoid a second text reflow. */
	struct FRegions
	{
		float Library = 0.f; /**< Width of the library or zero when hidden. */
		float Inspector = 0.f; /**< Width of the inspector or zero when hidden. */
		bool bLibraryOverlay = false; /**< Show the library over a narrow sheet. */
		bool bInspectorOverlay = false; /**< Show the inspector over a narrow sheet. */

		/** Reserve space only for permanently docked panels. */
		FMargin Body() const
		{
			return FMargin(bLibraryOverlay ? 0.f : Library, 0.f, bInspectorOverlay ? 0.f : Inspector, 0.f);
		}
	};

	EPanel Panel = EPanel::None; /**< Requested inspector page. */
	bool bFocus = false; /**< Temporarily suppress surrounding navigation. */
	bool bLibrary = true; /**< Keep the library docked when space allows. */
	bool bPeek = false; /**< Explicitly show the library drawer on a narrow dock. */

	/** Stack narrow editors unless the dock is too shallow for two usable panes. */
	static EOrientation SplitOrientation(float Width, float Height)
	{
		return Width < 790.f && Height >= 300.f ? Orient_Vertical : Orient_Horizontal;
	}

	/** Put commands below the field when translated controls could leave less than 176 units of typing space. */
	static EOrientation FindOrientation(float Width)
	{
		return Width < 528.f ? Orient_Vertical : Orient_Horizontal;
	}

	/** Reserve the fixed search actions first, then allow a short count or a localized status. */
	static float FindCounterWidth(float Width)
	{
		return FMath::Clamp(Width - 248.f, 42.f, 104.f);
	}

	/** Keep enough room for search fields and translated inspector headings. */
	static float PanelWidth(float Width)
	{
		return FMath::Min(Width, FMath::Clamp(Width * .24f, 290.f, 352.f));
	}

	/** Keep at least 560 layout units for the sheet and let an explicit drawer take priority. */
	FRegions Resolve(float Width, bool bHasDocument) const
	{
		FRegions Out;
		if (Width <= 0.f || (bFocus && bHasDocument))
		{
			return Out;
		}

		constexpr float MinimumBody = 560.f;
		if (bHasDocument && Panel != EPanel::None && !bPeek)
		{
			Out.Inspector = PanelWidth(Width);
			Out.bInspectorOverlay = Width < MinimumBody + Out.Inspector;
		}
		const float LibraryWidth = FMath::Min(Width, FMath::Clamp(Width * .214f, 244.f, 300.f));
		const bool bCanDock = Width >= FMath::Max(880.f, MinimumBody + LibraryWidth) + Out.Inspector;
		if (bPeek || (bLibrary && (bCanDock || !bHasDocument)))
		{
			Out.Library = LibraryWidth;
			Out.bLibraryOverlay = !bCanDock && (bHasDocument || Width < 610.f);
		}
		return Out;
	}

	/** A temporary peek on a small window preserves the wide-screen visibility preference. */
	void ToggleLibrary(float Width, bool bHasDocument)
	{
		const FRegions Before = Resolve(Width, bHasDocument);
		bFocus = false;
		if (bPeek)
		{
			bPeek = false;
		}
		else if (Before.Library > 0.f)
		{
			bLibrary = false;
		}
		else
		{
			const bool bWasEnabled = bLibrary;
			bLibrary = true;
			if (Resolve(Width, bHasDocument).Library == 0.f)
			{
				bLibrary = bWasEnabled;
				bPeek = true;
			}
		}
	}

	/** Open one inspector view and dismiss any temporary library drawer. */
	void Show(EPanel Value)
	{
		bFocus = false;
		bPeek = false;
		Panel = Value;
	}

	/** Suppress side panels without losing the user's chosen arrangement. */
	void ToggleFocus()
	{
		bPeek = false;
		bFocus = !bFocus;
	}
};
