/** @file Language selection for editable Markdown code fences. */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Markdown/MDHarborCodeBlockTypes.h"
#include "Markdown/MDHarborMarkdownCodeBlockUtils.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Editor/Input/MDHarborCodeLanguageInput.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SNullWidget.h"

namespace MDHarborLanguageInputPrivate
{
	/** Keep the original suffix, including quotes, file name and any extension-specific attributes. */
	static FString WithLanguage(const FString& Header, const FString& Language)
	{
		const FString Original = Header.TrimStartAndEnd();
		int32 End = 0;
		for (; End < Original.Len(); ++End)
		{
			const TCHAR Character = Original[End];
			if (FChar::IsWhitespace(Character) || Character == TEXT(':') || Character == TEXT(',') || Character == TEXT('{'))
			{
				break;
			}
		}
		if (Language.IsEmpty() && End < Original.Len() && FChar::IsWhitespace(Original[End]))
		{
			// A bare filename must not become the new syntax-highlighting language.
			return MDHarborMarkdownEditor::ComposeCodeFenceInfo(Language, MDHarborMarkdownEditor::ParseCodeFenceInfo(Original).FileName);
		}
		return Language + Original.Mid(End);
	}

	/** Keep native selection and paste local even before the field's first text change. */
	static bool IsLanguageFocused()
	{
		if (!FSlateApplication::IsInitialized())
		{
			return false;
		}
		static const FName Tag(TEXT("MDHarbor.CodeLanguage"));
		for (TSharedPtr<SWidget> Widget = FSlateApplication::Get().GetKeyboardFocusedWidget(); Widget; Widget = Widget->GetParentWidget())
		{
			if (Widget->GetTag() == Tag)
			{
				return true;
			}
		}
		return false;
	}
}

/** Keep programmatic label changes out of the temporary typing session. */
void FMDHarborCodeLanguageInput::SetLabel(const FString& Label)
{
	if (const TSharedPtr<SEditableTextBox> Box = Field.Pin(); Box && !Box->GetText().ToString().Equals(Label, ESearchCase::CaseSensitive))
	{
		TGuardValue<bool> Guard(bSyncing, true);
		Box->SetText(FText::FromString(Label));
	}
}

/** Disconnect the old delegate before replacing the preview without moving the code field. */
void FMDHarborCodeLanguageInput::SetPreview(const FString& Language, const FString& Source)
{
	OnSourceChanged.Unbind();
	const TSharedPtr<SBox> Slot = Preview.Pin();
	if (!Slot)
	{
		return;
	}
	const FMDHarborCodePreview Next = FMDHarborCodePreview::Create(Language, Source, InsertSample, GoToLine);
	OnSourceChanged = Next.OnSourceChanged;
	Slot->SetContent(Next.Widget ? Next.Widget.ToSharedRef() : SNullWidget::NullWidget);
	Slot->SetVisibility(Next.Widget ? EVisibility::Visible : EVisibility::Collapsed);
}

/** Never rebuild the editor, switch previews or publish partial fence names on individual keystrokes. */
void SMDHarborMarkdownEditor::StageCodeLanguage(const FText&, TSharedRef<FMDHarborCodeLanguageInput> Input)
{
	if (bReadOnly || bRebuilding || Input->bSyncing || WidgetGeneration != Input->Generation || !Blocks.IsValidIndex(Input->Block))
	{
		return;
	}
	if (PendingCodeLanguage.Pin() != Input)
	{
		MarkEditingBlock(Input->Block);
	}
	PendingCodeLanguage = Input;
}

