/** @file MDHarborKeys.cpp
 * Index the same exact key combinations for dispatch, collision detection and display.
 */
#include "Extensions/Commands/MDHarborKeys.h"

#include "Extensions/MDHarborExtensions.h"
#include "Extensions/MDHarborShortcuts.h"
#include "Input/Events.h"

namespace MDHarborKeys
{
	/** Keep labels independent of engine-localized number names and long key descriptions. */
	static FString KeyLabel(const FKey& Key)
	{
		static const FKey Digits[] = {
			EKeys::Zero, EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four,
			EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine
		};
		for (int32 Digit = 0; Digit < UE_ARRAY_COUNT(Digits); ++Digit)
		{
			if (Digits[Digit] == Key)
			{
				return FString::FromInt(Digit);
			}
		}
		if (Key == EKeys::Comma)
		{
			return TEXT(",");
		}
		if (Key == EKeys::Backslash)
		{
			return TEXT("\\");
		}
		if (Key == EKeys::Equals)
		{
			return TEXT("=");
		}
		if (Key == EKeys::Hyphen)
		{
			return TEXT("-");
		}
		if (Key == EKeys::SpaceBar)
		{
			return TEXT("Space");
		}
		if (Key == EKeys::Escape)
		{
			return TEXT("Esc");
		}
		if (Key == EKeys::Left)
		{
			return TEXT("←");
		}
		if (Key == EKeys::Right)
		{
			return TEXT("→");
		}
		if (Key == EKeys::Up)
		{
			return TEXT("↑");
		}
		if (Key == EKeys::Down)
		{
			return TEXT("↓");
		}
		return Key.GetFName().ToString();
	}

	/** Map each exact modifier set to one slot. Ctrl is the platform command key. */
	static uint8 ModifierIndex(bool bCtrl, bool bShift, bool bAlt)
	{
		return (bCtrl ? 1 : 0) | (bShift ? 2 : 0) | (bAlt ? 4 : 0);
	}

	/** Compile the key map once after InputCore has initialized its key constants. */
	struct FBindings
	{
		/** Unbound modifier combinations always resolve to None. */
		struct FVariants
		{
			EAction Actions[8]{};
		};
		TMap<FKey, FVariants> ByKey;
		TMap<EAction, FText> Keycaps;

		/** The first binding is the displayed keycap. Later bindings add keyboard alternatives. */
		void Bind(EAction Action, FKey Key, bool bCtrl = true, bool bShift = false, bool bAlt = false)
		{
			EAction& Slot = ByKey.FindOrAdd(Key).Actions[ModifierIndex(bCtrl, bShift, bAlt)];
			check(Slot == EAction::None);
			Slot = Action;
			if (!Keycaps.Contains(Action))
			{
				Keycaps.Add(Action, FMDHarborShortcuts::FormatChord(FInputChord(Key, bShift, bCtrl, bAlt, false)));
			}
		}

