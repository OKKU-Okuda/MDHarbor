/** @file MDHarborRegistryState.h
 * Private storage shared by registration, validation and dispatch. Only the editor thread may touch it.
 */
#pragma once

#include "Extensions/MDHarborExtensions.h"

class SMDHarborPreviewHost;

namespace MDHarborRegistry
{
	/** A caller owns the registration. Controls receive only the revocable dispatch ticket. */
	template <typename FeatureType>
	struct TFeature
	{
		FDelegateHandle Handle{FDelegateHandle::GenerateNewHandle};
		FDelegateHandle Ticket{FDelegateHandle::GenerateNewHandle};
		FeatureType Value;

		/** Store the callback in the host until its owner explicitly unregisters it. */
		explicit TFeature(FeatureType&& InValue) : Value(MoveTemp(InValue)) {}
	};

	/** Track views per renderer so removing one language cannot disrupt unrelated previews. */
	struct FRenderer : TFeature<FMDHarborFenceRenderer>
	{
		using TFeature<FMDHarborFenceRenderer>::TFeature;
		TArray<TWeakPtr<SMDHarborPreviewHost>> LiveViews;
		int32 NextSweep = 32;

		/** Bound expired slots while keeping bulk construction linear for pages full of diagrams. */
		void Track(const TSharedRef<SMDHarborPreviewHost>& View);
		/** Detach the client subtree or recreate it from the latest host-owned source. */
		void SetEnabled(bool bEnabled);
	};

	/** A missing stage means a single batch hook that sees all explicit transfers. */
	struct FTransfer
	{
		TOptional<EMDHarborTransferStage> Stage;
		FMDHarborTransferHook Execute;
	};

	/** One provider owns independent, typed registrations and a single user preference. */
	struct FEntry
	{
		FDelegateHandle Handle{FDelegateHandle::GenerateNewHandle};
		FMDHarborProvider Provider;
		bool bEnabled = true;
		TArray<TFeature<FMDHarborSlashCommand>> Commands;
		TArray<FRenderer> Renderers;
		TArray<TFeature<FMDHarborPreferenceAction>> Actions;
		TArray<TFeature<FMDHarborShortcut>> Shortcuts;
		TArray<TFeature<FMDHarborCodeLanguage>> CodeLanguages;
		TArray<TFeature<FTransfer>> Transfers;

		/** An empty provider holds an ID without publishing a blank settings card. */
		bool HasFeatures() const;
		/** Commit validated features. Individual registrations contain exactly one item. */
		FDelegateHandle Add(FMDHarborExtension&& Features, TOptional<EMDHarborTransferStage> Stage = {});
		/** Remove one feature by lifetime handle, leaving unrelated dispatch tickets valid. */
		bool Remove(FDelegateHandle Feature);
		/** Retire tickets, previews and syntax definitions together before notifying listeners. */
		void SetEnabled(bool bNewEnabled);
	};

	extern TArray<FEntry> Entries;
	extern bool bDispatching;
	extern bool bNotifying;
	extern TOptional<bool> MermaidEnabled;

	/** Read a saved choice without requiring the optional provider to be loaded. */
	bool ReadChoice(FName Id, bool bDefault);
	/** Notify views only once the registry is consistent. */
	void Notify(FName Id);
	/** Match a canonical language or one of the renderer's aliases. */
	bool Matches(const FMDHarborFenceRenderer& Renderer, const FString& Language);
	/** Reject invalid or duplicate owner IDs before reserving a preference key. */
	FText ValidateProvider(FName Id);
	/** Validate and normalize the entire candidate before publishing any features. */
	FText Validate(FMDHarborExtension& Candidate, FName OwnerId);
}
