/** @file A replaceable, host-owned fence surface safe across extension disablement and unload. */
#pragma once

#include "Extensions/MDHarborRegistryState.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

/** Keep all client widgets behind a replaceable slot owned by the host module. */
class SMDHarborPreviewHost final : public SMDHarborFencePreview
{
public:
	SLATE_BEGIN_ARGS(SMDHarborPreviewHost) {}
	SLATE_END_ARGS()

	/** Hold the source independently of the editor field so a preview can outlive a mode switch. */
	void Construct(const FArguments&, const FMDHarborFenceRenderer& Renderer, const FMDHarborFenceContext& Context, bool bEnabled)
	{
		Input = Context;
		if (bEnabled)
		{
			Attach(Renderer);
		}
		else
		{
			Detach();
		}
	}

	/** Activate a fresh view for this registration and its most recently edited source. */
	void Attach(const FMDHarborFenceRenderer& Renderer)
	{
		if (Renderer.CreateLivePreview)
		{
			// Retained copies must lose authority as soon as this particular host is detached.
			FMDHarborFenceContext Bound = Input;
			if (Input.OnInsertSample.IsBound())
			{
				Bound.OnInsertSample.BindSP(this, &SMDHarborPreviewHost::InsertSample, Generation);
			}
			if (Input.OnGoToLine.IsBound())
			{
				Bound.OnGoToLine.BindSP(this, &SMDHarborPreviewHost::GoToLine, Generation);
			}
			if (TSharedPtr<SMDHarborFencePreview> View = Renderer.CreateLivePreview(Bound))
			{
				Live = View;
				AddMetadata(MakeShared<FMDHarborPreviewMetadata>(SharedThis(this)));
				ChildSlot[View.ToSharedRef()];
				return;
			}
		}
		else
		{
			const TAttribute<FString> Attribute = TAttribute<FString>::Create(TAttribute<FString>::FGetter::CreateSP(this, &SMDHarborPreviewHost::Read));
			if (TSharedPtr<SWidget> Preview = Renderer.CreatePreview(Attribute))
			{
				ChildSlot[Preview.ToSharedRef()];
				return;
			}
		}
		Detach();
	}

	/** Return the current Markdown source of this preview. */
	FString Read() const { return Input.Source; }
	/** Return the language token of the active code fence. */
	const FString& Language() const { return Input.Language; }

	/** Receive the new source value without writing back to the editor during this callback. */
	virtual void SetSource(const FText& Value) override
	{
		// Invalidate layout only when the bound source really changed.
		if (!Input.Source.Equals(Value.ToString(), ESearchCase::CaseSensitive))
		{
			Input.Source = Value.ToString();
			if (TSharedPtr<SMDHarborFencePreview> View = Live.Pin())
			{
				// An update callback must not unload the view while its virtual method is on the stack.
				TGuardValue<bool> Guard(MDHarborRegistry::bDispatching, true);
				View->SetSource(Value);
			}
			Invalidate(EInvalidateWidgetReason::Layout);
		}
	}

	/** Return read-only preview state for diagnostics. */
	virtual FMDHarborPreviewStatus Inspect() const override
	{
		// Hold only this renderer during the virtual call and block reentrant changes to its registration.
		TGuardValue<bool> Guard(MDHarborRegistry::bDispatching, true);
		if (const TSharedPtr<SMDHarborFencePreview> View = Live.Pin())
		{
			return View->Inspect();
		}
		FMDHarborPreviewStatus Status;
		Status.State = EMDHarborPreviewState::Unavailable;
		return Status;
	}

	/** Request a supported presentation change without modifying Markdown and report whether it was accepted. */
	virtual bool Request(EMDHarborPreviewAction Action) override
	{
		// A presentation action must not detach its own widget or another renderer while on the stack.
		TGuardValue<bool> Guard(MDHarborRegistry::bDispatching, true);
		const TSharedPtr<SMDHarborFencePreview> View = Live.Pin();
		return View && View->Request(Action);
	}

	/** Replace the client subtree before its implementation module unloads. */
	void Detach()
	{
		Live.Reset();
		++Generation;
		if (TSharedPtr<FMDHarborPreviewMetadata> Attached = GetMetaData<FMDHarborPreviewMetadata>())
		{
			RemoveMetaData(Attached.ToSharedRef());
		}
		// This host can sit on either a light page or a separately themed code pane.
		ChildSlot
		[
			SNew(SBorder).BorderImage(MDHarborStyle::Round()).BorderBackgroundColor(MDHarborStyle::Tools)
			.Padding(10.f)
			[
				SNew(STextBlock).AutoWrapText(true).WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping)
				.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Mono"), 10)).ColorAndOpacity(MDHarborStyle::Text)
				.Text(this, &SMDHarborPreviewHost::ReadText)
			]
		];
	}

private:
	/** Do not accept document changes during construction or after unloading. */
	void InsertSample(const FText& Value, uint32 Session) const
	{
		if (Session == Generation && Live.IsValid())
		{
			Input.OnInsertSample.ExecuteIfBound(Value);
		}
	}
	/** Retire error-line actions together with the corresponding preview. */
	void GoToLine(int32 Line, uint32 Session) const
	{
		if (Session == Generation && Live.IsValid())
		{
			Input.OnGoToLine.ExecuteIfBound(Line);
		}
	}
	FMDHarborFenceContext Input;
	uint32 Generation = 0;

	/** Literal fallback preserves all markup when the renderer is unavailable. */
	FText ReadText() const { return FText::FromString(Input.Source); }
	TWeakPtr<SMDHarborFencePreview> Live;
};
