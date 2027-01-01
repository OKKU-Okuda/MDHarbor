/** @file Portable Mermaid examples available only in the optional renderer. */
#include "Preview/MDHarborMermaidSamples.h"

#if WITH_CEF3

#define LOCTEXT_NAMESPACE "MDHarborMermaid"

namespace MDHarborMermaid
{
	/** Offer examples only on demand. Inserting a fence alone never changes its contents. */
	const TArray<FSample>& Samples()
	{
		static const TArray<FSample> Examples = {
			{LOCTEXT("Flowchart", "Flowchart"), TEXT("flowchart LR\n    A[Gather] --> B[Craft]\n    B --> C[Deliver]")},
			{LOCTEXT("Sequence", "Sequence"), TEXT("sequenceDiagram\n    Player->>Workshop: Place order\n    Workshop-->>Player: Item ready")},
			{LOCTEXT("State", "State diagram"), TEXT("stateDiagram-v2\n    [*] --> Idle\n    Idle --> Working: Start\n    Working --> Idle: Finish")}
		};
		return Examples;
	}
}

#undef LOCTEXT_NAMESPACE
#endif // WITH_CEF3
