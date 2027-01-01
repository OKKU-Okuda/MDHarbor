/** @file Register the same original vectors for the document canvas and Unreal menu extensions. */
#include "UI/Controls/MDHarborIcons.h"

#include "Brushes/SlateImageBrush.h"
#include "Extensions/MDHarborIds.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Styling/SlateStyle.h"
#include "Styling/SlateStyleRegistry.h"

namespace MDHarborIcons
{
	using EIcon = EMDHarborIcon;

	/** Keep the resource stem and the enum spelling identical, including on case-sensitive filesystems. */
	struct FSource
	{
		EIcon Id; /**< Stable numeric public identifier. */
		const TCHAR* Stem; /**< Case-sensitive file stem and Unreal style key. */
	};

	// The enum values are part of the public API. New icons belong immediately before Count.
#define MDH_VECTOR(Name) { EIcon::Name, TEXT(#Name) }
	static constexpr FSource Sources[] = {
		MDH_VECTOR(Book), MDH_VECTOR(Library), MDH_VECTOR(Document), MDH_VECTOR(Folder),
		MDH_VECTOR(Sheets), MDH_VECTOR(Template), MDH_VECTOR(Outline), MDH_VECTOR(Focus),
		MDH_VECTOR(Expand), MDH_VECTOR(Collapse), MDH_VECTOR(Back), MDH_VECTOR(Forward), MDH_VECTOR(Left),
		MDH_VECTOR(Right), MDH_VECTOR(Up), MDH_VECTOR(Down), MDH_VECTOR(Plus), MDH_VECTOR(Minus),
		MDH_VECTOR(Close), MDH_VECTOR(More), MDH_VECTOR(Check), MDH_VECTOR(Edit), MDH_VECTOR(Save),
		MDH_VECTOR(Undo), MDH_VECTOR(Redo), MDH_VECTOR(Refresh), MDH_VECTOR(Search), MDH_VECTOR(Filter),
		MDH_VECTOR(Tag), MDH_VECTOR(Asset), MDH_VECTOR(Link), MDH_VECTOR(History), MDH_VECTOR(Warning),
		MDH_VECTOR(Info), MDH_VECTOR(Compare), MDH_VECTOR(Find), MDH_VECTOR(Replace), MDH_VECTOR(Preview),
		MDH_VECTOR(Source), MDH_VECTOR(Split), MDH_VECTOR(Blocks), MDH_VECTOR(Bold), MDH_VECTOR(Italic),
		MDH_VECTOR(Strike), MDH_VECTOR(Heading), MDH_VECTOR(Quote), MDH_VECTOR(List),
		MDH_VECTOR(Checklist), MDH_VECTOR(Table), MDH_VECTOR(Image), MDH_VECTOR(Code), MDH_VECTOR(Insert),
		MDH_VECTOR(Trash), MDH_VECTOR(Copy), MDH_VECTOR(Download), MDH_VECTOR(Upload),
		MDH_VECTOR(FolderPlus), MDH_VECTOR(Pin), MDH_VECTOR(Clock), MDH_VECTOR(Dot),
		MDH_VECTOR(Paragraph), MDH_VECTOR(NumberedList), MDH_VECTOR(AlignLeft), MDH_VECTOR(AlignCenter),
		MDH_VECTOR(AlignRight), MDH_VECTOR(MergeCells), MDH_VECTOR(UnmergeCells), MDH_VECTOR(FillCells),
		MDH_VECTOR(InsertRow), MDH_VECTOR(InsertColumn), MDH_VECTOR(Type), MDH_VECTOR(Property),
		MDH_VECTOR(Function), MDH_VECTOR(Grip), MDH_VECTOR(Video), MDH_VECTOR(Cut),
		MDH_VECTOR(ResizeLeft), MDH_VECTOR(ResizeRight), MDH_VECTOR(Settings), MDH_VECTOR(NewWindow),
		MDH_VECTOR(Underline), MDH_VECTOR(Highlight), MDH_VECTOR(ClearFormat), MDH_VECTOR(FontSize),
		MDH_VECTOR(LineSpacing), MDH_VECTOR(Indent), MDH_VECTOR(Outdent), MDH_VECTOR(Move),
		MDH_VECTOR(TextColor), MDH_VECTOR(Swap),
		MDH_VECTOR(MoveTop), MDH_VECTOR(MoveBottom), MDH_VECTOR(BoxChecked), MDH_VECTOR(BoxEmpty), MDH_VECTOR(Anchor),
	};
#undef MDH_VECTOR

