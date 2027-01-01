/** @file Per-user palette storage, presentation presets and color conversion. */
#include "UI/Theme/MDHarborTheme.h"

#include "Misc/ConfigCacheIni.h"

#define LOCTEXT_NAMESPACE "MDHarborTheme"

namespace MDHarborTheme
{
	static constexpr TCHAR Section[] = TEXT("MDHarbor.Appearance");

	/** Own the single palette even when controls are created by an independent module. */
	struct FState
	{
		FPalette Active;
		uint32 Revision = 1;
	};

	/** Default construction is independent of the editor and localization startup order. */
	static FState& State()
	{
		static FState Instance;
		return Instance;
	}

	/** Keep user-facing labels localizable. Never derive config keys from translated text. */
	TConstArrayView<FRole> Roles()
	{
		static const FRole Values[] = {
			{TEXT("Canvas"), &FPalette::Canvas, LOCTEXT("Canvas", "Page")},
			{TEXT("Rail"), &FPalette::Rail, LOCTEXT("Rail", "Library")},
			{TEXT("Header"), &FPalette::Header, LOCTEXT("Header", "Header")},
			{TEXT("Tools"), &FPalette::Tools, LOCTEXT("Tools", "Toolbars")},
			{TEXT("Surface"), &FPalette::Surface, LOCTEXT("Surface", "Fields and cards")},
			{TEXT("Edge"), &FPalette::Edge, LOCTEXT("Edge", "Dividers")},
			{TEXT("Outline"), &FPalette::Outline, LOCTEXT("Outline", "Outlines")},
			{TEXT("Text"), &FPalette::Text, LOCTEXT("Text", "Body text")},
			{TEXT("Muted"), &FPalette::Muted, LOCTEXT("Muted", "Secondary text")},
			{TEXT("Accent"), &FPalette::Accent, LOCTEXT("Accent", "Links and icons")},
			{TEXT("Active"), &FPalette::Active, LOCTEXT("Active", "Active item")},
			{TEXT("Selection"), &FPalette::Selection, LOCTEXT("Selection", "Selected text background")},
			{TEXT("Primary"), &FPalette::Primary, LOCTEXT("Primary", "Primary button")},
			{TEXT("OnPrimary"), &FPalette::OnPrimary, LOCTEXT("OnPrimary", "Button text")},
			{TEXT("Draft"), &FPalette::Draft, LOCTEXT("Draft", "Drafts and warnings")},
			{TEXT("Saved"), &FPalette::Saved, LOCTEXT("Saved", "Saved and available")},
			{TEXT("Danger"), &FPalette::Danger, LOCTEXT("Danger", "Errors")},
			{TEXT("Violet"), &FPalette::Violet, LOCTEXT("Violet", "Functions")}
		};
		return MakeArrayView(Values);
	}

	/** Presets are literal RGB samples in role order, checked against the supported role count. */
	FPalette Preset(EPreset Name)
	{
		FPalette Result;
		if (Name == EPreset::Midnight)
		{
			return Result;
		}
		static constexpr uint32 Samples[][18] = {
			// Paper
			{0xFFFEFA, 0xF2F1EC, 0xF9F8F4, 0xF7F6F2, 0xEEEDE9, 0xE1E0DA, 0xA8AFB9, 0x182438, 0x47576B, 0x165ABD, 0xD9E9FF, 0xBCD6FF, 0x1453AF, 0xFFFFFF, 0x8B4D00, 0x0D6854, 0xAB2432, 0x623EAC},
			// Forest
			{0x12211E, 0x0B1817, 0x0F1D1A, 0x182A26, 0x1F342E, 0x2C453C, 0x47685D, 0xE7F5EC, 0xADC9BD, 0x7BE1C0, 0x174C40, 0x1E6351, 0x79DCB5, 0x0B271E, 0xFFCE87, 0x86DFA4, 0xFF938C, 0xC7B6FF},
			// Contrast
			{0x06080C, 0x000000, 0x07090D, 0x0D1016, 0x151921, 0x414956, 0x8897AB, 0xFFFFFF, 0xD1D9E6, 0x7DD9FF, 0x143D66, 0x165189, 0x8ADAFF, 0x06121F, 0xFFD86A, 0x8AF4AD, 0xFF9DA9, 0xDFB7FF}
		};
		const int32 Row = static_cast<int32>(Name) - 1;
		const TArrayView<const MDHarborTheme::FRole, int32> Fields = Roles();
		if (Row < 0 || Row >= static_cast<int32>(UE_ARRAY_COUNT(Samples)) || Fields.Num() != UE_ARRAY_COUNT(Samples[0]))
		{
			return Result;
		}
		for (int32 Index = 0; Index < Fields.Num(); ++Index)
		{
			const uint32 Rgb = Samples[Row][Index];
			FLinearColor& Color = Result.*Fields[Index].Member;
			const float Alpha = Color.A;
			Color = FLinearColor::FromSRGBColor(FColor((Rgb >> 16) & 255, (Rgb >> 8) & 255, Rgb & 255));
			Color.A = Alpha;
		}
		return Result;
	}

