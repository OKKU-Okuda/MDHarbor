/** @file Concrete element implementations for the Markdown block registry. */
#pragma once

#include "Markdown/Elements/MDHarborMarkdownElements.h"

namespace MDHarborMarkdownElements
{
	/** Share a localized display name across concrete elements. */
	class FNamedElement : public IMDHarborMarkdownElement
	{
	public:
		/** Create an element with the supplied localized display name. */
		explicit FNamedElement(const FText& InDisplayName);
		/** Display name for handle tooltips and contextual controls. */
		virtual FText GetDisplayName(const FMDHarborMarkdownBlock& Block) const override;

	private:
		FText DisplayName;
	};

	/** Editable paragraph with inline formatting and alignment. */
	class FParagraphElement : public FNamedElement
	{
	public:
		/** Create a paragraph element for inline content. */
		FParagraphElement();
		/** Build the block's Slate representation. */
		virtual TSharedRef<SWidget> BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const override;
		/** Append commands specific to the current element. */
		virtual void GetElementContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const override;
		/** Return whether the inline formatting toolbar applies to this block. */
		virtual bool SupportsInlineStyle(const FMDHarborMarkdownBlock& Block) const override;
		/** Return whether the text alignment toolbar applies to this block. */
		virtual bool SupportsTextAlignment(const FMDHarborMarkdownBlock& Block) const override;
		/** Recognize literal input that must not be parsed as a new Markdown fragment. */
		virtual bool IsPlainTextEquivalent(const FMDHarborMarkdownBlock& Block, const FString& SourceText) const override;
	};

	/** Heading text with a persistent level and optional alignment. */
	class FHeadingElement : public FNamedElement
	{
	public:
		/** Create a heading element that supports multiple levels. */
		FHeadingElement();
		/** Serialize this element as Markdown. */
		virtual FString ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const override;
		/** Create initial content for toolbar and slash-command insertion. */
		virtual FMDHarborMarkdownBlock MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const override;
		/** Build the block's Slate representation. */
		virtual TSharedRef<SWidget> BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const override;
		/** Append commands specific to the current element. */
		virtual void GetElementContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const override;
		/** Return whether the inline formatting toolbar applies to this block. */
		virtual bool SupportsInlineStyle(const FMDHarborMarkdownBlock& Block) const override;
		/** Return whether the text alignment toolbar applies to this block. */
		virtual bool SupportsTextAlignment(const FMDHarborMarkdownBlock& Block) const override;
		/** Populate a converted block with the previous element's text. */
		virtual void ApplyPrimaryTextFromConversion(FMDHarborMarkdownBlock& NewBlock, const FString& PrimaryText, const FMDHarborMarkdownBlock& SourceBlock) const override;
		/** Return the heading level to retain during conversion. */
		virtual int32 GetHeadingLevelForConversion(const FMDHarborMarkdownBlock& Block) const override;
	};

	/** Render a complete hierarchy, using each row's own marker and sibling group. */
	class FListElement : public FNamedElement
	{
	public:
		/** Create a list element with a localized label. */
		explicit FListElement(const FText& InDisplayName);
		/** Create initial content for toolbar and slash-command insertion. */
		virtual FMDHarborMarkdownBlock MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const override;
		/** Whether any item in this list has a check state. */
		virtual bool UsesCheckedStates(const FMDHarborMarkdownBlock& Block) const override;
		/** Serialize this element as Markdown. */
		virtual FString ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const override;
		/** Build the block's Slate representation. */
		virtual TSharedRef<SWidget> BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const override;
		/** Append commands specific to the current element. */
		virtual void GetElementContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const override;
		/** Return whether the inline formatting toolbar applies to this block. */
		virtual bool SupportsInlineStyle(const FMDHarborMarkdownBlock& Block) const override;
		/** Return whether the text alignment toolbar applies to this block. */
		virtual bool SupportsTextAlignment(const FMDHarborMarkdownBlock& Block) const override;
		/** Whether the block participates in list editing. */
		virtual bool IsListLike(const FMDHarborMarkdownBlock& Block) const override;
		/** Test a row or a whole block for structural deletion and Enter handling. */
		virtual bool IsEmpty(const FMDHarborMarkdownBlock& Block, int32 LineIndex) const override;
		/** Extract the primary text to preserve when converting to another element. */
		virtual FString GetPrimaryTextForConversion(const FMDHarborMarkdownBlock& Block) const override;
		/** Populate a converted block with the previous element's text. */
		virtual void ApplyPrimaryTextFromConversion(FMDHarborMarkdownBlock& NewBlock, const FString& PrimaryText, const FMDHarborMarkdownBlock& SourceBlock) const override;
		/** Append a blank list row. */
		virtual bool AddTrailingLine(FMDHarborMarkdownBlock& Block) const override;
		/** Insert a blank row immediately after an existing item. */
		virtual bool InsertLineAfter(FMDHarborMarkdownBlock& Block, int32 LineIndex) const override;
		/** Remove one list item. */
		virtual bool RemoveLineAt(FMDHarborMarkdownBlock& Block, int32 LineIndex) const override;
		/** Resolve the focus target at the beginning of the block. */
		virtual void PrepareFocusStart(FMDHarborMarkdownBlock& Block, FMDHarborMarkdownElementFocusTarget& OutTarget) const override;
		/** Resolve the focus target at the end of the block. */
		virtual void PrepareFocusEnd(FMDHarborMarkdownBlock& Block, FMDHarborMarkdownElementFocusTarget& OutTarget) const override;