		/** Keep window, editor and table chords together so extension validation sees every reservation. */
		FBindings()
		{
			using A = EAction;
			const auto Plain = [this](A Action, FKey Key) { Bind(Action, Key, false); };
			const auto Shift = [this](A Action, FKey Key) { Bind(Action, Key, false, true); };
			const auto CtrlShift = [this](A Action, FKey Key) { Bind(Action, Key, true, true); };
			const auto CtrlAlt = [this](A Action, FKey Key) { Bind(Action, Key, true, false, true); };
			const auto Alt = [this](A Action, FKey Key) { Bind(Action, Key, false, false, true); };
			const auto AltShift = [this](A Action, FKey Key) { Bind(Action, Key, false, true, true); };

			// Sheet navigation and window actions.
			Plain(A::Guide, EKeys::F1);
			Plain(A::Rename, EKeys::F2);
			Plain(A::Reload, EKeys::F5);
			Bind(A::Preferences, EKeys::Comma);
			Bind(A::QuickOpen, EKeys::P);
			CtrlShift(A::QuickPreview, EKeys::P);
			CtrlShift(A::StartEdit, EKeys::E);
			Bind(A::Save, EKeys::S);
			Alt(A::Back, EKeys::Left);
			Alt(A::Forward, EKeys::Right);
			Bind(A::PreviousSheet, EKeys::PageUp);
			Bind(A::NextSheet, EKeys::PageDown);
			Bind(A::Library, EKeys::Backslash);
			CtrlShift(A::Focus, EKeys::L);
			CtrlShift(A::Outline, EKeys::O);
			CtrlShift(A::Assets, EKeys::A);
			CtrlShift(A::PageWidth, EKeys::One);
			Bind(A::ZoomIn, EKeys::Equals);
			CtrlShift(A::ZoomIn, EKeys::Equals);
			Bind(A::ZoomIn, EKeys::Add);
			Bind(A::ZoomOut, EKeys::Hyphen);
			Bind(A::ZoomOut, EKeys::Subtract);
			Bind(A::ZoomReset, EKeys::Zero);
			Bind(A::ZoomReset, EKeys::NumPadZero);

			// Writing, search and view modes.
			Bind(A::Source, EKeys::E);
			CtrlShift(A::Split, EKeys::Two);
			Bind(A::Find, EKeys::F);
			Bind(A::Replace, EKeys::H);
			CtrlShift(A::FindDocument, EKeys::F);
			Plain(A::FindNext, EKeys::F3);
			Shift(A::FindPrevious, EKeys::F3);
			Bind(A::Undo, EKeys::Z);
			CtrlShift(A::Redo, EKeys::Z);
			Bind(A::Redo, EKeys::Y);
			Bind(A::Bold, EKeys::B);
			Bind(A::Italic, EKeys::I);
			Bind(A::Underline, EKeys::U);
			CtrlShift(A::Highlight, EKeys::H);
			CtrlShift(A::ClearFormat, EKeys::Backslash);
			CtrlShift(A::Strike, EKeys::X);
			CtrlShift(A::InlineCode, EKeys::B);
			Bind(A::Link, EKeys::K);
			CtrlShift(A::Unlink, EKeys::K);
			CtrlAlt(A::Paragraph, EKeys::Zero);
			CtrlAlt(A::Heading1, EKeys::One);
			CtrlAlt(A::Heading2, EKeys::Two);
			CtrlAlt(A::Heading3, EKeys::Three);
			CtrlShift(A::Numbered, EKeys::Seven);
			CtrlShift(A::Bulleted, EKeys::Eight);
			CtrlShift(A::Checklist, EKeys::Nine);
			Bind(A::SelectAll, EKeys::A);
			Bind(A::Copy, EKeys::C);
			Bind(A::Cut, EKeys::X);
			Bind(A::Paste, EKeys::V);
			CtrlShift(A::PastePlain, EKeys::V);
			CtrlShift(A::CopyMarkdown, EKeys::C);
			Bind(A::Duplicate, EKeys::D);
			Alt(A::MoveUp, EKeys::Up);
			Alt(A::MoveDown, EKeys::Down);
			Plain(A::Next, EKeys::Tab);
			Shift(A::Previous, EKeys::Tab);
			Plain(A::Confirm, EKeys::Enter);
			Shift(A::BreakLine, EKeys::Enter);
			Plain(A::Cancel, EKeys::Escape);
			Plain(A::DeleteSelection, EKeys::Delete);

			// Ctrl+D fills downward inside a grid and duplicates a block in ordinary text.
			Bind(A::GoToCell, EKeys::G);
			Bind(A::AddRow, EKeys::Enter);
			CtrlShift(A::AfterTable, EKeys::Enter);
			CtrlShift(A::InsertTableColumn, EKeys::J);
			CtrlShift(A::InsertTableContent, EKeys::M);
			Bind(A::FillRight, EKeys::R);
			Bind(A::SelectColumn, EKeys::SpaceBar);
			Shift(A::SelectRow, EKeys::SpaceBar);
			CtrlShift(A::SelectTable, EKeys::SpaceBar);
			AltShift(A::RowUp, EKeys::Up);
			AltShift(A::RowDown, EKeys::Down);
			AltShift(A::ColumnLeft, EKeys::Left);
			AltShift(A::ColumnRight, EKeys::Right);
		}

		/** Direct lookup avoids text conversion or allocation in the typing path. */
		EAction Lookup(const FKey& Key, bool bCtrl, bool bShift, bool bAlt) const
		{
			const FVariants* Variants = ByKey.Find(Key);
			return Variants ? Variants->Actions[ModifierIndex(bCtrl, bShift, bAlt)] : EAction::None;
		}
	};

	/** Share binding definitions for the lifetime of the editor module. */
	static const FBindings& Bindings()
	{
		static const FBindings Instance;
		return Instance;
	}

	/** Never interpret a layout's AltGr chord or a double command modifier as an editor action. */
	EAction Resolve(const FKeyEvent& Event)
	{
		const bool bCtrl = Event.IsControlDown() || Event.IsCommandDown();
		if ((Event.IsControlDown() && Event.IsCommandDown()) || (bCtrl && Event.IsRightAltDown()))
		{
			return EAction::None;
		}
		return Bindings().Lookup(Event.GetKey(), bCtrl, Event.IsShiftDown(), Event.IsAltDown());
	}

