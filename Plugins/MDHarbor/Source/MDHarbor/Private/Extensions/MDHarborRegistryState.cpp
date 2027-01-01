/** @file MDHarborRegistryState.cpp
 * Manage the lifetime of provider-owned callbacks, language definitions and preview hosts.
 */
#include "Extensions/MDHarborRegistryState.h"

#include "Extensions/SMDHarborPreviewHost.h"
#include "Markdown/MDHarborCodeBlockTypes.h"
#include "Markdown/MDHarborMermaid.h"
#include "Misc/ConfigCacheIni.h"

namespace MDHarborRegistry
{
	using FLanguages = MDHarborMarkdownEditor::FMDHarborCodeBlockTypeRegistry;

	TArray<FEntry> Entries;
	bool bDispatching = false;
	bool bNotifying = false;
	TOptional<bool> MermaidEnabled;

	/** Retain the established Mermaid preference key for existing installations. */
	bool ReadChoice(FName Id, bool bDefault)
	{
		if (Id == MDHarborMermaid::ExtensionId && MermaidEnabled.IsSet())
		{
			return MermaidEnabled.GetValue();
		}
		bool bResult = bDefault;
		if (GConfig)
		{
			if (Id == MDHarborMermaid::ExtensionId)
			{
				GConfig->GetBool(MDHarbor::SettingsSection, MDHarborMermaid::PreferenceKey, bResult, GEditorPerProjectIni);
			}
			else
			{
				GConfig->GetBool(MDHarbor::ExtensionSettingsSection, *Id.ToString(), bResult, GEditorPerProjectIni);
			}
		}
		return bResult;
	}

	/** Let listeners build replacement views while keeping registration order fixed during notification. */
	void Notify(FName Id)
	{
		TGuardValue<bool> Guard(bNotifying, true);
		FMDHarborExtensions::OnChanged().Broadcast(Id);
	}

	/** Match a canonical language or one of its aliases. */
	bool Matches(const FMDHarborFenceRenderer& Renderer, const FString& Language)
	{
		return Renderer.Language == Language || Renderer.Aliases.Contains(Language);
	}

	/** Grow the sweep interval with the number of live views. */
	void FRenderer::Track(const TSharedRef<SMDHarborPreviewHost>& View)
	{
		if (LiveViews.Num() >= NextSweep)
		{
			LiveViews.RemoveAllSwap([](const auto& Weak) { return !Weak.IsValid(); }, EAllowShrinking::No);
			NextSweep = LiveViews.Num() + FMath::Max(32, LiveViews.Num());
		}
		LiveViews.Add(View);
	}

	/** Replace only the preview subtree. Editable fields and their undo history belong to the host. */
	void FRenderer::SetEnabled(bool bEnabled)
	{
		for (const TWeakPtr<SMDHarborPreviewHost>& Weak : LiveViews)
		{
			if (TSharedPtr<SMDHarborPreviewHost> View = Weak.Pin())
			{
				if (bEnabled)
				{
					View->Attach(Value);
				}
				else
				{
					View->Detach();
				}
			}
		}
	}

	/** Leave providers with no features out of public lists. */
	bool FEntry::HasFeatures() const
	{
		return !Commands.IsEmpty() || !Renderers.IsEmpty() || !Actions.IsEmpty() || !Shortcuts.IsEmpty()
			|| !CodeLanguages.IsEmpty() || !Transfers.IsEmpty();
	}

	/** The same move-only installation path serves batch and single-feature registration. */
	FDelegateHandle FEntry::Add(FMDHarborExtension&& Features, TOptional<EMDHarborTransferStage> Stage)
	{
		FDelegateHandle Added;
		for (FMDHarborSlashCommand& Command : Features.Commands)
		{
			Added = Commands.Emplace_GetRef(MoveTemp(Command)).Handle;
		}
		for (FMDHarborFenceRenderer& Renderer : Features.Renderers)
		{
			Added = Renderers.Emplace_GetRef(MoveTemp(Renderer)).Handle;
		}
		for (FMDHarborPreferenceAction& Action : Features.Actions)
		{
			Added = Actions.Emplace_GetRef(MoveTemp(Action)).Handle;
		}
		for (FMDHarborShortcut& Shortcut : Features.Shortcuts)
		{
			Added = Shortcuts.Emplace_GetRef(MoveTemp(Shortcut)).Handle;
		}
		for (FMDHarborCodeLanguage& Language : Features.CodeLanguages)
		{
			if (bEnabled)
			{
				FLanguages::Get().RegisterLanguage(Language);
			}
			Added = CodeLanguages.Emplace_GetRef(MoveTemp(Language)).Handle;
		}
		if (Features.Transform)
		{
			Added = Transfers.Emplace_GetRef(FTransfer{Stage, MoveTemp(Features.Transform)}).Handle;
		}
		return Added;
	}

	/** Invoke lifetime-specific cleanup before releasing the callback that created a view. */
	bool FEntry::Remove(FDelegateHandle Feature)
	{
		const auto Owns = [Feature](const auto& Slot) { return Slot.Handle == Feature; };
		if (const int32 Index = Renderers.IndexOfByPredicate(Owns); Index != INDEX_NONE)
		{
			if (bEnabled)
			{
				Renderers[Index].SetEnabled(false);
			}
			Renderers.RemoveAt(Index);
			return true;
		}
		if (const int32 Index = CodeLanguages.IndexOfByPredicate(Owns); Index != INDEX_NONE)
		{
			if (bEnabled)
			{
				FLanguages::Get().UnregisterLanguage(CodeLanguages[Index].Value.TypeId);
			}
			CodeLanguages.RemoveAt(Index);
			return true;
		}
		return Commands.RemoveAll(Owns) || Actions.RemoveAll(Owns) || Shortcuts.RemoveAll(Owns) || Transfers.RemoveAll(Owns);
	}

	/** An old menu can never target a new activation, even when the owner and action names match. */
	void FEntry::SetEnabled(bool bNewEnabled)
	{
		if (bNewEnabled == bEnabled)
		{
			return;
		}
		bEnabled = bNewEnabled;
		for (MDHarborRegistry::TFeature<FMDHarborSlashCommand>& Item : Commands)
		{
			Item.Ticket = FDelegateHandle(FDelegateHandle::GenerateNewHandle);
		}
		for (MDHarborRegistry::TFeature<FMDHarborPreferenceAction>& Item : Actions)
		{
			Item.Ticket = FDelegateHandle(FDelegateHandle::GenerateNewHandle);
		}
		for (MDHarborRegistry::TFeature<FMDHarborShortcut>& Item : Shortcuts)
		{
			Item.Ticket = FDelegateHandle(FDelegateHandle::GenerateNewHandle);
		}
		for (const MDHarborRegistry::TFeature<FMDHarborCodeLanguage>& Item : CodeLanguages)
		{
			if (bEnabled)
			{
				FLanguages::Get().RegisterLanguage(Item.Value);
			}
			else
			{
				FLanguages::Get().UnregisterLanguage(Item.Value.TypeId);
			}
		}
		for (MDHarborRegistry::FRenderer& Renderer : Renderers)
		{
			Renderer.SetEnabled(bEnabled);
		}
	}
}
