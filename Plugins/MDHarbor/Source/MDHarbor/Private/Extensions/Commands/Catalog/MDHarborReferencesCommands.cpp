/** @file References commands, including their aliases and keyboard insertion rules. */
#include "Extensions/Commands/Catalog/MDHarborCatalog.h"

#define LOCTEXT_NAMESPACE "SMDHarborMarkdownEditor"

namespace MDHarborCatalog
{
	/** Declare the references group together so a change applies to the menu and all shortcuts. */
	void FCatalog::AddReferences()
	{
		Add(150, TEXT("/asset"), EType::AssetLink, LOCTEXT("SlashAsset", "Asset link"),
			LOCTEXT("SlashAssetDesc", "Insert a link to an Unreal asset"));
		Add(160, TEXT("/class"), EType::AssetLink, LOCTEXT("SlashClass", "Native class or struct"),
			LOCTEXT("SlashClassDesc", "Choose a reflected C++ type"), TEXT("cpp native struct"))
			.Reference(TEXT("class"));
		Add(170, TEXT("/property"), EType::AssetLink, LOCTEXT("SlashProperty", "Property"),
			LOCTEXT("SlashPropertyDesc", "Link to a visible or editable property"), TEXT("field UPROPERTY variable"))
			.Reference(TEXT("property"));
		Add(180, TEXT("/function"), EType::AssetLink, LOCTEXT("SlashFunction", "Function"),
			LOCTEXT("SlashFunctionDesc", "Link to an exposed function or event"), TEXT("UFUNCTION callable event"))
			.Reference(TEXT("function"));
		Add(185, TEXT("/parameter"), EType::AssetLink, LOCTEXT("SlashParameter", "Function parameter"),
			LOCTEXT("SlashParameterDesc", "Link to a visible input, output or return value"), TEXT("pin argument UFUNCTION input output return"))
			.Aliases({TEXT("/pin")}).Reference(TEXT("parameter"));
		Add(190, TEXT("/reference"), EType::AssetLink, LOCTEXT("SlashReference", "Unreal reference"),
			LOCTEXT("SlashReferenceDesc", "Browse assets, C++ types and their members"), TEXT("blueprint data asset member"))
			.Reference(TEXT("reference"));
		Add(200, TEXT("/spec"), EType::SpecLink, LOCTEXT("SlashSpec", "Document link"),
			LOCTEXT("SlashSpecDesc", "Link to a document in MDHarbor"));
		Add(270, TEXT("/footnote"), EType::Footnote, LOCTEXT("SlashFootnote", "Footnote"),
			LOCTEXT("SlashFootnoteDesc", "Insert a footnote definition"), TEXT("reference"))
			.Aliases({TEXT("/fn")});
		Add(280, TEXT("/linkcard"), EType::LinkCard, LOCTEXT("SlashLinkCard", "Link card"),
			LOCTEXT("SlashLinkCardDesc", "Insert a URL card"));
	}
}

#undef LOCTEXT_NAMESPACE