	/** Reject gaps, duplicate resources and accidentally reordered enum values at compile time. */
	static constexpr bool CoversAllIcons()
	{
		constexpr int32 NumSources = UE_ARRAY_COUNT(Sources);
		if (NumSources + 1 != static_cast<int32>(EIcon::Count))
		{
			return false;
		}
		for (int32 Index = 0; Index < NumSources; ++Index)
		{
			if (static_cast<int32>(Sources[Index].Id) != Index + 1)
			{
				return false;
			}
		}
		return true;
	}
	static_assert(CoversAllIcons(), "Every visible MDHarbor icon needs an SVG resource.");

	/** The style set owns every brush. Painting needs only an indexed pointer lookup. */
	class FIconStyle final : public FSlateStyleSet
	{
	public:
		/** Let Slate rasterize on demand and share atlas entries at each physical size. */
		explicit FIconStyle(const FString& Directory)
			: FSlateStyleSet(TEXT("MDHarbor.Icons"))
		{
			SetContentRoot(Directory);
			for (const FSource& Source : Sources)
			{
				const int32 Index = static_cast<int32>(Source.Id);
				const FString File = RootToContentDir(Source.Stem, TEXT(".svg"));
				FSlateVectorImageBrush* Vector = new FSlateVectorImageBrush(File, FVector2f(16.f), FSlateColor::UseForeground());
				Set(FName(Source.Stem), Vector);
				ById[Index] = Vector;
			}
		}

		/** Skip the sentinel and any unknown external identifier without indexing beyond the array. */
		const FSlateBrush* Find(EIcon Icon) const
		{
			return Icon < EIcon::Count ? ById[static_cast<int32>(Icon)] : nullptr;
		}

	private:
		const FSlateBrush* ById[static_cast<int32>(EIcon::Count)]{}; /**< Non-owning handles valid until unregistration. */
	};

	static TUniquePtr<FIconStyle> ActiveStyle;

	/** Discover the plugin through the engine so both project and engine installs use the same resources. */
	void Register()
	{
		if (ActiveStyle)
		{
			return;
		}
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(MDHarbor::ModuleName);
		if (!ensure(Plugin.IsValid()))
		{
			return;
		}
		ActiveStyle = MakeUnique<FIconStyle>(FPaths::Combine(Plugin->GetBaseDir(), TEXT("Resources/Icons")));
		FSlateStyleRegistry::RegisterSlateStyle(*ActiveStyle);
	}

	/** Withdraw lookup names before releasing the backing vector brushes. */
	void Unregister()
	{
		if (!ActiveStyle)
		{
			return;
		}
		FSlateStyleRegistry::UnRegisterSlateStyle(*ActiveStyle);
		ActiveStyle.Reset();
	}

	/** Keep the paint path free of file, string and style registry lookups. */
	const FSlateBrush* Brush(EIcon Icon)
	{
		return ActiveStyle ? ActiveStyle->Find(Icon) : nullptr;
	}

	/** Large and small Unreal menu slots use the same vector at their respective layout sizes. */
	FSlateIcon ForMenu(EIcon Icon)
	{
		if (!Brush(Icon))
		{
			return FSlateIcon();
		}
		const FName Key(Sources[static_cast<int32>(Icon) - 1].Stem);
		return FSlateIcon(ActiveStyle->GetStyleSetName(), Key, Key);
	}
}
