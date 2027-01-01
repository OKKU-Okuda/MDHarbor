/** @file Registry mapping each built-in block kind to one shared element implementation. */
#include "Markdown/Elements/MDHarborMarkdownElements.h"

#include "Markdown/Elements/MDHarborMarkdownElementTypes.h"

#define LOCTEXT_NAMESPACE "MDHarborMarkdownElements"

namespace MDHarborMarkdownElements
{
	using FElementRegistry = TMap<EMDHarborMarkdownBlockType, TSharedRef<const IMDHarborMarkdownElement>>;

	/** Create element instances once when first needed. */
	static const FElementRegistry& GetElementRegistry()
	{
		static const FElementRegistry Registry = []()
		{
			FElementRegistry NewRegistry;
			NewRegistry.Add(EMDHarborMarkdownBlockType::Paragraph, MakeShared<FParagraphElement>());
			NewRegistry.Add(EMDHarborMarkdownBlockType::Heading, MakeShared<FHeadingElement>());
			NewRegistry.Add(EMDHarborMarkdownBlockType::BulletList, MakeShared<FBulletListElement>());
			NewRegistry.Add(EMDHarborMarkdownBlockType::NumberedList, MakeShared<FNumberedListElement>());
			NewRegistry.Add(EMDHarborMarkdownBlockType::CheckList, MakeShared<FCheckListElement>());
			NewRegistry.Add(EMDHarborMarkdownBlockType::Table, MakeShared<FTableElement>());
			NewRegistry.Add(EMDHarborMarkdownBlockType::Image, MakeShared<FImageElement>());
			NewRegistry.Add(EMDHarborMarkdownBlockType::Video, MakeShared<FVideoElement>());
			NewRegistry.Add(EMDHarborMarkdownBlockType::AssetLink, MakeShared<FAssetLinkElement>());
			NewRegistry.Add(EMDHarborMarkdownBlockType::SpecLink, MakeShared<FSpecLinkElement>());
			NewRegistry.Add(EMDHarborMarkdownBlockType::CodeBlock, MakeShared<FCodeElement>());
			NewRegistry.Add(EMDHarborMarkdownBlockType::Blockquote, MakeShared<FQuoteElement>());
			NewRegistry.Add(EMDHarborMarkdownBlockType::HorizontalRule, MakeShared<FRuleElement>());
			NewRegistry.Add(EMDHarborMarkdownBlockType::Note, MakeShared<FNoteElement>());
			NewRegistry.Add(EMDHarborMarkdownBlockType::Details, MakeShared<FDetailsElement>());
			NewRegistry.Add(EMDHarborMarkdownBlockType::Footnote, MakeShared<FFootnoteElement>());
			NewRegistry.Add(EMDHarborMarkdownBlockType::LinkCard, MakeShared<FLinkCardElement>());
			NewRegistry.Add(EMDHarborMarkdownBlockType::HtmlBlock, MakeShared<FHtmlElement>());
			return NewRegistry;
		}();
		return Registry;
	}
}

/** Resolve an element by block type with a paragraph fallback. */
const IMDHarborMarkdownElement& GetMDHarborMarkdownElement(EMDHarborMarkdownBlockType Type)
{
	using namespace MDHarborMarkdownElements;
	const FElementRegistry& Registry = GetElementRegistry();
	const TSharedRef<const IMDHarborMarkdownElement>* Element = Registry.Find(Type);
	return Element != nullptr ? Element->Get() : Registry.FindChecked(EMDHarborMarkdownBlockType::Paragraph).Get();
}

#undef LOCTEXT_NAMESPACE
