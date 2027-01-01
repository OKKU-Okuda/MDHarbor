/** @file Media commands, including their aliases and keyboard insertion rules. */
#include "Extensions/Commands/Catalog/MDHarborCatalog.h"

#define LOCTEXT_NAMESPACE "SMDHarborMarkdownEditor"

namespace MDHarborCatalog
{
	/** Declare the media group together so a change applies to the menu and all shortcuts. */
	void FCatalog::AddMedia()
	{
		// The interactive cell opens the image picker. An unassigned image has no Markdown payload.
		Add(90, TEXT("/image"), EType::Image, LOCTEXT("SlashImage", "Image"),
			LOCTEXT("SlashImageDesc", "Insert an image"))
			.Cell(TEXT(""));
		Add(100, TEXT("/code"), EType::CodeBlock, LOCTEXT("SlashCode", "Code"),
			LOCTEXT("SlashCodeDesc", "Insert a code block"), TEXT("codeblock"))
			.Aliases({TEXT("/codeblock")})
			.Shortcuts({TEXT("```")}, true)
			.Cell(TEXT("```\n\n```"));
		Add(110, TEXT("/mermaid"), EType::CodeBlock, LOCTEXT("SlashMermaid", "Mermaid"),
			LOCTEXT("SlashMermaidDesc", "Insert a Mermaid diagram"))
			.Target(TEXT("mermaid"));
		Add(210, TEXT("/video"), EType::Video, LOCTEXT("SlashVideo", "Video"),
			LOCTEXT("SlashVideoDesc", "Insert a video"), TEXT("movie"))
			.Aliases({TEXT("/movie")});
		Add(220, TEXT("/plantuml"), EType::CodeBlock, LOCTEXT("SlashPlantUml", "PlantUML"),
			LOCTEXT("SlashPlantUmlDesc", "Insert a PlantUML code block"))
			.Target(TEXT("plantuml"));
		Add(230, TEXT("/math"), EType::CodeBlock, LOCTEXT("SlashMath", "Equation"),
			LOCTEXT("SlashMathDesc", "Insert an equation block"))
			.Target(TEXT("math"));
		Add(290, TEXT("/html"), EType::HtmlBlock, LOCTEXT("SlashHtml", "HTML / embed"),
			LOCTEXT("SlashHtmlDesc", "Insert HTML or an embed"), TEXT("embed"))
			.Aliases({TEXT("/embed")});
		Add(300, TEXT("/commentout"), EType::HtmlBlock, LOCTEXT("SlashComment", "Comment"),
			LOCTEXT("SlashCommentDesc", "Insert a Markdown comment"))
			.Prepare([](FBlock& Block, const FString&) { Block.Text = TEXT("<!--  -->"); });
	}
}

#undef LOCTEXT_NAMESPACE
