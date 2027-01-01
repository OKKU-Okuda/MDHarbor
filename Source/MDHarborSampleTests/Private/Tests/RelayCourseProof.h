/** @file Opt-in entry point for the standalone course check. */
#pragma once

#include "Delegates/Delegate.h"

namespace Skyloom
{
	/** Install a local input driver only for an unattended game launched with -SkyloomProof. */
	FDelegateHandle InstallCourseProof();
}
