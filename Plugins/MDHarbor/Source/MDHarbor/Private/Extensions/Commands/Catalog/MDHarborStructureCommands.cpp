/** @file Structure commands, including their aliases and keyboard insertion rules. */
#include "Extensions/Commands/Catalog/MDHarborCatalog.h"

#define LOCTEXT_NAMESPACE "SMDHarborMarkdownEditor"

namespace MDHarborCatalog
{
	/** Declare the structure group together so a change applies to the menu and all shortcuts. */
	void FCatalog::AddStructure()
	{
		Add(50, TEXT("/table"), EType::Table, LOCTEXT("SlashTable", "Table"),
			LOCTEXT("SlashTableDesc", "Insert an editable table"));
		Add(120, TEXT("/note"), EType::Note, LOCTEXT("SlashNote", "Callout"),
			LOCTEXT("SlashNoteDesc", "Insert a note"), TEXT("info"))
			.Aliases({TEXT("/info")})
			.Target(TEXT("info"));
		Add(130, TEXT("/hr"), EType::HorizontalRule, LOCTEXT("SlashRule", "Divider"),
			LOCTEXT("SlashRuleDesc", "Insert a horizontal rule"), TEXT("rule"))
			.Aliases({TEXT("/rule")})
			.Shortcuts({TEXT("---"), TEXT("***")}, true)
			.Cell(TEXT("---"));
		Add(240, TEXT("/details"), EType::Details, LOCTEXT("SlashDetails", "Collapsible section"),
			LOCTEXT("SlashDetailsDesc", "Insert a collapsible section"));
		Add(250, TEXT("/warn"), EType::Note, LOCTEXT("SlashWarn", "Warning"),
			LOCTEXT("SlashWarnDesc", "Insert a warning"))
			.Target(TEXT("warn"));
		Add(260, TEXT("/alert"), EType::Note, LOCTEXT("SlashAlert", "Alert"),
			LOCTEXT("SlashAlertDesc", "Insert an alert"))
			.Target(TEXT("alert"));
	}
}

#undef LOCTEXT_NAMESPACE
