/** @file Text commands, including their aliases and keyboard insertion rules. */
#include "Extensions/Commands/Catalog/MDHarborCatalog.h"

#define LOCTEXT_NAMESPACE "SMDHarborMarkdownEditor"

namespace MDHarborCatalog
{
	/** Declare the text group together so a change applies to the menu and all shortcuts. */
	void FCatalog::AddText()
	{
		Add(10, TEXT("/paragraph"), EType::Paragraph, LOCTEXT("SlashParagraph", "Paragraph"),
			LOCTEXT("SlashParagraphDesc", "Insert a plain paragraph"), TEXT("text"))
			.Aliases({TEXT("/text")})
			.Cell(TEXT(""));
		Add(20, TEXT("/h1"), EType::Heading, LOCTEXT("SlashH1", "Heading 1"),
			LOCTEXT("SlashH1Help", "#  Add a large heading"))
			.Shortcuts({TEXT("#")})
			.Cell(TEXT("# "))
			.Prepare([](FBlock& Block, const FString&) { Block.HeadingLevel = 1; });
		Add(30, TEXT("/h2"), EType::Heading, LOCTEXT("SlashH2", "Heading 2"),
			LOCTEXT("SlashH2Help", "##  Add a medium heading"), TEXT("h heading"))
			.Aliases({TEXT("/h"), TEXT("/heading")})
			.Shortcuts({TEXT("##")})
			.Cell(TEXT("## "))
			.Prepare([](FBlock& Block, const FString&) { Block.HeadingLevel = 2; });
		Add(40, TEXT("/h3"), EType::Heading, LOCTEXT("SlashH3", "Heading 3"),
			LOCTEXT("SlashH3Help", "###  Add a small heading"))
			.Shortcuts({TEXT("###")})
			.Cell(TEXT("### "))
			.Prepare([](FBlock& Block, const FString&) { Block.HeadingLevel = 3; });
		Add(140, TEXT("/quote"), EType::Blockquote, LOCTEXT("SlashQuote", "Quote"),
			LOCTEXT("SlashQuoteDesc", "Insert a quote"))
			.Shortcuts({TEXT(">")})
			.Cell(TEXT("> "));
	}
}

#undef LOCTEXT_NAMESPACE
