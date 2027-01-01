/** @file MDHarborRegistration.cpp
 * Public module registration API. The provider handle is the sole authority to add and remove its features.
 */
#include "Extensions/MDHarborRegistryState.h"

#define LOCTEXT_NAMESPACE "MDHarborExtensions"

namespace MDHarborRegistry
{
	/** Never mutate storage from a callback, a notification listener or another thread. */
	static bool CanChange()
	{
		return IsInGameThread() && !bDispatching && !bNotifying;
	}

	/** Keep failure reporting identical for the typed and batch entry points. */
	static FText Busy()
	{
		return LOCTEXT("Busy", "Register extensions on the editor thread outside callbacks.");
	}

	/** Insert providers in deterministic order and publish only fully validated registrations. */
	static FDelegateHandle Create(FMDHarborProvider&& Provider, FMDHarborExtension* Batch, FText* OutError)
	{
		const FName Id = Provider.Id;
		FText Error = CanChange() ? ValidateProvider(Id) : Busy();
		if (Error.IsEmpty() && Batch)
		{
			Error = Validate(*Batch, Id);
		}
		if (OutError)
		{
			*OutError = Error;
		}
		if (!Error.IsEmpty())
		{
			return {};
		}

		FEntry Entry;
		const FDelegateHandle Handle = Entry.Handle;
		Entry.bEnabled = ReadChoice(Id, Provider.bEnabledByDefault);
		Entry.Provider = MoveTemp(Provider);
		if (Batch)
		{
			Entry.Add(MoveTemp(*Batch));
		}
		Entries.Add(MoveTemp(Entry));
		Entries.Sort([](const FEntry& A, const FEntry& B)
		{
			if (A.Provider.Order != B.Provider.Order)
			{
				return A.Provider.Order < B.Provider.Order;
			}
			return A.Provider.Id.LexicalLess(B.Provider.Id);
		});
		if (Batch)
		{
			Notify(Id);
		}
		return Handle;
	}

	/** Never let a stale feature or UI ticket authorize changes to a replacement provider. */
	static FDelegateHandle AddFeature(FDelegateHandle Provider, FMDHarborExtension&& Candidate,
		FText* OutError, TOptional<EMDHarborTransferStage> Stage = {})
	{
		if (!CanChange())
		{
			if (OutError)
			{
				*OutError = Busy();
			}
			return {};
		}
		FEntry* Entry = Entries.FindByPredicate([Provider](const FEntry& Item) { return Item.Handle == Provider; });
		if (!Entry)
		{
			if (OutError)
			{
				*OutError = LOCTEXT("UnknownProvider", "Register the extension before adding features.");
			}
			return {};
		}
		const FName Id = Entry->Provider.Id;
		const FText Error = Validate(Candidate, Id);
		if (OutError)
		{
			*OutError = Error;
		}
		if (!Error.IsEmpty())
		{
			return {};
		}
		const FDelegateHandle Handle = Entry->Add(MoveTemp(Candidate), Stage);
		Notify(Id);
		return Handle;
	}
}

/** Reserve an owner without publishing an empty card or running callbacks. */
FDelegateHandle FMDHarborExtensions::RegisterProvider(FMDHarborProvider Provider, FText* OutError)
{
	return MDHarborRegistry::Create(MoveTemp(Provider), nullptr, OutError);
}

/** Keep existing modules source compatible while offering the per-feature API to new modules. */
FDelegateHandle FMDHarborExtensions::Register(FMDHarborExtension Extension, FText* OutError)
{
	FMDHarborProvider Provider{Extension.Id, MoveTemp(Extension.DisplayName), MoveTemp(Extension.Description),
		Extension.Order, Extension.bEnabledByDefault};
	return MDHarborRegistry::Create(MoveTemp(Provider), &Extension, OutError);
}

