/** @file Lists commands, including their aliases and keyboard insertion rules. */
#include "Extensions/Commands/Catalog/MDHarborCatalog.h"

#define LOCTEXT_NAMESPACE "SMDHarborMarkdownEditor"

namespace MDHarborCatalog
{
	/** Declare the lists group together so a change applies to the menu and all shortcuts. */
	void FCatalog::AddLists()
	{
		Add(60, TEXT("/checklist"), EType::CheckList, LOCTEXT("SlashChecklist", "Checklist"),
			LOCTEXT("SlashChecklistDesc", "Insert a checklist item"))
			.Shortcuts({TEXT("[]"), TEXT("[ ]"), TEXT("- [ ]"), TEXT("- [x]")})
			.Cell(TEXT("- [ ] "))
			.Prepare([](FBlock& Block, const FString& Text)
			{
				if (Block.CheckedStates.Num())
				{
					Block.CheckedStates[0] = Text.TrimEnd().Equals(TEXT("- [x]"), ESearchCase::IgnoreCase);
				}
			});
		Add(70, TEXT("/list"), EType::BulletList, LOCTEXT("SlashBulletList", "Bulleted list"),
			LOCTEXT("SlashBulletListDesc", "Insert a bulleted list"), TEXT("bullet"))
			.Aliases({TEXT("/bullet")})
			.Shortcuts({TEXT("*"), TEXT("-")})
			.Cell(TEXT("- "));
		Add(80, TEXT("/numbered"), EType::NumberedList, LOCTEXT("SlashNumberedList", "Numbered list"),
			LOCTEXT("SlashNumberedListDesc", "Insert a numbered list"), TEXT("ordered"))
			.Aliases({TEXT("/ordered")})
			.Shortcuts({TEXT("1.")})
			.Cell(TEXT("1. "));
	}
}

#undef LOCTEXT_NAMESPACE
