/** @file Present a portable diagram source until the preview becomes available in preferences. */
#include "UI/Diagrams/SMDHarborMermaidOffer.h"
#include "UI/Theme/MDHarborTextMetrics.h"

#include "Extensions/MDHarborExtensionRegistry.h"
#include "Extensions/Optional/MDHarborMermaidRuntime.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Preferences/SMDHarborPreferences.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborMermaid"

/** A shared read-only probe serves every diagram. Opening a file never executes an installer. */
void SMDHarborMermaidOffer::Construct(const FArguments&, const FMDHarborFenceContext& InContext)
{
	Context = InContext;
	Runtime = FMDHarborMermaidRuntime::Acquire();
	Runtime->OnChanged.AddSP(this, &SMDHarborMermaidOffer::UpdateView);
	UpdateView();
}

/** Receive the new source value without writing back to the editor during this callback. */
void SMDHarborMermaidOffer::SetSource(const FText& Value)
{
	// Keep a local source even while rendering, ready for live disablement.
	Context.Source = Value.ToString();
	Preview.OnSourceChanged.ExecuteIfBound(Value);
}

/** Return read-only preview state for diagnostics. */
FMDHarborPreviewStatus SMDHarborMermaidOffer::Inspect() const
{
	using EState = FMDHarborMermaidRuntime::EState;
	EMDHarborPreviewState Status = EMDHarborPreviewState::Unavailable;
	if (Runtime->GetState() == EState::Checking)
	{
		Status = EMDHarborPreviewState::Loading;
	}
	else if (Runtime->GetState() == EState::Installing)
	{
		Status = EMDHarborPreviewState::Installing;
	}
	// Registration may have changed between verification and construction of this particular view.
	const FText Message = Runtime->GetMessage().IsEmpty()
		? LOCTEXT("OpenFailed", "Mermaid could not open this preview. Check the extension settings.")
		: Runtime->GetMessage();
	return { Status, 0, 0, Context.bDark, Message };
}

/** Request a supported presentation change without modifying Markdown and report whether it was accepted. */
bool SMDHarborMermaidOffer::Request(EMDHarborPreviewAction Action)
{
	// The automation driver may only request local verification.
	if (Action != EMDHarborPreviewAction::Refresh || Runtime->IsBusy())
	{
		return false;
	}
	Runtime->Refresh();
	return true;
}

/** Replace only the preview. Preserve focus, the exact fence text and the editor's history. */
void SMDHarborMermaidOffer::UpdateView()
{
	using EState = FMDHarborMermaidRuntime::EState;
	const FMDHarborMermaidRuntime::EState State = Runtime->GetState();
	if (State == EState::Ready)
	{
		if (Preview.Widget)
		{
			return;
		}
		Preview = FMDHarborExtensionRegistry::MakePreview(Context);
		if (Preview.Widget)
		{
			if (TSharedPtr<FMDHarborPreviewMetadata> Metadata = GetMetaData<FMDHarborPreviewMetadata>())
			{
				RemoveMetaData(Metadata.ToSharedRef());
			}
			SetTag(TEXT("MDHarbor.MermaidInstalled"));
			ChildSlot[Preview.Widget.ToSharedRef()];
			return;
		}
	}

	Preview = {};
	SetTag(TEXT("MDHarbor.MermaidOffer"));
	if (!GetMetaData<FMDHarborPreviewMetadata>())
	{
		AddMetadata(MakeShared<FMDHarborPreviewMetadata>(SharedThis(this)));
	}
	const TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
	// Keep the reason and recovery action above long source blocks and visible without a pointer.
	Body->AddSlot().AutoHeight()
	[
		SNew(STextBlock).Tag(TEXT("MDHarbor.MermaidStatus")).Text(Inspect().Message)
		.AutoWrapText(true).WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping)
		.LineHeightPercentage(MDHarborTextMetrics::LineHeight(130)).Font(MDHarborStyle::Font(10))
		.ColorAndOpacity(State == EState::Invalid || State == EState::Disabled ? MDHarborStyle::Danger : MDHarborStyle::Text)
	];
	Body->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 6, 0, 0)
	[
		SNew(SMDHarborButton).Tag(TEXT("MDHarbor.ManageMermaid")).Icon(EMDHarborIcon::Settings)
		.Tone(EMDHarborTone::Neutral).Text(this, &SMDHarborMermaidOffer::ActionLabel)
		.Visibility_Lambda([this]() { return CanManage() ? EVisibility::Visible : EVisibility::Collapsed; })
		.OnClicked(this, &SMDHarborMermaidOffer::OpenPreferences)
	];
	// Only the reading surface needs a second copy of the text. The editable field is already visible.
	if (!Context.OnInsertSample.IsBound())
	{
		Body->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
		[
			SNew(STextBlock).Tag(TEXT("MDHarbor.MermaidFallback")).AutoWrapText(true)
			.WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping)
			.Font(MDHarborStyle::Font(10)).ColorAndOpacity(MDHarborStyle::Text)
			.Text_Lambda([this]() { return FText::FromString(Context.Source); })
		];
	}
	ChildSlot[SNew(SBorder).BorderImage(MDHarborStyle::Card()).Padding(12.f)[Body]];
}

/** Resolve the parent after the offer is mounted. Do not cache a link across dock or document changes. */
TSharedPtr<FMDHarborPreferenceLink> SMDHarborMermaidOffer::FindPreferences() const
{
	for (TSharedPtr<SWidget> Parent = GetParentWidget(); Parent; Parent = Parent->GetParentWidget())
	{
		const TSharedPtr<FMDHarborPreferenceLink> Link = Parent->GetMetaData<FMDHarborPreferenceLink>();
		if (Link && Link->Open.IsBound())
		{
			return Link;
		}
	}
	return {};
}

/** Keep the action accurate even when used through the public API in a third-party widget. */
FText SMDHarborMermaidOffer::ActionLabel() const
{
	if (FindPreferences())
	{
		return LOCTEXT("ManagePreview", "Open extension settings");
	}
	return LOCTEXT("Recheck", "Check again");
}

/** A standalone preview may verify existing local files but never install software. */
bool SMDHarborMermaidOffer::CanManage() const
{
	return FindPreferences().IsValid() || (!Runtime->IsBusy() && Runtime->GetState() != FMDHarborMermaidRuntime::EState::Off);
}

/** Follow the nearest enclosing preferences link even when several document tabs are open. */
FReply SMDHarborMermaidOffer::OpenPreferences()
{
	if (const TSharedPtr<FMDHarborPreferenceLink> Link = FindPreferences())
	{
		return Link->Open.Execute();
	}
	if (CanManage())
	{
		Request(EMDHarborPreviewAction::Refresh);
	}
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
