/** @file MDHarborFileDropWindows.cpp
 * Let Slate receive a file drop even if the pointer stops on its first frame over the document.
 */
#include "Integrations/MDHarborMediaFiles.h"

#if PLATFORM_WINDOWS

#include "Framework/Docking/TabManager.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/SWindow.h"
#include "Windows/WindowsHWrapper.h"
#include "Windows/WindowsWindow.h"

namespace MDHarborMediaFiles
{
	/** Record acceptance only during the synchronous DragEnter call that owns this flag. */
	static thread_local bool* CopyOnEnter = nullptr;

	/** Signal that the document under the pointer accepts a copy. */
	void AcceptDropOnEnter()
	{
		if (CopyOnEnter)
		{
			*CopyOnEnter = true;
		}
	}

	/** Tie the native window to the lifetime of the installed OLE drop target. */
	struct FBoundWindow
	{
		/** Retain the window that handles the underlying Slate callbacks. */
		explicit FBoundWindow(TSharedRef<FWindowsWindow> InWindow)
			: Window(MoveTemp(InWindow))
		{
		}

		TSharedRef<FWindowsWindow> Window;
	};

	/** Preserve Slate file handling while reporting an accepted copy on entry into a floating tab. */
	class FFileDropTarget final : public IDropTarget
	{
	public:
		/** Hold a native COM reference for the lifetime of the forwarding target. */
		explicit FFileDropTarget(TSharedRef<FBoundWindow> InHost)
			: Host(MoveTemp(InHost))
		{
			Host->Window->AddRef();
		}

		/** Release the paired native reference after OLE releases the target. */
		~FFileDropTarget()
		{
			Host->Window->Release();
		}

		/** Return a referenced interface pointer when the target supports the requested interface. */
		HRESULT STDMETHODCALLTYPE QueryInterface(REFIID Id, void** Object) override
		{
			if (!Object)
			{
				return E_POINTER;
			}
			*Object = nullptr;
			if (Id != IID_IDropTarget && Id != IID_IUnknown)
			{
				return E_NOINTERFACE;
			}
			*Object = static_cast<IDropTarget*>(this);
			AddRef();
			return S_OK;
		}

		/** Acquire a COM reference and return the new reference count. */
		ULONG STDMETHODCALLTYPE AddRef() override
		{
			return ++Refs;
		}

		/** Release a COM reference and return the remaining reference count. */
		ULONG STDMETHODCALLTYPE Release() override
		{
			// Destroy the forwarding target after its last COM reference is released.
			const ULONG Count = --Refs;
			if (!Count)
			{
				delete this;
			}
			return Count;
		}

		/** Report whether the drop target accepts the supplied data object at the pointer location. */
		HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* Data, DWORD Keys, POINTL At, DWORD* Effect) override
		{
			// Let the active document accept the initial copy before another mouse event arrives.
			bCopy = false;
			Start = At;
			const DWORD Allowed = *Effect;

			// UE 5.9 can return DROPEFFECT_NONE on entry. Windows may then skip an immediate drop.
			TGuardValue<bool*> Guard(CopyOnEnter, &bCopy);
			const HRESULT Result = Host->Window->DragEnter(Data, Keys, At, Effect);
			if (SUCCEEDED(Result))
			{
				ApplyCopy(Allowed, Effect);
			}
			return Result;
		}

		/** Return the drop effect available at the current pointer location. */
		HRESULT STDMETHODCALLTYPE DragOver(DWORD Keys, POINTL At, DWORD* Effect) override
		{
			if (At.x != Start.x || At.y != Start.y)
			{
				bCopy = false;
			}
			const DWORD Allowed = *Effect;
			const HRESULT Result = Host->Window->DragOver(Keys, At, Effect);
			if (SUCCEEDED(Result))
			{
				ApplyCopy(Allowed, Effect);
			}
			return Result;
		}

		/** Notify the drop target that the pointer left its bounds. */
		HRESULT STDMETHODCALLTYPE DragLeave() override
		{
			// Let Slate clear the current drag state.
			return Host->Window->DragLeave();
		}

		/** Accept or reject the data object and return the resulting drop effect. */
		HRESULT STDMETHODCALLTYPE Drop(IDataObject* Data, DWORD Keys, POINTL At, DWORD* Effect) override
		{
			// Forward the original data to Unreal for validation and insertion.
			return Host->Window->Drop(Data, Keys, At, Effect);
		}

