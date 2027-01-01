/** @file Exercise web links through an isolated document without a browser or platform clipboard. */
#include "Driver/MDHarborInteraction.h"

#include "Markdown/Links/MDHarborWebLink.h"
#include "UI/Links/SMDHarborWebCard.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Input/SEditableTextBox.h"

/** Route documented web operations to the existing link editor and real card controls. */
bool FMDHarborInteraction::Web(const FMDHarborAction& Action, FString& Error)
{
	Error = TEXT("Expected an editable paragraph, inline selection or existing card in the fixture.");
	const TSharedPtr<SMDHarborMarkdownEditor> Editor = GetInputEditor();
	if (!Editor || Editor->bReadOnly || !Editor->Blocks.IsValidIndex(Action.Index) || Window->SheetEditor->Blocks->HasTableRange())
	{
		return false;
	}
	const FString Mode = Action.Target.ToLower();
	const FString Text = Action.Text.TrimStartAndEnd();
	if (Action.Text.Contains(TEXT("\n")) || Action.Text.Contains(TEXT("\r")))
	{
		return false;
	}
	// A card exposes local title, description and address fields. It never exposes Open, Copy or a file picker.
	if (const TSharedPtr<SMDHarborWebCard> Card = Editor->WebCards.FindRef(Action.Index).Pin())
	{
		if (Mode == TEXT("inline") && Text.IsEmpty())
		{
			Editor->ChangeCardDisplay(Action.Index, true, Editor->WidgetGeneration);
			return true;
		}
		const bool bAddress = Mode == TEXT("address");
		if (!bAddress && Mode != TEXT("title") && Mode != TEXT("description"))
		{
			return false;
		}
		if (bAddress && MDHarborWebLink::Host(Text).IsEmpty())
		{
			Error = TEXT("Use an HTTP or HTTPS address without credentials or whitespace.");
			return false;
		}
		if (!Card->ShowForm().IsEventHandled() || !Card->Address || !Card->Caption || !Card->Summary)
		{
			return false;
		}
		const TSharedPtr<SEditableTextBox> Field = bAddress ? Card->Address : Mode == TEXT("title") ? Card->Caption : Card->Summary;
		Field->SetText(FText::FromString(Action.Text));
		if (Card->bInvalid)
		{
			return false;
		}
		Card->Finish();
		return true;
	}
	if (Mode != TEXT("card") && Mode != TEXT("inline"))
	{
		return false;
	}
	if (!Text.IsEmpty() && MDHarborWebLink::Host(Text).IsEmpty())
	{
		Error = TEXT("Use an HTTP or HTTPS address without credentials or whitespace.");
		return false;
	}
	// Reuse the driver's UTF-16 boundary checks and select without moving desktop focus.
	FMDHarborAction Select = Action;
	Select.Op = TEXT("select");
	if (!Type(Select, Error))
	{
		return false;
	}
	SMDHarborMarkdownEditor::FLinkSelection Selection;
	if (!Editor->ReadLinkSelection(Selection))
	{
		return false;
	}
	const FString Url = Text.IsEmpty() ? Selection.Url : Text;
	if (MDHarborWebLink::Host(Url).IsEmpty())
	{
		return false;
	}
	if (Mode == TEXT("inline"))
	{
		return Editor->WriteLinkSelection(Selection, Selection.Label.IsEmpty() ? Url : Selection.Label, Url);
	}
	Error = TEXT("A web card requires an empty paragraph or one complete link or plain selection.");
	return Editor->MakeLinkCard(Selection, Selection.Label, Url, false);
}
