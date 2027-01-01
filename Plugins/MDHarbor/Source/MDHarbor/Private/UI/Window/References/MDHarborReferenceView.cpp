/** @file Shared labels, access flags and colours for Unreal references. */
#include "UI/Window/References/MDHarborReferenceView.h"

#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborReferences"

namespace MDHarborReferenceView
{
	/** Keep translated metadata independent from the text saved in a Markdown link. */
	FText Caption(const FText& DisplayName, const FString& Identifier, const FText& Authored)
	{
		if (DisplayName.IsEmpty())
		{
			return Authored;
		}
		if (Authored.IsEmpty() || DisplayName.EqualTo(Authored) || Authored.ToString().Equals(Identifier, ESearchCase::CaseSensitive))
		{
			return DisplayName;
		}
		return FText::Join(INVTEXT("   ·   "), DisplayName, Authored);
	}

	/** Keep stable reflection keys independent of the editor's current language. */
	FText OwnerKind(const FString& Key)
	{
		if (Key == TEXT("Class"))
		{
			return LOCTEXT("Class", "C++ class");
		}
		if (Key == TEXT("Struct"))
		{
			return LOCTEXT("Struct", "C++ struct");
		}
		if (Key == TEXT("Blueprint"))
		{
			return LOCTEXT("Blueprint", "Blueprint");
		}
		if (Key == TEXT("DataAsset"))
		{
			return LOCTEXT("DataAsset", "Data asset");
		}
		return LOCTEXT("Asset", "Asset");
	}

	/** Prefer the member's kind when the destination includes a member fragment. */
	FText Kind(const FMDHarborReferenceInfo& Info)
	{
		if (Info.Reference.Kind == EMDHarborReferenceKind::Property)
		{
			return LOCTEXT("Property", "Property");
		}
		if (Info.Reference.Kind == EMDHarborReferenceKind::Function)
		{
			return LOCTEXT("Function", "Function");
		}
		switch (Info.Direction)
		{
		case EMDHarborParameterDirection::Input: return LOCTEXT("Input", "Input");
		case EMDHarborParameterDirection::Output: return LOCTEXT("Output", "Output");
		case EMDHarborParameterDirection::Return: return LOCTEXT("Return", "Return value");
		default: return OwnerKind(Info.OwnerType);
		}
	}

	/** Inform the author about exposure without exposing instance values or function execution. */
	FText Exposure(const FMDHarborReferenceInfo& Info)
	{
		TArray<FText> Flags;
		if (Info.bEditable)
		{
			Flags.Add(LOCTEXT("Editable", "Editable"));
		}
		if (Info.bBlueprintVisible)
		{
			Flags.Add(LOCTEXT("Visible", "Blueprint visible"));
		}
		if (Info.bCallable)
		{
			Flags.Add(LOCTEXT("Callable", "Callable"));
		}
		if (Info.bPure)
		{
			Flags.Add(LOCTEXT("Pure", "Pure"));
		}
		if (Info.bEvent)
		{
			Flags.Add(LOCTEXT("Event", "Event"));
		}
		if (Info.bCallInEditor)
		{
			Flags.Add(LOCTEXT("CallInEditor", "Call in editor"));
		}
		if (Info.bInherited)
		{
			Flags.Add(LOCTEXT("Inherited", "Inherited"));
		}
		return FText::Join(INVTEXT("  ·  "), Flags);
	}

	/** Keep a distinct glyph for each kind even when colour is hard to distinguish. */
	EMDHarborIcon Glyph(const FMDHarborReferenceInfo& Info)
	{
		if (Info.Reference.Kind == EMDHarborReferenceKind::Property)
		{
			return EMDHarborIcon::Property;
		}
		if (Info.Reference.Kind == EMDHarborReferenceKind::Function)
		{
			return EMDHarborIcon::Function;
		}
		if (Info.Reference.Kind == EMDHarborReferenceKind::Parameter)
		{
			return EMDHarborIcon::Pin;
		}
		return Info.Reference.IsNative() ? EMDHarborIcon::Type : EMDHarborIcon::Asset;
	}

	/** Apply the same accent in the picker row and the details heading. */
	FLinearColor Ink(const FMDHarborReferenceInfo& Info)
	{
		if (Info.Reference.Kind == EMDHarborReferenceKind::Property)
		{
			return MDHarborStyle::Saved;
		}
		if (Info.Reference.Kind == EMDHarborReferenceKind::Function)
		{
			return MDHarborStyle::Violet;
		}
		return MDHarborStyle::Accent;
	}

	/** Draw a non-interactive type label, keeping long translations within the assigned width. */
	TSharedRef<SWidget> Badge(const FText& Label, FLinearColor Color)
	{
		return SNew(SBorder).BorderImage(MDHarborStyle::Pill()).Padding(FMargin(8.f, 3.f))
			.BorderBackgroundColor(FLinearColor(Color.R, Color.G, Color.B, .12f))
			[
				SNew(STextBlock).Text(Label).ToolTipText(Label).Font(MDHarborStyle::Font(9))
				.ColorAndOpacity(Color).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			];
	}
}

#undef LOCTEXT_NAMESPACE
