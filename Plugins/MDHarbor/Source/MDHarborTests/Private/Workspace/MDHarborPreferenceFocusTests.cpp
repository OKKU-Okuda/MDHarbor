/** @file Check keyboard targets across live preference rebuilds without focusing a desktop window. */
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Preferences/SMDHarborPreferences.h"

#include "Misc/AutomationTest.h"
#include "Widgets/Input/SButton.h"

/** Exercise the page's actual focus selection against detached Slate trees. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborPreferenceFocusTest, "MDHarbor.Workspace.Preferences.RebuildFocus",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Verify replacement, fallback and isolation without changing any user or extension setting. */
bool FMDHarborPreferenceFocusTest::RunTest(const FString&)
{
	const TSharedRef<SMDHarborPreferences> Page = SNew(SMDHarborPreferences).RememberExtensions(false);
	const FName Reload(TEXT("MDHarbor.AutoReload"));
	const TSharedPtr<SWidget> Before = Page->ResolveCardFocus(Reload);
	if (!TestTrue(TEXT("The reload switch accepts focus"), Before && Before->GetTag() == Reload))
	{
		return false;
	}
	const TOptional<FName> Tag = Page->CaptureCardFocus(Before);
	if (!TestTrue(TEXT("The original switch belongs to this page"), Tag.IsSet() && Tag.GetValue() == Reload))
	{
		return false;
	}

	// A notification replaces the cards, even when the displayed metadata has not changed.
	Page->RebuildCards();
	const TSharedPtr<SWidget> After = Page->ResolveCardFocus(Tag);
	if (!TestTrue(TEXT("The equivalent new control gets focus"), After && After != Before && After->GetTag() == Reload))
	{
		return false;
	}
	TestTrue(TEXT("The new control belongs to the next card tree"), Page->CaptureCardFocus(After).IsSet());

	// A provider can disappear or disable its action while verification is in flight.
	After->SetEnabled(false);
	TestTrue(TEXT("A disabled control falls back to the page"), Page->ResolveCardFocus(Tag).Get() == &Page.Get());
	TestTrue(TEXT("A missing action falls back to the page"),
		Page->ResolveCardFocus(FName(TEXT("MDHarbor.Action.Removed"))).Get() == &Page.Get());

	// A matching tag in another tab, the page itself and no focus all leave the current focus untouched.
	const TSharedPtr<SWidget> Outside = SNew(SButton).Tag(Reload);
	TestFalse(TEXT("An external control keeps focus"), Page->ResolveCardFocus(Page->CaptureCardFocus(Outside)).IsValid());
	TestFalse(TEXT("The page header and outer page are left alone"), Page->CaptureCardFocus(Page).IsSet());
	TestFalse(TEXT("A missing keyboard focus never asks for one"), Page->CaptureCardFocus({}).IsSet());
	return true;
}

#endif
