/** @file Render a staged, public documentation library in a private offscreen Slate window. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Extensions/MDHarborFencePreview.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Layout/Children.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Storage/MDHarborService.h"
#include "Support/MDHarborRenderFixture.h"
#include "Support/MDHarborTestControls.h"
#include "Support/MDHarborTestsLog.h"
#include "UI/Window/SMDHarborWindow.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SWindow.h"

namespace MDHarborPublishedSheetsPrivate
{
	/** Identify the next public sheet without retaining loaded documents or image resources. */
	struct FPage
	{
		FString Spec;
		FString Sheet;
	};

	/** Wait only for visible work. A missing optional renderer keeps its normal source fallback. */
	enum class EMedia : uint8
	{
		Ready,
		Image,
		Diagram,
		Error
	};

	/** Check a clipped Mermaid canvas after its DOM acknowledgement, without linking the browser module. */
	static EMedia InspectDiagramEdge(const TSharedRef<SWidget>& Widget, const FSlateRect& Visible)
	{
		using MDHarborTestControls::FindControl;
		const TSharedPtr<SWidget> Preview = FindControl<SWidget>(Widget, TEXT("MDHarbor.MermaidPreview"), NAME_None);
		if (!Preview || !Preview->GetVisibility().IsVisible())
		{
			return EMedia::Ready;
		}

		const TSharedPtr<SWidget> Browser = FindControl<SWidget>(Preview.ToSharedRef(), NAME_None, TEXT("SWebBrowser"));
		if (!Browser || !Browser->GetVisibility().IsVisible())
		{
			return EMedia::Ready;
		}

		// Ignore header-only fragments and leave room for rounding at the clip boundary.
		const FSlateRect Bounds = Browser->GetCachedGeometry().GetLayoutBoundingRect();
		const FSlateRect Canvas = Bounds.IntersectionWith(Visible);
		if (Canvas.GetSize().X < 36.f || Canvas.GetSize().Y < 8.f)
		{
			return EMedia::Ready;
		}

		const int32 X = FMath::FloorToInt((Canvas.Left + Canvas.Right) * .5f - Bounds.Left);
		const int32 Y = FMath::FloorToInt((Canvas.Top + Canvas.Bottom) * .5f - Bounds.Top);
		const FIntRect Sample(X - 16, Y - 2, X + 16, Y + 2);
		TArray<FColor> Pixels;
		FIntVector Size;
		if (!FSlateApplication::Get().TakeScreenshot(Browser.ToSharedRef(), Sample, Pixels, Size)
			|| Size.X != Sample.Width() || Size.Y != Sample.Height() || Pixels.Num() != Size.X * Size.Y)
		{
			return EMedia::Diagram;
		}

		// Both themes can show only the canvas margin here. Reject just an all-black texture.
		return Pixels.ContainsByPredicate([](const FColor& Pixel)
		{
			return Pixel.R || Pixel.G || Pixel.B;
		}) ? EMedia::Ready : EMedia::Diagram;
	}

	/** Inspect the actual preview controller and image slot without sleeping or ticking Slate recursively. */
	static EMedia Inspect(const TSharedRef<SWidget>& Widget, FSlateRect Viewport, bool bDeferred = false)
	{
		if (!Widget->GetVisibility().IsVisible())
		{
			return EMedia::Ready;
		}
		// A scroll panel clips its descendants before the window boundary.
		if (Widget->GetType() == TEXT("SScrollBox"))
		{
			Viewport = Viewport.IntersectionWith(Widget->GetCachedGeometry().GetLayoutBoundingRect());
		}
		const FName Tag = Widget->GetTag();
		if (bDeferred && Tag == TEXT("MDHarbor.Image.Placeholder"))
		{
			return EMedia::Image;
		}
		if (const TSharedPtr<FMDHarborPreviewMetadata> Controller = Widget->GetMetaData<FMDHarborPreviewMetadata>())
		{
			const FSlateRect Bounds = Widget->GetCachedGeometry().GetLayoutBoundingRect();
			if (Bounds.Bottom <= Viewport.Top || Bounds.Top >= Viewport.Bottom)
			{
				return EMedia::Ready;
			}
			FMDHarborPreviewStatus Status;
			if (!Controller->Inspect(Status))
			{
				return EMedia::Diagram;
			}
			switch (Status.State)
			{
			case EMDHarborPreviewState::Error:
				return EMedia::Error;
			case EMDHarborPreviewState::Empty:
			case EMDHarborPreviewState::Unavailable:
				return EMedia::Ready;
			case EMDHarborPreviewState::Ready:
			{
				if (Status.Requested != Status.Rendered)
				{
					return EMedia::Diagram;
				}
				// Content below the fold can have a visible header without a visible diagram.
				// Slate reports the full size even when the renderer only returns the clipped pixels.
				const FSlateRect Visible = Bounds.IntersectionWith(Viewport);
				if (Visible.GetSize().Y < 140.f || Visible.GetSize().X < 100.f)
				{
					return InspectDiagramEdge(Widget, Visible);
				}
				const FIntRect Crop(FMath::CeilToInt(Visible.Left - Bounds.Left), FMath::CeilToInt(Visible.Top - Bounds.Top),
					FMath::FloorToInt(Visible.Right - Bounds.Left), FMath::FloorToInt(Visible.Bottom - Bounds.Top));
				uint32 Surface = 0;
				return MDHarborRenderTests::DiagramPixels(Widget, Surface, Crop) ? EMedia::Ready : EMedia::Diagram;
			}
			default:
				return EMedia::Diagram;
			}
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			const EMedia State = Inspect(Children->GetChildAt(Index), Viewport, bDeferred || Tag == TEXT("MDHarbor.Image.Deferred"));
			if (State != EMedia::Ready)
			{
				return State;
			}
		}
		return EMedia::Ready;
	}

	/** A single independent offscreen reader. No live project windows are inspected. */
	struct FReader final
	{
		/** Bind a private window to the staged public library. */
		explicit FReader(const TSharedRef<FMDHarborService>& Service)
			: Hub(SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false))
			, Host(SNew(SWindow).ClientSize(FVector2f(1500.f, 980.f))
				.AutoCenter(EAutoCenter::None).ScreenPosition(FVector2f(64.f, 42.f))
				.AdjustInitialSizeAndPositionForDPIScale(false).CreateTitleBar(false)[Hub])
		{
			FSlateApplication::Get().AddWindow(Host);
		}

		/** Release the temporary editor on success, failure or cancellation. */
		~FReader()
		{
			Hub->Shutdown();
			Host->SetContent(SNullWidget::NullWidget);
			if (FSlateApplication::IsInitialized())
			{
				FSlateApplication::Get().DestroyWindowImmediately(Host);
			}
		}

		/** Reflow text and sheet controls before inspecting visible media. */
		bool Open(const FPage& Page, int32 PageIndex)
		{
			Index = PageIndex;
			Deadline = FPlatformTime::Seconds() + 12.;
			NextProbe = 0.;
			return Hub->OpenPublishedPage(Page.Spec, Page.Sheet) && !Hub->IsEditingDocument(Page.Spec)
				&& MDHarborRenderTests::Draw(Host, {}, {}) && MDHarborRenderTests::Draw(Host, {}, {});
		}

		const TSharedRef<SMDHarborWindow> Hub;
		const TSharedRef<SWindow> Host;
		int32 Index = INDEX_NONE;
		double Deadline = 0.;
		double NextProbe = 0.;
	};

	/** Overlap delayed media from a few pages. All Slate access stays on the game thread. */
	class FCapture final : public IAutomationLatentCommand
	{
	public:
		/** Retain only the staged library and its deterministic output order. */
		FCapture(FAutomationTestBase& InTest, const TSharedRef<FMDHarborService>& InService, const FString& InOutput,
			TArray<FPage>&& InPages)
			: Test(InTest), Service(InService), Output(InOutput), Pages(MoveTemp(InPages))
		{
		}

		/** Return true after every PNG is verified or the first reported failure. */
		virtual bool Update() override
		{
			bool bPending = false;
			for (TUniquePtr<FReader>& Slot : Readers)
			{
				// Allocate additional readers only when a previous page is waiting on asynchronous media.
				if (!Slot && Next < Pages.Num())
				{
					Slot = MakeUnique<FReader>(Service);
				}
				if (!Slot || FPlatformTime::Seconds() < Slot->NextProbe)
				{
					bPending |= Slot && Slot->Index != INDEX_NONE;
					continue;
				}
				FReader& Reader = *Slot;
				while (Reader.Index != INDEX_NONE || Next < Pages.Num())
				{
					if (Reader.Index == INDEX_NONE)
					{
						if (!Reader.Open(Pages[Next], Next))
						{
							Test.AddError(FString::Printf(TEXT("Could not open published page %d."), Next + 1));
							return true;
						}
						++Next;
					}
					const EMedia Pending = Inspect(Reader.Hub, Reader.Host->GetCachedGeometry().GetLayoutBoundingRect());
					if (Pending == EMedia::Error || (Pending != EMedia::Ready && FPlatformTime::Seconds() > Reader.Deadline))
					{
						MDHarborRenderTests::Draw(Reader.Host, Output, FString::Printf(TEXT("FailedPage%03d"), Reader.Index + 1));
						Test.AddError(FString::Printf(TEXT("Page %d failed to display its %s."), Reader.Index + 1,
							Pending == EMedia::Image ? TEXT("image") : TEXT("diagram")));
						return true;
					}
					if (Pending != EMedia::Ready)
					{
						Reader.NextProbe = FPlatformTime::Seconds() + .035;
						bPending = true;
						break;
					}
					const FString Frame = FString::Printf(TEXT("Page%03d"), Reader.Index + 1);
					if (!MDHarborRenderTests::Draw(Reader.Host, Output, Frame, &Frames))
					{
						Test.AddError(FString::Printf(TEXT("Could not render published page %d."), Reader.Index + 1));
						return true;
					}
					Reader.Index = INDEX_NONE;
					++Completed;
				}
			}
			if (bPending)
			{
				return false;
			}
			if (Test.TestEqual(TEXT("Every page was visited once"), Completed, Pages.Num())
				&& Test.TestTrue(TEXT("Each published sheet was written to its own PNG"), Frames.Finish()))
			{
				UE_LOG(LogMDHarborTests, Display, TEXT("MDHarbor: rendered %d published sheets in %s"), Completed, *FPaths::GetCleanFilename(Output));
			}
			return true;
		}

	private:
		FAutomationTestBase& Test;
		const TSharedRef<FMDHarborService> Service;
		const FString Output;
		const TArray<FPage> Pages;
		TUniquePtr<FReader> Readers[3];
		FMDHarborCaptureQueue Frames;
		int32 Next = 0;
		int32 Completed = 0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborPublishedSheetTest, "MDHarbor.Slate.PublishedSheets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

/** Check every published page in a staged test library without accessing the working library or drafts. */
bool FMDHarborPublishedSheetTest::RunTest(const FString&)
{
	FString Token;
	if (!FParse::Value(FCommandLine::Get(), TEXT("MDHarborReviewFixture="), Token))
	{
		AddInfo(TEXT("Supply a staged fixture to render published sheets."));
		return true;
	}

	FSlateApplication& Slate = FSlateApplication::Get();
	FGuid Id;
	if (!Slate.IsRenderingOffScreen() || !FParse::Param(FCommandLine::Get(), TEXT("MDHarborTestRendering"))
		|| !FParse::Param(FCommandLine::Get(), TEXT("unattended")) || !FGuid::ParseExact(Token, EGuidFormats::Digits, Id))
	{
		AddError(TEXT("Published sheet capture requires an isolated, unattended offscreen fixture."));
		return false;
	}

	// Use a generated directory name and ordinal filenames. No title, sheet ID or command argument becomes a path.
	const FString Name = Id.ToString(EGuidFormats::Digits);
	const FString Input = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("MDHarborTests") / Name);
	const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("MDHarborTests") / Name);
	IFileManager& Files = IFileManager::Get();
	// The staging script only creates published document directories. Reject private stores of any generation.
	TArray<FString> Folders;
	Files.FindFiles(Folders, *(Input / TEXT("*")), false, true);
	if (Folders.IsEmpty() || Files.IsSymlink(*Input)
		|| Folders.ContainsByPredicate([](const FString& Folder) { return Folder.StartsWith(TEXT(".")); })
		|| Files.DirectoryExists(*Output) || !Files.MakeDirectory(*Output, true))
	{
		AddError(TEXT("Supply a fresh fixture without private drafts."));
		return false;
	}

	const TSharedRef<FMDHarborService> Service = MakeShared<FMDHarborService>(Input);
	TArray<FMDHarborSpecSummary> Summaries;
	if (!Service->LoadSummaries(Summaries) || Summaries.IsEmpty())
	{
		AddError(TEXT("No published documents in this fixture."));
		return false;
	}

	using namespace MDHarborPublishedSheetsPrivate;
	TArray<FPage> Pages;
	for (const FMDHarborSpecSummary& Summary : Summaries)
	{
		FMDHarborSpec Spec;
		if (!Service->LoadSpec(Summary.Id, Spec) || Spec.Sheets.IsEmpty())
		{
			AddError(TEXT("A staged document could not be read."));
			return false;
		}
		for (const FMDHarborSheet& Sheet : Spec.Sheets)
		{
			Pages.Add({Spec.Id, Sheet.Id});
		}
	}

	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FCapture>(*this, Service, Output, MoveTemp(Pages)));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
