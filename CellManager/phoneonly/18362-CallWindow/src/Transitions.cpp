/*++

Module Name:

    Transitions.cpp

Abstract:

    CallingControls asks the host which storyboard to play as a calling view
    appears or disappears. These are the original transitions for composer zero.

--*/

#include "Page.h"

namespace CallWindow
{
using namespace winrt;

namespace
{
enum Transition
{
    None = 0,
    IncomingFromRight = 1,
    IncomingFromLeft,
    IncomingToRight,
    IncomingToLeft,
    IncomingFade,
    CallNew,
    CallExpand,
    CallMinimize,
    CallEnded,
    BarFadeIn = 11,
    BarFadeOut
};

struct __declspec(uuid("70eba616-2abb-3fd0-88eb-536a9bd36d0e")) ViewTransitioner : ::IInspectable
{
    virtual HRESULT __stdcall GetVisibleAnimation(CallingView view, boolean animate, Transition *transition) = 0;
    virtual HRESULT __stdcall GetCollapsedAnimation(CallingView view, boolean animate, Transition *transition) = 0;
    virtual HRESULT __stdcall OnCallEnded() = 0;
    virtual HRESULT __stdcall OnNewCall() = 0;
};

//
// Windows.UI.Xaml.dll exposes the window background through this private
// interface on Windows 10.
//
struct __declspec(uuid("06636c29-5a17-458d-8ea2-2422d997a922")) WindowPrivate : ::IInspectable
{
    virtual HRESULT __stdcall get_TransparentBackground(boolean *value) = 0;
    virtual HRESULT __stdcall put_TransparentBackground(boolean value) = 0;
};

struct __declspec(uuid("564a0f02-9a37-35cb-afe3-bb47e34192cf")) AnimationPlayer : ::IInspectable
{
    virtual HRESULT __stdcall SetTransitioner(ViewTransitioner *transitioner) = 0;
};

//
// A new or ended call changes the next animated transition of the progress
// view. Incoming views slide in and out on the side assigned to that view.
//
struct Transitioner : implements<Transitioner, ViewTransitioner>
{
    HRESULT __stdcall GetVisibleAnimation(CallingView view, boolean animate, Transition *transition) override
    {
        if (!transition)
        {
            return E_POINTER;
        }

        *transition = None;
        if (!animate)
        {
            return S_OK;
        }

        if (IsIncoming(view))
        {
            *transition = IsOnLeft(view) ? IncomingFromLeft : IncomingFromRight;
        }
        else if (view == CallingView::CallProgressFull)
        {
            *transition = m_newCall ? CallNew : CallExpand;
            m_newCall = false;
        }
        else
        {
            m_newCall = false;
            *transition = BarFadeIn;
        }

        return S_OK;
    }

    HRESULT __stdcall GetCollapsedAnimation(CallingView view, boolean animate, Transition *transition) override
    {
        if (!transition)
        {
            return E_POINTER;
        }

        *transition = None;
        if (!animate)
        {
            return S_OK;
        }

        if (IsIncoming(view))
        {
            const Transition slide = IsOnLeft(view) ? IncomingToLeft : IncomingToRight;
            *transition = m_newCall ? IncomingFade : slide;
        }
        else if (view == CallingView::CallProgressFull)
        {
            *transition = m_callEnded ? CallEnded : CallMinimize;
            m_callEnded = false;
        }
        else
        {
            m_callEnded = false;
            *transition = BarFadeOut;
        }

        return S_OK;
    }

    HRESULT __stdcall OnCallEnded() override
    {
        m_callEnded = true;
        return S_OK;
    }

    HRESULT __stdcall OnNewCall() override
    {
        m_newCall = true;
        return S_OK;
    }

private:
    static bool IsIncoming(CallingView view)
    {
        return view == CallingView::IncomingCallAnswerable ||
               view == CallingView::VideoIncomingCallAnswerable;
    }

    static bool IsOnLeft(CallingView view)
    {
        return view == CallingView::VideoIncomingCallAnswerable;
    }

    bool m_newCall = false, m_callEnded = false;
};

//
// CallingControls returns the coordinator's default interface. The view
// list at slot 28 is the only method needed outside the XAML metadata.
//
struct Coordinator : ::IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE Slot6() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot7() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot8() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot9() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot10() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot11() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot12() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot13() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot14() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot15() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot16() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot17() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot18() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot19() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot20() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot21() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot22() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot23() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot24() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot25() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot26() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot27() = 0;

    virtual HRESULT STDMETHODCALLTYPE SetViews(void *views) = 0;
};
}

void ConfigureViews(App& app, Object const& coordinator)
{
    if (const auto window = Xaml::Window::Current())
    {
        if (const auto options = window.try_as<WindowPrivate>())
        {
            check_hresult(options->put_TransparentBackground(true));
        }
    }

    auto views = single_threaded_vector<CallingView>();
    views.Append(CallingView::IncomingCallAnswerable);
    views.Append(CallingView::VideoIncomingCallAnswerable);
    views.Append(CallingView::CallProgressFull);
    views.Append(CallingView::MinimizedCallProgressExtension);

    check_hresult(static_cast<Coordinator *>(get_abi(coordinator))->SetViews(get_abi(views)));

    auto model = app.Get(coordinator, L"CallingShellCoordinator", L"CallProgressViewModel");
    auto transitions = app.Get(model, L"CallProgressViewModel", L"VisibilityTransitioner");
    auto player = transitions.as<AnimationPlayer>();
    auto handler = make_self<Transitioner>();

    check_hresult(player->SetTransitioner(handler.get()));
}
}