	private:
		/** Construct the marker independently of the editable text so wrapping keeps a hanging indent. */
		TSharedRef<SWidget> BuildListMarkerWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex, int32 LineIndex, int32 Number) const;
	};

	/** Bullet list insertion command. */
	class FBulletListElement : public FListElement
	{
	public:
		/** Create an unordered list element. */
		FBulletListElement();
	};

	/** Numbered list insertion command. */
	class FNumberedListElement : public FListElement
	{
	public:
		/** Create an ordered list element. */
		FNumberedListElement();
	};

	/** Task list insertion command. */
	class FCheckListElement : public FListElement
	{
	public:
		/** Create a task list element with per-item check states. */
		FCheckListElement();
	};

	/** Editable table grid, cell formatting and structural commands. */
	class FTableElement : public FNamedElement
	{
	public:
		/** Create an editable table element. */
		FTableElement();
		/** Serialize this element as Markdown. */
		virtual FString ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const override;
		/** Create initial content for toolbar and slash-command insertion. */
		virtual FMDHarborMarkdownBlock MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const override;
		/** Build the block's Slate representation. */
		virtual TSharedRef<SWidget> BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const override;
		/** Build optional controls embedded in the block context menu. */
		virtual TSharedPtr<SWidget> BuildElementSpecificContextWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const override;
		/** Append commands specific to the current element. */
		virtual void GetElementContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const override;
		/** Return whether the inline formatting toolbar applies to this block. */
		virtual bool SupportsInlineStyle(const FMDHarborMarkdownBlock& Block) const override;
		/** Return whether the text alignment toolbar applies to this block. */
		virtual bool SupportsTextAlignment(const FMDHarborMarkdownBlock& Block) const override;
		/** Whether the block exposes an editable table grid. */
		virtual bool IsTable(const FMDHarborMarkdownBlock& Block) const override;
		/** Test a row or a whole block for structural deletion and Enter handling. */
		virtual bool IsEmpty(const FMDHarborMarkdownBlock& Block, int32 LineIndex) const override;
		/** Extract the primary text to preserve when converting to another element. */
		virtual FString GetPrimaryTextForConversion(const FMDHarborMarkdownBlock& Block) const override;
		/** Resolve the focus target at the beginning of the block. */
		virtual void PrepareFocusStart(FMDHarborMarkdownBlock& Block, FMDHarborMarkdownElementFocusTarget& OutTarget) const override;
		/** Resolve the focus target at the end of the block. */
		virtual void PrepareFocusEnd(FMDHarborMarkdownBlock& Block, FMDHarborMarkdownElementFocusTarget& OutTarget) const override;
	};

	/** Share the media frame and layout controls for images and videos. */
	class FMediaElement : public FNamedElement
	{
	public:
		/** Create a media element for the supplied HTML tag and localized field hints. */
		FMediaElement(const FText& InDisplayName, const FString& InTagName, const FText& InTitleHintText, const FText& InTargetHintText);
		/** Serialize this element as Markdown. */
		virtual FString ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const override;
		/** Create initial content for toolbar and slash-command insertion. */
		virtual FMDHarborMarkdownBlock MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const override;
		/** Build optional controls embedded in the block context menu. */
		virtual TSharedPtr<SWidget> BuildElementSpecificContextWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const override;
		/** Append commands specific to the current element. */
		virtual void GetElementContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const override;
		/** Test a row or a whole block for structural deletion and Enter handling. */
		virtual bool IsEmpty(const FMDHarborMarkdownBlock& Block, int32 LineIndex) const override;
		/** Extract the primary text to preserve when converting to another element. */
		virtual FString GetPrimaryTextForConversion(const FMDHarborMarkdownBlock& Block) const override;

	protected:
		/** Build media-specific layout options for the selected block. */
		TSharedRef<SWidget> BuildMediaControls(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const;
		/** Expose the current source path and the file selection action. */
		TSharedRef<SWidget> BuildMediaPathEntry(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const;

	private:
		FString TagName;
		FText TitleHintText;
		FText TargetHintText;
	};

	/** Image element with literal alt text and a source target. */
	class FImageElement : public FMediaElement
	{
	public:
		/** Create an image element with caption and source fields. */
		FImageElement();
		/** Build the block's Slate representation. */
		virtual TSharedRef<SWidget> BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const override;
	};

	/** Video element with an optional title and display preferences. */
	class FVideoElement : public FMediaElement
	{
	public:
		/** Create a video element with a media path field. */
		FVideoElement();
		/** Build the block's Slate representation. */
		virtual TSharedRef<SWidget> BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const override;
	};

	/** Shared editing and navigation for link-backed blocks. */
	class FLinkElement : public FNamedElement
	{
	public:
		/** Create a link element with a display label and an initial destination. */
		explicit FLinkElement(const FText& InDisplayName, const FString& InDefaultTarget = FString());
		/** Serialize this element as Markdown. */
		virtual FString ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const override;
		/** Create initial content for toolbar and slash-command insertion. */
		virtual FMDHarborMarkdownBlock MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const override;
		/** Build the block's Slate representation. */
		virtual TSharedRef<SWidget> BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const override;
		/** Return whether the inline formatting toolbar applies to this block. */
		virtual bool SupportsInlineStyle(const FMDHarborMarkdownBlock& Block) const override;
		/** Test a row or a whole block for structural deletion and Enter handling. */
		virtual bool IsEmpty(const FMDHarborMarkdownBlock& Block, int32 LineIndex) const override;
		/** Extract the primary text to preserve when converting to another element. */
		virtual FString GetPrimaryTextForConversion(const FMDHarborMarkdownBlock& Block) const override;

	private:
		FString DefaultTarget;
	};

	/** Reference to a local Unreal asset. */
	class FAssetLinkElement : public FLinkElement
	{
	public:
		/** Create a link element for Unreal objects and reflected members. */
		FAssetLinkElement();
	};

	/** Reference to a document or sheet in the hub. */
	class FSpecLinkElement : public FLinkElement
	{
	public:
		/** Create a link element for documents and sheets. */
		FSpecLinkElement();
	};

	/** Footnote definition with an editable identifier and text. */
	class FFootnoteElement : public FLinkElement
	{
	public:
		/** Create a footnote definition element. */
		FFootnoteElement();
		/** Serialize this element as Markdown. */
		virtual FString ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const override;
		/** Build the block's Slate representation. */
		virtual TSharedRef<SWidget> BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const override;
	};

	/** Standalone web address presented as a link card. */
	class FLinkCardElement : public FLinkElement
	{
	public:
		/** Create a standalone web link card element. */
		FLinkCardElement();
		/** Serialize this element as Markdown. */
		virtual FString ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const override;
		/** Build the block's Slate representation. */
		virtual TSharedRef<SWidget> BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const override;
	};

	/** Fenced code with source highlighting and optional language-specific previews. */
	class FCodeElement : public FNamedElement
	{
	public:
		/** Create an element for fenced code blocks. */
		FCodeElement();
		/** Serialize this element as Markdown. */
		virtual FString ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const override;
		/** Create initial content for toolbar and slash-command insertion. */
		virtual FMDHarborMarkdownBlock MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const override;
		/** Build the block's Slate representation. */
		virtual TSharedRef<SWidget> BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const override;
		/** Append commands specific to the current element. */
		virtual void GetElementContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const override;
		/** Whether this block uses code-specific keyboard handling. */
		virtual bool IsCodeBlock(const FMDHarborMarkdownBlock& Block) const override;
	};

	/** Quote lines sharing one inline editor. */
	class FQuoteElement : public FNamedElement
	{
	public:
		/** Create an editable block quotation element. */
		FQuoteElement();
		/** Return whether the text alignment toolbar applies to this block. */
		virtual bool SupportsTextAlignment(const FMDHarborMarkdownBlock& Block) const override { return true; }
		/** Return whether the inline formatting toolbar applies to this block. */
		virtual bool SupportsInlineStyle(const FMDHarborMarkdownBlock& Block) const override { return true; }
		/** Serialize this element as Markdown. */
		virtual FString ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const override;
		/** Create initial content for toolbar and slash-command insertion. */
		virtual FMDHarborMarkdownBlock MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const override;
		/** Build the block's Slate representation. */
		virtual TSharedRef<SWidget> BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const override;
		/** Append commands specific to the current element. */
		virtual void GetElementContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const override;
		/** Test a row or a whole block for structural deletion and Enter handling. */
		virtual bool IsEmpty(const FMDHarborMarkdownBlock& Block, int32 LineIndex) const override;
		/** Extract the primary text to preserve when converting to another element. */
		virtual FString GetPrimaryTextForConversion(const FMDHarborMarkdownBlock& Block) const override;
	};

	/** A horizontal divider without editable prose. */
	class FRuleElement : public FNamedElement
	{
	public:
		/** Create a horizontal divider element. */
		FRuleElement();
		/** Serialize this element as Markdown. */
		virtual FString ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const override;
		/** Build the block's Slate representation. */
		virtual TSharedRef<SWidget> BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const override;
		/** Test a row or a whole block for structural deletion and Enter handling. */
		virtual bool IsEmpty(const FMDHarborMarkdownBlock& Block, int32 LineIndex) const override;
	};

	/** A callout with an editable body and a selected note kind. */
	class FNoteElement : public FNamedElement
	{
	public:
		/** Create a Markdown callout element. */
		FNoteElement();
		/** Return whether the text alignment toolbar applies to this block. */
		virtual bool SupportsTextAlignment(const FMDHarborMarkdownBlock& Block) const override { return true; }
		/** Serialize this element as Markdown. */
		virtual FString ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const override;
		/** Create initial content for toolbar and slash-command insertion. */
		virtual FMDHarborMarkdownBlock MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const override;
		/** Build the block's Slate representation. */
		virtual TSharedRef<SWidget> BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const override;
		/** Append commands specific to the current element. */
		virtual void GetElementContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const override;
		/** Return whether the inline formatting toolbar applies to this block. */
		virtual bool SupportsInlineStyle(const FMDHarborMarkdownBlock& Block) const override;
	};

	/** A collapsible section with separate summary and body editors. */
	class FDetailsElement : public FNamedElement
	{
	public:
		/** Create a collapsible details element. */
		FDetailsElement();
		/** Return whether the text alignment toolbar applies to this block. */
		virtual bool SupportsTextAlignment(const FMDHarborMarkdownBlock& Block) const override { return true; }
		/** Serialize this element as Markdown. */
		virtual FString ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const override;
		/** Create initial content for toolbar and slash-command insertion. */
		virtual FMDHarborMarkdownBlock MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const override;
		/** Test a row or a whole block for structural deletion and Enter handling. */
		virtual bool IsEmpty(const FMDHarborMarkdownBlock& Block, int32 LineIndex) const override;
		/** Build the block's Slate representation. */
		virtual TSharedRef<SWidget> BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const override;
		/** Append commands specific to the current element. */
		virtual void GetElementContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const override;
		/** Return whether the inline formatting toolbar applies to this block. */
		virtual bool SupportsInlineStyle(const FMDHarborMarkdownBlock& Block) const override;
	};

	/** Literal HTML preserved as editable source. */
	class FHtmlElement : public FNamedElement
	{
	public:
		/** Create an element for raw HTML content. */
		FHtmlElement();
		/** Serialize this element as Markdown. */
		virtual FString ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const override;
		/** Create initial content for toolbar and slash-command insertion. */
		virtual FMDHarborMarkdownBlock MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const override;
		/** Build the block's Slate representation. */
		virtual TSharedRef<SWidget> BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const override;
	};
}