	/** Expose the primary binding for a single action, hiding optional aliases. */
	FText Hint(EAction Action)
	{
		return Bindings().Keycaps.FindRef(Action);
	}

	/** Keep localized action names first on all surfaces. */
	FText Tip(EAction Action, const FText& Label)
	{
		return FText::Format(INVTEXT("{0}   {1}"), Label, Hint(Action));
	}

	/** Restrict external shortcuts to command chords that cannot claim typing, navigation or host close. */
	static bool IsAssignable(const FInputChord& Chord)
	{
		if (!Chord.bCtrl || Chord.bAlt || Chord.bCmd || !Chord.Key.IsValid()
			|| Bindings().Lookup(Chord.Key, true, Chord.bShift, false) != EAction::None)
		{
			return false;
		}

		// Exclude close, quit, save-all and focus traversal even when no sheet command owns them.
		static const TSet<FKey> Keys = {
			EKeys::A, EKeys::B, EKeys::C, EKeys::D, EKeys::E, EKeys::F, EKeys::G, EKeys::H, EKeys::I,
			EKeys::J, EKeys::K, EKeys::L, EKeys::M, EKeys::N, EKeys::O, EKeys::P, EKeys::R, EKeys::T,
			EKeys::U, EKeys::V, EKeys::X, EKeys::Y, EKeys::Z,
			EKeys::Zero, EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six,
			EKeys::Seven, EKeys::Eight, EKeys::Nine,
			EKeys::F1, EKeys::F2, EKeys::F3, EKeys::F5, EKeys::F6, EKeys::F7, EKeys::F8, EKeys::F9,
			EKeys::F10, EKeys::F11, EKeys::F12
		};
		return Keys.Contains(Chord.Key);
	}

	/** Ignore repeats and unmodified input before querying the extension registry. */
	bool Dispatch(const FKeyEvent& Event, FName Surface, bool bReadOnly)
	{
		if (Event.IsRepeat() || Event.IsAltDown() || Event.IsControlDown() == Event.IsCommandDown()
			|| Resolve(Event) != EAction::None)
		{
			return false;
		}

		const FInputChord Chord(Event.GetKey(), Event.IsShiftDown(), true, false, false);
		for (const FMDHarborShortcutInfo& Info : FMDHarborExtensions::ListShortcuts())
		{
			if (Info.Chord == Chord)
			{
				return FMDHarborExtensions::InvokeShortcut(Info, {Surface, bReadOnly});
			}
		}
		return false;
	}
}

/** Use one canonical ordering and logical command modifier on every platform. */
FText FMDHarborShortcuts::FormatChord(const FInputChord& Chord)
{
	if (!Chord.Key.IsValid())
	{
		return FText::GetEmpty();
	}
	FString Result;
#if PLATFORM_MAC
	if (Chord.bCtrl)
	{
		Result += TEXT("Cmd+");
	}
	if (Chord.bCmd)
	{
		Result += TEXT("Ctrl+");
	}
#else
	if (Chord.bCtrl)
	{
		Result += TEXT("Ctrl+");
	}
	if (Chord.bCmd)
	{
		Result += TEXT("Cmd+");
	}
#endif
	if (Chord.bAlt)
	{
		Result += TEXT("Alt+");
	}
	if (Chord.bShift)
	{
		Result += TEXT("Shift+");
	}
	Result += MDHarborKeys::KeyLabel(Chord.Key);
	return FText::AsCultureInvariant(MoveTemp(Result));
}

/** Reject ambiguous registrations before any extension callbacks or menu entries are installed. */
bool FMDHarborShortcuts::Validate(const TArray<FMDHarborShortcut>& Entries, FText& OutError)
{
	OutError = FText::GetEmpty();
	TSet<FName> Ids;
	TArray<FInputChord> Chords;
	for (const FMDHarborShortcut& Entry : Entries)
	{
		if (Entry.Id.IsNone() || Ids.Contains(Entry.Id) || Entry.Label.IsEmptyOrWhitespace() || !Entry.Execute)
		{
			OutError = NSLOCTEXT("MDHarborShortcuts", "InvalidAction", "Each shortcut needs a unique ID, a label and a callback.");
			return false;
		}
		if (!MDHarborKeys::IsAssignable(Entry.Chord) || Chords.Contains(Entry.Chord))
		{
			OutError = FText::Format(NSLOCTEXT("MDHarborShortcuts", "InvalidKey", "Unavailable shortcut {0}. Choose an unused Ctrl or Ctrl+Shift shortcut with a letter, digit or function key."), FormatChord(Entry.Chord));
			return false;
		}
		Ids.Add(Entry.Id);
		Chords.Add(Entry.Chord);
	}
	return true;
}