	private:
		/** Honor both the source's allowed effects and any effect Slate already selected. */
		void ApplyCopy(DWORD Allowed, DWORD* Effect) const
		{
			if (bCopy && (Allowed & DROPEFFECT_COPY) && *Effect == DROPEFFECT_NONE)
			{
				*Effect = DROPEFFECT_COPY;
			}
		}

		TSharedRef<FBoundWindow> Host;
		TAtomic<uint32> Refs{1};
		POINTL Start{};
		bool bCopy = false;
	};

	/** Manage one temporary OLE registration as the document tab moves between windows. */
	class FWindowRegistration
	{
	public:
		/** Restore the original registration when the tab callbacks release their shared state. */
		~FWindowRegistration()
		{
			Restore();
		}

		/** Restore the native target only while this registration still owns the binding. */
		void Restore()
		{
			if (const TSharedPtr<MDHarborMediaFiles::FBoundWindow> Previous = Bound.Pin())
			{
				const HWND Handle = static_cast<HWND>(Previous->Window->GetOSWindowHandle());
				if (::IsWindow(Handle) && ::RevokeDragDrop(Handle) == S_OK)
				{
					::RegisterDragDrop(Handle, &Previous->Window.Get());
				}
			}
			Bound.Reset();
		}

		/** Install the forwarding target only in a dedicated floating window. */
		void Refresh(const TSharedPtr<SDockTab>& Tab)
		{
			const TSharedPtr<SWindow> Host = Tab ? Tab->GetParentWindow() : nullptr;
			if (!Host || !Host->GetNativeWindow() || !Host->IsRegularWindow()
				|| Host == FGlobalTabmanager::Get()->GetRootWindow() || !Host->GetTitle().EqualTo(Tab->GetTabLabel()))
			{
				Restore();
				return;
			}

			const TSharedPtr<FGenericWindow> Native = Host->GetNativeWindow();
			if (const TSharedPtr<MDHarborMediaFiles::FBoundWindow> Previous = Bound.Pin(); Previous && Previous->Window == Native)
			{
				return;
			}
			Restore();

			const HWND Handle = static_cast<HWND>(Native->GetOSWindowHandle());
			if (!::IsWindow(Handle) || ::RevokeDragDrop(Handle) != S_OK)
			{
				return;
			}

			const TSharedPtr<FWindowsWindow> Window = StaticCastSharedPtr<FWindowsWindow>(Native);
			const TSharedRef<FBoundWindow> Binding = MakeShared<FBoundWindow>(Window.ToSharedRef());
			MDHarborMediaFiles::FFileDropTarget* Target = new FFileDropTarget(Binding);
			const HRESULT Result = ::RegisterDragDrop(Handle, Target);
			// A successful registration keeps its own COM reference.
			Target->Release();
			if (Result == S_OK)
			{
				Bound = Binding;
			}
			else
			{
				::RegisterDragDrop(Handle, Window.Get());
			}
		}

	private:
		// The binding expires when another owner revokes the OLE registration.
		TWeakPtr<FBoundWindow> Bound;
	};

	/** The document owns cleanup. Deferred activation or relocation cannot rebind a retired native target. */
	FSimpleDelegate EnableFileDrops(const TSharedRef<SDockTab>& Tab)
	{
		const TSharedRef<FWindowRegistration> Scope = MakeShared<FWindowRegistration>();
		const TWeakPtr<FWindowRegistration> Registration = Scope;
		const TWeakPtr<SDockTab> WeakTab = Tab;
		Tab->SetOnTabActivated(SDockTab::FOnTabActivatedCallback::CreateLambda([Registration](TSharedRef<SDockTab> Active, ETabActivationCause)
		{
			if (const TSharedPtr<MDHarborMediaFiles::FWindowRegistration> Live = Registration.Pin())
			{
				Live->Refresh(Active);
			}
		}));
		const auto Refresh = [Registration, WeakTab]()
		{
			if (const TSharedPtr<MDHarborMediaFiles::FWindowRegistration> Live = Registration.Pin())
			{
				Live->Refresh(WeakTab.Pin());
			}
		};
		Tab->SetOnTabRelocated(FSimpleDelegate::CreateLambda([Refresh]() { Refresh(); }));

		// A newly created tab receives its parent window after construction.
		Tab->RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateLambda([Refresh](double, float)
		{
			Refresh();
			return EActiveTimerReturnType::Stop;
		}));
		return FSimpleDelegate::CreateLambda([Scope]() { Scope->Restore(); });
	}
}

#endif