/** Commit a whole name once. Focus changes must not move keyboard focus back into the source body. */
void SMDHarborMarkdownEditor::CommitCodeLanguage(const FText& Value, ETextCommit::Type Reason, TSharedRef<FMDHarborCodeLanguageInput> Input)
{
	if (bReadOnly || bRebuilding || Input->bSyncing || WidgetGeneration != Input->Generation || !Blocks.IsValidIndex(Input->Block))
	{
		return;
	}
	const TSharedPtr<SEditableTextBox> Field = Input->Field.Pin();
	const TSharedPtr<SMDHarborTextBox> Code = Input->Code.Pin();
	if (!Field || !Code || Blocks[Input->Block].Type != EMDHarborMarkdownBlockType::CodeBlock)
	{
		return;
	}
	if (PendingCodeLanguage.Pin() == Input)
	{
		PendingCodeLanguage.Reset();
	}
	else if (Reason != ETextCommit::OnEnter)
	{
		return;
	}
	if (Reason == ETextCommit::OnCleared)
	{
		Input->SetLabel(Input->Accepted);
		return;
	}

	const FString Label = Value.ToString().TrimStartAndEnd();
	Input->SetLabel(Label);
	if (Label.Equals(Input->Accepted, ESearchCase::CaseSensitive))
	{
		return;
	}
	Input->Accepted = Label;
	FMDHarborMarkdownBlock& Block = Blocks[Input->Block];
	const MDHarborMarkdownEditor::FMDHarborCodeBlockTypeRegistry& Registry = MDHarborMarkdownEditor::FMDHarborCodeBlockTypeRegistry::Get();
	const FString Before = Registry.ExtractLanguageId(Block.LinkTarget);
	Block.LinkTarget = MDHarborLanguageInputPrivate::WithLanguage(Block.LinkTarget, Label);
	const FString After = Registry.ExtractLanguageId(Block.LinkTarget);
	if (Before != After)
	{
		// The old provider may already be gone. Clear its fallback even when both names are now plain code.
		Input->SetPreview(After, Block.Text);
		// Re-run the existing highlighter without rewriting the source or changing the selection.
		TGuardValue<bool> Guard(bRebuilding, true);
		Code->RefreshFormatting();
	}
	NotifyMarkdownChanged(Input->Block);
}

/** Native text editing takes priority. Only commands that leave the field consume a pending value. */
bool SMDHarborMarkdownEditor::PrepareCodeLanguage(const FKeyEvent* Event)
{
	const TSharedPtr<FMDHarborCodeLanguageInput> Input = PendingCodeLanguage.Pin();
	if (Event)
	{
		using A = MDHarborKeys::EAction;
		const A Action = MDHarborKeys::Resolve(*Event);
		const bool bNavigate = LeavesInlineField(Action);
		if (!Input)
		{
			// A focused label owns all text commands, including newly registered shortcuts.
			if (bNavigate || Action == A::Undo || Action == A::Redo)
			{
				return true;
			}
			const bool bTextKey = Action == A::Cancel || Event->IsControlDown() || Event->IsCommandDown();
			return !bTextKey || !MDHarborLanguageInputPrivate::IsLanguageFocused();
		}
		if (!bNavigate)
		{
			return false;
		}
	}
	if (Input)
	{
		if (const TSharedPtr<SEditableTextBox> Field = Input->Field.Pin())
		{
			CommitCodeLanguage(Field->GetText(), ETextCommit::OnUserMovedFocus, Input.ToSharedRef());
		}
		else
		{
			PendingCodeLanguage.Reset();
		}
	}
	return true;
}

/** Menu choices commit immediately, including when the picker has already taken keyboard focus. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildCodeLanguageMenu(TSharedRef<FMDHarborCodeLanguageInput> Input)
{
	using namespace MDHarborMarkdownEditor;
	const FMDHarborCodeBlockTypeRegistry& Registry = FMDHarborCodeBlockTypeRegistry::Get();
	const FName Current = Blocks.IsValidIndex(Input->Block) ? Registry.ResolveType(Blocks[Input->Block].LinkTarget)->GetTypeId() : NAME_None;
	TArray<FMDHarborCodeBlockLanguageOption> Options;
	Registry.GetLanguageOptions(Options);
	FMDHarborMenu Menu;
	for (const FMDHarborCodeBlockLanguageOption& Option : Options)
	{
		const EMDHarborIcon Icon = Current == FName(*Option.LanguageId) ? EMDHarborIcon::Check : EMDHarborIcon::Code;
		Menu.Add(Icon, Option.DisplayName, FText::FromString(Option.LanguageId), FUIAction(FExecuteAction::CreateSPLambda(this,
			[this, Input, LanguageId = Option.LanguageId]()
			{
				if (bReadOnly || bRebuilding || Input->Generation != WidgetGeneration)
				{
					return;
				}
				CommitCodeLanguage(FText::FromString(LanguageId), ETextCommit::OnEnter, Input);
				if (const TSharedPtr<SMDHarborTextBox> Code = Input->Code.Pin(); Code && Input->Generation == WidgetGeneration)
				{
					FSlateApplication::Get().SetKeyboardFocus(Code, EFocusCause::SetDirectly);
				}
			})));
	}
	return Menu.MakeWidget();
}
