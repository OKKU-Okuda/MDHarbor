/** @file Register the editor-only authoring module. */
#include "Modules/ModuleManager.h"

// Generation and validation are opt-in. Opening the project never replaces authored content.
IMPLEMENT_MODULE(FDefaultModuleImpl, MDHarborSampleEditor);
