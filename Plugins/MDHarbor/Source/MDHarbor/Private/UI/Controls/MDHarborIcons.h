/** @file Shared vector brushes for MDHarbor and its contributions to Unreal menus. */
#pragma once

#include "Textures/SlateIcon.h"
#include "UI/Controls/SMDHarborIcon.h"

namespace MDHarborIcons
{
	/** Bind plugin resources before registering tab spawners or menu extensions. */
	void Register();

	/** Remove the style set after the last UI owner has been detached. */
	void Unregister();

	/** Return the shared vector brush or null for an absent or unrecognized glyph. */
	MDHARBOR_API const FSlateBrush* Brush(EMDHarborIcon Icon);

	/** Resolve both Unreal icon sizes through the plugin's style set. */
	MDHARBOR_API FSlateIcon ForMenu(EMDHarborIcon Icon);
}
