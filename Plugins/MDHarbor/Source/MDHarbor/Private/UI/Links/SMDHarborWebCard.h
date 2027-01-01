/** @file A locally rendered web card with an explicit browser action and an inline editing form. */
#pragma once

#include "Widgets/SCompoundWidget.h"

class SEditableTextBox;

/** A label and an optional description are editable independently of the URL. */
struct FMDHarborCardText
{
	FString Target;
	FString Label;
	FString Description;
};

DECLARE_DELEGATE_OneParam(FMDHarborCardChange, const FMDHarborCardText&);
DECLARE_DELEGATE_RetVal(TSharedRef<SWidget>, FMDHarborBuildCard);

/** A web card never embeds a browser or requests remote metadata. */
class MDHARBOR_API SMDHarborWebCard final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMDHarborWebCard) : _ReadOnly(true) {}
		SLATE_ARGUMENT(FMDHarborCardText, Content)
		SLATE_ARGUMENT(bool, ReadOnly)
		SLATE_EVENT(FMDHarborCardChange, OnChanged)
		SLATE_EVENT(FMDHarborBuildCard, OnBuildFace)
		SLATE_EVENT(FSimpleDelegate, OnEditing)
		SLATE_EVENT(FOnClicked, OnInline)
	SLATE_END_ARGS()

	/** Create a compact reader, or an address field for a newly inserted empty card. */
	void Construct(const FArguments& Args);
	/** Open the local form and focus its address without replacing pending edits. */
	FReply ShowForm();
	/** Let the slash-command owner focus an empty card after rebuilding its block list. */
	TSharedPtr<SEditableTextBox> GetAddressField() const { return Address; }
	/** Handle a key press routed from the focused widget and return the requested Slate actions. */
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	friend class FMDHarborInteraction;
#if WITH_DEV_AUTOMATION_TESTS
	friend class FMDHarborWebCardTest;
#endif
	/** Render only the reader until the user asks for editable fields. */
	void ShowCard();
	/** Keep valid changes in the document as the user types. */
	void Update();
	/** Return to the compact card. Discard an invalid partial address without changing the last valid target. */
	FReply Finish();
	/** Return whether this widget can receive keyboard focus. */
	virtual bool SupportsKeyboardFocus() const override { return true; }

	FMDHarborCardText Model;
	TSharedPtr<SEditableTextBox> Address;
	TSharedPtr<SEditableTextBox> Caption;
	TSharedPtr<SEditableTextBox> Summary;
	FMDHarborCardChange Changed;
	FMDHarborBuildCard BuildFace;
	FSimpleDelegate Editing;
	FOnClicked Convert;
	bool bReadOnly = true;
	bool bInvalid = false;
};