/** Add one slash command, including all aliases, in a single transaction. */
FDelegateHandle FMDHarborExtensions::RegisterCommand(FDelegateHandle Provider, FMDHarborSlashCommand Command, FText* OutError)
{
	FMDHarborExtension Feature;
	Feature.Commands.Add(MoveTemp(Command));
	return MDHarborRegistry::AddFeature(Provider, MoveTemp(Feature), OutError);
}

/** Register the renderer independently from its optional syntax rules. */
FDelegateHandle FMDHarborExtensions::RegisterRenderer(FDelegateHandle Provider, FMDHarborFenceRenderer Renderer, FText* OutError)
{
	FMDHarborExtension Feature;
	Feature.Renderers.Add(MoveTemp(Renderer));
	return MDHarborRegistry::AddFeature(Provider, MoveTemp(Feature), OutError);
}

/** Add a language and its syntax rules to the built-in code editor. */
FDelegateHandle FMDHarborExtensions::RegisterLanguage(FDelegateHandle Provider, FMDHarborCodeLanguage Language, FText* OutError)
{
	FMDHarborExtension Feature;
	Feature.CodeLanguages.Add(MoveTemp(Language));
	return MDHarborRegistry::AddFeature(Provider, MoveTemp(Feature), OutError);
}

/** Register one explicit preferences action under this extension. */
FDelegateHandle FMDHarborExtensions::RegisterAction(FDelegateHandle Provider, FMDHarborPreferenceAction Action, FText* OutError)
{
	FMDHarborExtension Feature;
	Feature.Actions.Add(MoveTemp(Action));
	return MDHarborRegistry::AddFeature(Provider, MoveTemp(Feature), OutError);
}

/** Reject conflicting shortcuts without affecting earlier successful registrations. */
FDelegateHandle FMDHarborExtensions::RegisterShortcut(FDelegateHandle Provider, FMDHarborShortcut Shortcut, FText* OutError)
{
	FMDHarborExtension Feature;
	Feature.Shortcuts.Add(MoveTemp(Shortcut));
	return MDHarborRegistry::AddFeature(Provider, MoveTemp(Feature), OutError);
}

/** Stage-specific hooks never run in another transfer context. */
FDelegateHandle FMDHarborExtensions::RegisterTransfer(FDelegateHandle Provider, EMDHarborTransferStage Stage,
	FMDHarborTransferHook Hook, FText* OutError)
{
	using EStage = EMDHarborTransferStage;
	if (Stage != EStage::ImportSheet && Stage != EStage::ExportSheet && Stage != EStage::ExportBundle)
	{
		if (OutError)
		{
			*OutError = LOCTEXT("InvalidStage", "Choose a supported import or export stage.");
		}
		return {};
	}
	FMDHarborExtension Feature;
	Feature.Transform = MoveTemp(Hook);
	return MDHarborRegistry::AddFeature(Provider, MoveTemp(Feature), OutError, Stage);
}

/** Detach all affected widgets before client code unloads, while leaving other providers untouched. */
bool FMDHarborExtensions::Unregister(FDelegateHandle Handle)
{
	using namespace MDHarborRegistry;
	if (!CanChange() || !Handle.IsValid())
	{
		return false;
	}
	FName Changed;
	{
		TGuardValue<bool> Guard(bDispatching, true);
		for (int32 Index = 0; Index < Entries.Num(); ++Index)
		{
			FEntry& Entry = Entries[Index];
			if (Entry.Handle == Handle)
			{
				if (Entry.HasFeatures())
				{
					Changed = Entry.Provider.Id;
				}
				Entry.SetEnabled(false);
				Entries.RemoveAt(Index);
				if (Changed.IsNone())
				{
					return true;
				}
				break;
			}
			if (Entry.Remove(Handle))
			{
				Changed = Entry.Provider.Id;
				break;
			}
		}
	}
	if (Changed.IsNone())
	{
		return false;
	}
	Notify(Changed);
	return true;
}

#undef LOCTEXT_NAMESPACE