	/** Preserve the standard translucent selection fill even when its RGB values change. */
	bool Parse(const FString& HexText, FLinearColor& Color)
	{
		FString Value = HexText.TrimStartAndEnd();
		Value.RemoveFromStart(TEXT("#"));
		if (Value.Len() != 6)
		{
			return false;
		}
		for (const TCHAR Digit : Value)
		{
			if (!FChar::IsHexDigit(Digit))
			{
				return false;
			}
		}
		const float Alpha = Color.A;
		Color = FLinearColor::FromSRGBColor(FColor::FromHex(Value));
		Color.A = Alpha;
		return true;
	}

	/** Use the same sample for the swatch, editor and saved color. */
	FString Hex(FLinearColor Color)
	{
		return TEXT("#") + Color.ToFColorSRGB().ToHex().Left(6);
	}

	/** Palette colors are already in linear light. */
	float Contrast(const FLinearColor& A, const FLinearColor& B)
	{
		const float First = A.GetLuminance() + .05f;
		const float Second = B.GetLuminance() + .05f;
		return FMath::Max(First, Second) / FMath::Min(First, Second);
	}

	/** Missing or malformed fields fall back individually, even after a version upgrade. */
	void Load()
	{
		if (!GConfig || GEditorPerProjectIni.IsEmpty())
		{
			return;
		}
		FPalette Value;
		for (const MDHarborTheme::FRole& Field : Roles())
		{
			FString Stored;
			if (GConfig->GetString(Section, Field.Key, Stored, GEditorPerProjectIni))
			{
				Parse(Stored, Value.*Field.Member);
			}
		}
		Apply(Value, false);
	}

	/** No widget can observe a half-updated palette between settings fields. */
	void Apply(const FPalette& Value, bool bRemember)
	{
		check(IsInGameThread());
		const FPalette Defaults;
		MDHarborTheme::FState& Current = State();
		bool bChanged = false;
		for (const MDHarborTheme::FRole& Field : Roles())
		{
			const FLinearColor& Color = Value.*Field.Member;
			bChanged |= Color != Current.Active.*Field.Member;
			if (!bRemember || !GConfig || GEditorPerProjectIni.IsEmpty())
			{
				continue;
			}
			if (Hex(Color) == Hex(Defaults.*Field.Member))
			{
				GConfig->RemoveKey(Section, Field.Key, GEditorPerProjectIni);
			}
			else
			{
				GConfig->SetString(Section, Field.Key, *Hex(Color), GEditorPerProjectIni);
			}
		}
		if (bChanged)
		{
			Current.Active = Value;
			++Current.Revision;
		}
		if (bRemember && GConfig && !GEditorPerProjectIni.IsEmpty())
		{
			GConfig->Flush(false, GEditorPerProjectIni);
		}
	}
}

/** Return a stable reference for inline accessors shared by independently compiled modules. */
const MDHarborStyle::FPalette& MDHarborStyle::Palette()
{
	return MDHarborTheme::State().Active;
}

/** Track committed changes for shared style brushes. */
uint32 MDHarborStyle::PaletteRevision()
{
	return MDHarborTheme::State().Revision;
}

#undef LOCTEXT_NAMESPACE
