/** @file A project-local preferences page with a dynamic catalog of editing extensions. */
#pragma once

#include "Extensions/MDHarborExtensions.h"
#include "Types/ISlateMetaData.h"
#include "Widgets/SCompoundWidget.h"

class FMDHarborMermaidRuntime;
class SBorder;
class SScrollBox;
class SMDHarborSkillSetup;

DECLARE_DELEGATE_OneParam(FOnMDHarborReloadPreference, bool);

/** Route an inline settings link to its own workspace without a global editor singleton. */
class FMDHarborPreferenceLink final : public ISlateMetaData
{
public:
	SLATE_METADATA_TYPE(FMDHarborPreferenceLink, ISlateMetaData)
	/** Keep the command weak so closing one document invalidates its own link. */
	explicit FMDHarborPreferenceLink(FOnClicked InOpen) : Open(MoveTemp(InOpen)) {}
	FOnClicked Open;
};

/** Preferences are created on demand and never write to the published document or project defaults. */
class MDHARBOR_API SMDHarborPreferences final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMDHarborPreferences) : _AutoReload(true), _CheckOnOpen(true), _RememberExtensions(true) {}
		/** Initial window preference, updated only by a deliberate toggle. */
		SLATE_ARGUMENT(bool, AutoReload)
		/** Check the current revision when a sheet opens without downloading it. */
		SLATE_ARGUMENT(bool, CheckOnOpen)
		/** Embedded and verification views may opt out of saving their extension switches. */
		SLATE_ARGUMENT(bool, RememberExtensions)
		SLATE_EVENT(FOnMDHarborReloadPreference, OnReloadChanged)
		SLATE_EVENT(FOnMDHarborReloadPreference, OnCheckOnOpenChanged)
		SLATE_EVENT(FOnClicked, OnClose)
		/** The window generates its own keyboard guide so extensions appear in both locations. */
		SLATE_ARGUMENT(TSharedPtr<SWidget>, ShortcutGuide)
	SLATE_END_ARGS()

	/** Build the settings page without destroying the active editor's selection or undo stack. */
	void Construct(const FArguments& Args);
	/** Review installed project skills from the startup notification. */
	void SelectSkills();
	/** Return whether this widget can receive keyboard focus. */
	virtual bool SupportsKeyboardFocus() const override { return true; }

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend class FMDHarborPreferenceFocusTest;
#endif
	/** Refresh only the list when an optional module or a preference changes. */
	void RebuildCards();
	/** Show all settings destinations without stacking a long list of unrelated controls. */
	TSharedRef<SWidget> BuildNavigation();
	/** Jump to the two shared project-level settings pages registered by the plugin. */
	TSharedRef<SWidget> BuildProjectSettings();
	/** Keep the draft color picker mounted when switching between categories. */
	int32 SelectedPage = 0;
	TSharedPtr<SScrollBox> SettingsScroll;
	TSharedPtr<SMDHarborSkillSetup> SkillsPage;
	/** An unset value leaves focus alone. A nameless descendant falls back to the page. */
	TOptional<FName> CaptureCardFocus(const TSharedPtr<SWidget>& Focus) const;
	/** Find the newly built equivalent of a former control, or its keyboard-accessible page. */
	TSharedPtr<SWidget> ResolveCardFocus(const TOptional<FName>& FocusTag);
	/** Respond to programmatic changes as well as the visible switches. */
	void HandleExtensionChanged(FName Id);
	/** Present any provider using its public metadata and the same enablement control. */
	TSharedRef<SWidget> BuildCard(const FMDHarborExtensionInfo& Info);
	/** Explicit, local setup actions live on this page, never inside a Markdown block. */
	TSharedRef<SWidget> BuildMermaidSetup();
	/** Show per-project skill installation status and explicit deployment actions. */
	TSharedRef<SWidget> BuildSkills();
	/** Guard the sole command that may make an HTTPS request behind a visible confirmation. */
	FReply InstallMermaid(bool bChooseFile, bool bAllowDownload);
	/** Commit the auto-reload preference and update the active window. */
	FReply ToggleReload();
	/** Change background checks independently from automatic reloads. */
	FReply ToggleCheckOnOpen();
	/** Re-query the registry, since a stale card must not re-register an unloaded extension. */
	FReply ToggleExtension(FName Id);

	TSharedPtr<FMDHarborMermaidRuntime> Runtime;
	TSharedPtr<SBorder> Cards;
	FOnMDHarborReloadPreference ReloadChanged;
	FOnMDHarborReloadPreference CheckOnOpenChanged;
	bool bCheckOnOpen = true;
	bool bAutoReload = true;
	bool bRememberExtensions = true;
};
