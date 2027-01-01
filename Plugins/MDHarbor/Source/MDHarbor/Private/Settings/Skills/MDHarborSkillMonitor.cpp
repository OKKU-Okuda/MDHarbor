/** @file MDHarborSkillMonitor.cpp
 * Editor startup and notification integration for locally installed AI skills.
 */
#include "Settings/Skills/MDHarborSkillMonitor.h"

#include "Editor.h"
#include "Extensions/MDHarborIds.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Integrations/MDHarborModuleAccess.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Modules/ModuleManager.h"
#include "UI/Window/SMDHarborWindow.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "MDHarborSkills"

namespace MDHarborSkillMonitorPrivate
{
	static constexpr TCHAR Preference[] = TEXT("bCheckSkillUpdatesAtStartup");
}

/** Default to a local, read-only review in interactive editor sessions. */
bool FMDHarborSkillMonitor::IsEnabled()
{
	bool bEnabled = true;
	if (GConfig && !GEditorPerProjectIni.IsEmpty())
	{
		GConfig->GetBool(MDHarbor::SettingsSection, MDHarborSkillMonitorPrivate::Preference, bEnabled, GEditorPerProjectIni);
	}
	return bEnabled;
}

/** Save the user's preference in this project's local editor settings. */
void FMDHarborSkillMonitor::SetEnabled(bool bEnabled)
{
	if (GConfig && !GEditorPerProjectIni.IsEmpty())
	{
		GConfig->SetBool(MDHarbor::SettingsSection, MDHarborSkillMonitorPrivate::Preference, bEnabled, GEditorPerProjectIni);
		GConfig->Flush(false, GEditorPerProjectIni);
	}
}

/** Register once for a normal interactive editor start. */
void FMDHarborSkillMonitor::Start()
{
	if (GIsEditor && !IsRunningCommandlet() && !IsRunningGame() && !FApp::IsUnattended() && IsEnabled())
	{
		FEditorDelegates::OnEditorInitialized.AddRaw(this, &FMDHarborSkillMonitor::OnEditorInitialized);
	}
}

/** Disconnect every callback before the owning module shuts down. */
void FMDHarborSkillMonitor::Stop()
{
	FEditorDelegates::OnEditorInitialized.RemoveAll(this);
	FTSTicker::RemoveTicker(PollHandle);
	PollHandle.Reset();
	Requests.Drain();
	if (const TSharedPtr<SNotificationItem> Item = Notification.Pin())
	{
		Item->SetHyperlink(FSimpleDelegate());
		Item->ExpireAndFadeout();
	}
	Notification.Reset();
}

/** Start a background review after the main editor has initialized. */
void FMDHarborSkillMonitor::OnEditorInitialized(double)
{
	FEditorDelegates::OnEditorInitialized.RemoveAll(this);
	if (!IsEnabled() || !FSlateApplication::IsInitialized())
	{
		return;
	}
	Requests.Submit([Project = FMDHarborSkillPlan::ProjectRoot()](const std::atomic<bool>& Cancelled)
	{
		return FMDHarborSkillPlan::Inspect(Project, Cancelled);
	});
	PollHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FMDHarborSkillMonitor::Poll), .25f);
}

/** Present one summary for recognized updates, leaving new and customized skills alone. */
bool FMDHarborSkillMonitor::Poll(float)
{
	FMDHarborSkillPlan Review;
	if (!Requests.Poll(Review))
	{
		return Requests.HasWork();
	}
	const int32 Count = Review.UpdateCount();
	if (Count > 0 && IsEnabled() && FSlateApplication::IsInitialized() && !IsEngineExitRequested())
	{
		FNotificationInfo Info(FText::Format(LOCTEXT("Updates", "MDHarbor skill updates available ({0})"), FText::AsNumber(Count)));
		Info.Hyperlink = FSimpleDelegate::CreateStatic(&FMDHarborSkillMonitor::ReviewUpdates);
		Info.HyperlinkText = LOCTEXT("ReviewUpdates", "Review AI skills");
		Info.ExpireDuration = 12.f;
		Notification = FSlateNotificationManager::Get().AddNotification(Info);
	}
	return false;
}

/** Show the active project's skills page without navigating away from an edited sheet. */
void FMDHarborSkillMonitor::ReviewUpdates()
{
	IMDHarborModule* Module = FModuleManager::GetModulePtr<IMDHarborModule>(MDHarbor::ModuleName);
	if (!Module || IsEngineExitRequested())
	{
		return;
	}
	FGlobalTabmanager::Get()->TryInvokeTab(FName(MDHarbor::ModuleName));
	if (const TSharedPtr<SMDHarborWindow> Window = Module->GetWindow().Pin())
	{
		Window->OpenSkillPreferences();
	}
}

#undef LOCTEXT_NAMESPACE
