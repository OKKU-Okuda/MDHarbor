/** @file Check installation safety and the editable fallback without loading a browser module. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Extensions/Optional/MDHarborMermaidRuntime.h"
#include "Extensions/MDHarborFencePreview.h"
#include "Markdown/MDHarborMermaid.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"
#include "Support/MDHarborTestStorage.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Preferences/SMDHarborPreferences.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

/** Validate local files and fence syntax without linking or starting the renderer. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborMermaidPageTest, "MDHarbor.Markdown.Mermaid",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Only an absent or repairable pair may offer the installer. Reject any mismatched file. */
bool FMDHarborMermaidPageTest::RunTest(const FString& Parameters)
{
	using FPage = FMDHarborMermaidRuntime;
	// This test is compiled in a separate module. The syntax API must link without a browser or renderer.
	const TSet<FString> Syntax = MDHarborMermaid::Keywords();
	TestTrue(TEXT("Mermaid syntax is available through the exported editor API"),
		Syntax.Contains(TEXT("flowchart")) && Syntax.Contains(TEXT("sequenceDiagram")));
	TestTrue(TEXT("Both fence aliases are accepted"), MDHarborMermaid::IsLanguage(TEXT(" mermaid "))
		&& MDHarborMermaid::IsLanguage(TEXT("MMD")) && !MDHarborMermaid::IsLanguage(TEXT("mermaid2")));
	// Use an isolated verifier, leaving active documents and the global runtime untouched.
	int32 LateChanges = 0;
	const TSharedRef<FPage> Retired = MakeShared<FPage>();
	Retired->OnChanged.AddLambda([&LateChanges]() { ++LateChanges; });
	Retired->Reads.Submit([](const std::atomic<bool>&) { return FPage::FPayload{}; });
	Retired->Stop();
	Retired->Stop();
	Retired->Refresh();
	TestTrue(TEXT("A retained setup offer cannot restart verification after shutdown"),
		!Retired->IsBusy() && !Retired->Reads.HasWork() && !Retired->Poll(0.f)
		&& Retired->GetState() == FPage::EState::Disabled && LateChanges == 0);

	// Probe missing and incomplete installations in a temporary folder, never in the user's plugin.
	MDHarborTests::FStorage Scratch;
	FString Library = TEXT("stale");
	FText Missing, Error;
	TestTrue(TEXT("Missing files leave only a setup hint"), FPage::ReadRuntime(Scratch.Root, Library, Missing) == FPage::EState::Missing
		&& Library.IsEmpty() && !Missing.IsEmpty());
	// A disabled preference is a different recovery path from a missing package, even after a prior failure.
	const TSharedRef<FPage> Isolated = MakeShared<FPage>();
	Isolated->Finish(FPage::EState::Missing, Missing);
	Isolated->Finish(FPage::EState::Off);
	TestTrue(TEXT("Turning the extension off replaces the installation prompt without probing the machine"),
		!Isolated->GetMessage().IsEmpty() && !Isolated->GetMessage().EqualTo(Missing) && !Isolated->IsBusy());
	const FString Blocked = Scratch.Root / TEXT("Blocked");
	if (!IFileManager::Get().MakeDirectory(*(Blocked / TEXT("LICENSE")), true))
	{
		return false;
	}
	TestTrue(TEXT("A directory in place of the license is named and never offered a repair"),
		FPage::ReadRuntime(Blocked, Library, Error) == FPage::EState::Invalid && Error.ToString().Contains(TEXT("LICENSE")));
	Isolated->Finish(FPage::EState::Invalid, Error);
	TestTrue(TEXT("A conflicting local file keeps its specific recovery instructions"), Isolated->GetMessage().EqualTo(Error));
	if (!TestTrue(TEXT("Stage an unexpected script"), FFileHelper::SaveStringToFile(
		TEXT("invalid"), *(Scratch.Root / TEXT("mermaid.min.js")))))
	{
		return false;
	}
	TestTrue(TEXT("A script without its license is rejected"), FPage::ReadRuntime(Scratch.Root, Library, Error) == FPage::EState::Invalid
		&& Library.IsEmpty() && Error.ToString().Contains(TEXT("mermaid.min.js")) && !Error.EqualTo(Missing));
	if (!TestTrue(TEXT("Stage an incorrect notice of exactly the expected length"), FFileHelper::SaveStringToFile(
		FString::ChrN(1089, TEXT('x')), *(Scratch.Root / TEXT("LICENSE")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)))
	{
		return false;
	}
	TestTrue(TEXT("A mismatched pair never supplies code"), FPage::ReadRuntime(Scratch.Root, Library, Error) == FPage::EState::Invalid
		&& Library.IsEmpty() && !Error.EqualTo(Missing));
	TestTrue(TEXT("Override directives and excessive input cannot change renderer settings"),
		!MDHarborMermaid::Validate(TEXT("%%{init: {}}%%\ngraph LR")).IsEmpty()
		&& !MDHarborMermaid::Validate(TEXT("---\nconfig:\n---\nflowchart LR")).IsEmpty()
		&& !MDHarborMermaid::Validate(FString::ChrN(MDHarborMermaid::MaxSourceLength + 1, TEXT('A'))).IsEmpty());
	return true;
}

/** Check invalidation of edited and empty Mermaid blocks. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborMermaidFallbackTest, "MDHarbor.Slate.Mermaid",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check alias editing, byte-preserving source and safe module activation. */
bool FMDHarborMermaidFallbackTest::RunTest(const FString& Parameters)
{
	const bool bInitiallyLoaded = FModuleManager::Get().IsModuleLoaded(MDHarborMermaid::ModuleName);
	int32 Changes = 0;
	int32 SettingsOpened = 0;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&](const FString&) { ++Changes; }));
	const auto Find = [&](FName Tag)
	{
		const auto Visit = [&](auto& Self, const TSharedRef<SWidget>& Widget) -> TSharedPtr<SWidget>
		{
			if (Widget->GetTag() == Tag)
			{
				return Widget;
			}
			FChildren* Children = Widget->GetChildren();
			for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
			{
				if (TSharedPtr<SWidget> Child = Self(Self, Children->GetChildAt(Index)))
				{
					return Child;
				}
			}
			return {};
		};
		return Visit(Visit, Editor);
	};

	const FString Original = TEXT("~~~mmd\nflowchart LR\n A --> B\n~~~");
	Editor->SetMarkdownText(Original, true);
	TestTrue(TEXT("Reading a diagram does not change its fence"), Editor->GetMarkdownText() == Original && Changes == 0);
	if (const TSharedPtr<SWidget> Offer = Find(TEXT("MDHarbor.MermaidOffer")))
	{
		// The inline status must be readable without hovering, including while the first local check is pending.
		const TSharedPtr<STextBlock> Label = StaticCastSharedPtr<STextBlock>(Find(TEXT("MDHarbor.MermaidStatus")));
		const TSharedPtr<FMDHarborPreviewMetadata> Metadata = Offer->GetMetaData<FMDHarborPreviewMetadata>();
		FMDHarborPreviewStatus Status;
		TestTrue(TEXT("Visible and inspectable setup diagnostics agree"), Label && Metadata && Metadata->Inspect(Status)
			&& !Status.Message.IsEmpty() && Label->GetText().EqualTo(Status.Message));

		// Add a workspace after mounting the fence to verify deferred routing without an installer or global settings.
		Editor->AddMetadata(MakeShared<FMDHarborPreferenceLink>(FOnClicked::CreateLambda([&SettingsOpened]()
		{
			++SettingsOpened;
			return FReply::Handled();
		})));
		const TSharedPtr<SButton> Manage = StaticCastSharedPtr<SButton>(Find(TEXT("MDHarbor.ManageMermaid")));
		if (!TestTrue(TEXT("The offer exposes one extension settings action"), Manage.IsValid()))
		{
			return false;
		}
		Manage->UpdateAllAttributes();
		Manage->SimulateClick();
		TestTrue(TEXT("The inline action only opens this workspace's settings"), Manage->GetVisibility().IsVisible()
			&& SettingsOpened == 1 && Changes == 0 && Editor->GetMarkdownText() == Original);
	}
	if (!bInitiallyLoaded)
	{
		TestTrue(TEXT("A read-only recommendation keeps the source visible"), Find(TEXT("MDHarbor.MermaidOffer")).IsValid()
			&& Find(TEXT("MDHarbor.MermaidFallback")).IsValid());
		TestFalse(TEXT("Document construction does not eagerly load an unchecked module"),
			FModuleManager::Get().IsModuleLoaded(MDHarborMermaid::ModuleName));
	}
	Editor->SetMarkdownText(Original);
	Editor->EditPreviewBlock(0);
	const TSharedPtr<SMDHarborTextBox> Box = Editor->ProseBox({0});
	if (!TestTrue(TEXT("The code source is editable"), Box.IsValid()))
	{
		return false;
	}
	const FString Literal = TEXT("graph LR\n A[\"&lt;red&gt; &amp; <span color=\"red\">A</span>\"]");
	Box->SetText(FText::FromString(Literal));
	TestTrue(TEXT("Literal code can still be edited without any runtime"), Changes == 1
		&& Editor->Blocks[0].Text.Equals(Literal, ESearchCase::CaseSensitive));
	TArray<FMDHarborMarkdownBlock> Parsed;
	FMDHarborMarkdown::Parse(Editor->GetMarkdownText(), Parsed);
	TestTrue(TEXT("The mmd alias and literal code survive a Markdown round trip"), Parsed.Num() == 1
		&& Parsed[0].LinkTarget == TEXT("mmd") && Parsed[0].Text == Literal);
	Editor->SetMarkdownText(TEXT("~~~text\nA\n~~~"), true);
	TestFalse(TEXT("Plain code never recommends a diagram module"), Find(TEXT("MDHarbor.MermaidOffer")).IsValid());
	TestFalse(TEXT("Switching to plain text removes the setup explanation"), Find(TEXT("MDHarbor.MermaidStatus")).IsValid());
	TestFalse(TEXT("Plain code never instantiates a diagram"), Find(TEXT("MDHarbor.MermaidPreview")).IsValid());
	return true;
}

#endif
