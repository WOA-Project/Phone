/*++

Module Name:

    MinimizedCallPresenter.cpp

Abstract:

    The small call window. It keeps what the controller gave it, counts the duration and lets the hint
    ("Tap to ...") take turns with the name while the screen is on.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <netlistmgr.h>
#include <memory>
#include <new>
#include <wrl/client.h>
#include "ControllerNeeds.h"
#include "DeferredCall.h"
#include "DialogInfo.h"
#include "EventSinks.h"
#include "MinimizedCallPresenter.h"
#include "OneShotTimer.h"
#include "PhoneSettings.h"
#include "PresenterObject.h"

using namespace Microsoft::WRL;

namespace
{
//
// The hint comes after two seconds, stays for five and is away for eight
//
const DWORD FirstHintDelay = 2000;
const DWORD HintShownTime = 5000;
const DWORD HintHiddenTime = 8000;

const DWORD DurationPeriod = 1000;
const DWORD NoConnectionDialogTime = 7000;

//
// Kind of the second call if there is none
//
const DWORD NoCall = 99;

//
// CLSID_PalProductFeatures. Slot 4 says if a feature is on; feature 1 is a phone that has to say WLAN
// and not Wi-Fi.
//
const CLSID PalProductFeaturesClass = {0x44af8604, 0x94bb, 0x40fe, {0x8b, 0xd0, 0xa8, 0xd7, 0xd3, 0x6b, 0x44, 0xa7}};
const DWORD FeatureWlanWording = 1;

struct __declspec(uuid("5d763a3e-3029-4427-b38c-a97814f16ed1")) __declspec(novtable) IPalProductFeatures : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Slot3() = 0;                  // 3
    virtual BOOL STDMETHODCALLTYPE IsEnabled(DWORD feature) = 0;    // 4
};

bool AreEqual(const Text &first, const Text &second)
{
    return first.Length() == second.Length() &&
           memcmp(first.Get(), second.Get(), first.Length() * sizeof(WCHAR)) == 0;
}

class MinimizedCallPresenter : public PresenterObject<IMinimizedCallPresenter, IMinimizedCallView, IOneShotTimerEvents>
{
public:
    MinimizedCallPresenter();
    ~MinimizedCallPresenter();

    HRESULT Initialize(IPresenterDispatcher *dispatcher);

    //
    // IMinimizedCallPresenter
    //
    IFACEMETHODIMP Show(const MinimizedCallInfo *info) override;
    IFACEMETHODIMP SetScreenOn(BOOL on) override;
    IFACEMETHODIMP Hide() override;
    IFACEMETHODIMP_(BOOL) IsVisible() override;                     // of the view as well
    IFACEMETHODIMP_(MinimizedCallAction) GetTapAction() override;
    IFACEMETHODIMP Advise(IMinimizedCallPresenterEvents *events) override;
    IFACEMETHODIMP Unadvise(IMinimizedCallPresenterEvents *events) override;

    //
    // IMinimizedCallView
    //
    IFACEMETHODIMP GetName(HSTRING *name) override;
    IFACEMETHODIMP GetState(HSTRING *state) override;
    IFACEMETHODIMP GetDuration(HSTRING *duration) override;
    IFACEMETHODIMP GetBranding(HSTRING *branding) override;
    IFACEMETHODIMP GetHint(HSTRING *hint) override;
    IFACEMETHODIMP_(DWORD) GetKindIcon() override;
    IFACEMETHODIMP_(DWORD) GetOtherKindIcon() override;
    IFACEMETHODIMP_(BOOL) IsHintVisible() override;
    IFACEMETHODIMP_(BOOL) IsLineShown() override;
    IFACEMETHODIMP_(BOOL) IsVideoCall() override;
    IFACEMETHODIMP OnTapped(DWORD display) override;
    IFACEMETHODIMP Advise(IMinimizedCallViewEvents *events) override;
    IFACEMETHODIMP Unadvise(IMinimizedCallViewEvents *events) override;
    IFACEMETHODIMP Shutdown() override;
    IFACEMETHODIMP_(BOOL) IsRecording() override;

    //
    // IOneShotTimerEvents
    //
    IFACEMETHODIMP OnTimer(IOneShotTimer *timer) override;

private:
    HRESULT ShowNoConnectionDialog();
    HRESULT IsConnectionMissing(BOOL *missing);
    HRESULT IsConnectedToInternet(BOOL *connected);

    HRESULT SendChange(MinimizedCallChange change);
    HRESULT SendTapped(DWORD display);

    HRESULT UpdateHintTimer();
    HRESULT StartHintTimer(BOOL *wasHintVisible);
    void StopHintTimer(BOOL *wasHintVisible);
    HRESULT CreateHintTimer(DWORD milliseconds);
    void HandleHintTimer(IOneShotTimer *timer);
    void OnHintTime();
    HRESULT ToggleHint();

    HRESULT UpdateDurationTimer();
    HRESULT StartDurationTimer();
    void StopDurationTimer();
    static void CALLBACK OnDurationTime(PTP_CALLBACK_INSTANCE instance, void *context, PTP_TIMER timer);

    ComPtr<IOneShotTimer> m_hintTimer;
    PTP_TIMER m_durationTimer = nullptr;
    CriticalSection m_lock;
    ComPtr<IPresenterDispatcher> m_dispatcher;
    BOOL m_isShutDown = TRUE;
    BOOL m_isVisible = FALSE;
    Text m_name;
    Text m_state;
    Text m_branding;
    Text m_hint;
    DWORD m_kind = NoCall;
    DWORD m_otherKind = NoCall;
    BOOL m_hasHint = FALSE;
    FILETIME m_startTime = {};
    BOOL m_isRunning = FALSE;
    BOOL m_isScreenOn = TRUE;
    BOOL m_isVideoCall = FALSE;
    BOOL m_isLineShown = FALSE;
    BOOL m_isHintVisible = FALSE;
    MinimizedCallAction m_tapAction = MinimizedCallAction::None;
    BOOL m_isRecording = FALSE;
    EventSinks<IMinimizedCallPresenterEvents> m_events;
    EventSinks<IMinimizedCallViewEvents> m_viewEvents;
    ComPtr<IWorkQueue> m_dialogQueue;
};

MinimizedCallPresenter::MinimizedCallPresenter()
{
}

MinimizedCallPresenter::~MinimizedCallPresenter()
{
    {
        ScopedLock lock(m_lock);
        Expect(m_viewEvents.IsEmpty());
        Expect(m_events.IsEmpty());
        Expect(m_isShutDown);
    }
    m_dialogQueue.Reset();
    m_dispatcher.Reset();
    if (m_durationTimer != nullptr)
    {
        CloseThreadpoolTimer(m_durationTimer);
    }
}

HRESULT MinimizedCallPresenter::Initialize(IPresenterDispatcher *dispatcher)
{
    GetSystemTimeAsFileTime(&m_startTime);
    m_dispatcher = dispatcher;
    HRESULT hr = CreateWorkQueue(&m_dialogQueue);
    if (FAILED(hr))
    {
        return hr;
    }
    m_isShutDown = FALSE;
    return S_OK;
}

//
// Takes over everything first and then tells the view what is different. If the window was away the
// view hears about all of it.
//
HRESULT MinimizedCallPresenter::Show(const MinimizedCallInfo *info)
{
    ScopedLock lock(m_lock);

    BOOL wasVisible = m_isVisible;
    m_isVisible = TRUE;

    bool nameChanged = !AreEqual(m_name, info->Name);
    if (!m_name.Assign(info->Name))
    {
        return E_OUTOFMEMORY;
    }
    bool stateChanged = !AreEqual(m_state, info->State);
    if (!m_state.Assign(info->State))
    {
        return E_OUTOFMEMORY;
    }
    bool brandingChanged = !AreEqual(m_branding, info->Branding);
    if (!m_branding.Assign(info->Branding))
    {
        return E_OUTOFMEMORY;
    }
    bool hintChanged = !AreEqual(m_hint, info->Hint);
    if (!m_hint.Assign(info->Hint))
    {
        return E_OUTOFMEMORY;
    }

    BOOL hadHint = m_hasHint;
    m_hasHint = !m_hint.IsEmpty();
    BOOL hasHint = m_hasHint;

    BOOL startTimeChanged = CompareFileTime(&m_startTime, &info->StartTime) != 0;
    m_startTime = info->StartTime;
    BOOL wasRunning = m_isRunning;
    m_isRunning = info->IsRunning;
    BOOL wasLineShown = m_isLineShown;
    m_isLineShown = info->ShowLine;
    BOOL wasRecording = m_isRecording;
    m_isRecording = info->IsRecording;
    m_tapAction = info->TapAction;

    bool kindChanged = m_kind != info->Kind || m_otherKind != info->OtherKind;
    m_kind = info->Kind;
    m_otherKind = info->OtherKind;

    HRESULT hr;
    if (m_isVideoCall != info->IsVideoCall)
    {
        m_isVideoCall = info->IsVideoCall;
        hr = SendChange(MinimizedCallChange::VideoCall);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (!wasVisible)
    {
        hr = SendChange(MinimizedCallChange::Visible);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (!wasVisible || info->IsNewCall)
    {
        hr = SendChange(MinimizedCallChange::Shown);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (!wasVisible || nameChanged || wasRecording != info->IsRecording)
    {
        hr = SendChange(MinimizedCallChange::Name);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (!wasVisible || stateChanged)
    {
        hr = SendChange(MinimizedCallChange::State);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (!wasVisible || brandingChanged)
    {
        hr = SendChange(MinimizedCallChange::Branding);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (!wasVisible || hintChanged)
    {
        hr = SendChange(MinimizedCallChange::Hint);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (!wasVisible || kindChanged)
    {
        hr = SendChange(MinimizedCallChange::Kind);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (!wasVisible || startTimeChanged || wasRunning != info->IsRunning)
    {
        hr = UpdateDurationTimer();
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (!wasVisible || hadHint != hasHint || info->IsNewCall)
    {
        hr = UpdateHintTimer();
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (wasLineShown != info->ShowLine)
    {
        hr = SendChange(MinimizedCallChange::LineShown);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (wasRecording != info->IsRecording)
    {
        hr = SendChange(MinimizedCallChange::Recording);
        if (FAILED(hr))
        {
            return hr;
        }
    }

    //
    // The dialog waits for the user, so it runs on a thread of its own. Only the first time the call is
    // shown here.
    //
    if (!info->WasShownBefore)
    {
        ComPtr<MinimizedCallPresenter> self(this);
        PostCall(m_dialogQueue.Get(), [self]() { self->ShowNoConnectionDialog(); });
    }
    return S_OK;
}

//
// Some networks have no data while a call is on. The operator can have the phone say so.
//
HRESULT MinimizedCallPresenter::ShowNoConnectionDialog()
{
    BOOL missing;
    HRESULT hr = IsConnectionMissing(&missing);
    if (FAILED(hr))
    {
        return hr;
    }
    if (!missing)
    {
        return S_OK;
    }

    DialogInfo info;
    hr = LoadResourceText(L"IDS_NO_NETWORK_CONNECTIVITY_DIALOG_TITLE", &info.Title);
    if (FAILED(hr))
    {
        return hr;
    }
    ComPtr<IPalProductFeatures> features;
    hr = CoCreateInstance(PalProductFeaturesClass, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&features));
    if (FAILED(hr))
    {
        return hr;
    }
    hr = LoadResourceText(features->IsEnabled(FeatureWlanWording) ? L"IDS_NO_NETWORK_CONNECTIVITY_WLAN_DIALOG_BODY"
                                                                     : L"IDS_NO_NETWORK_CONNECTIVITY_DIALOG_BODY",
                             &info.Body);
    if (FAILED(hr))
    {
        return hr;
    }
    Text button;
    hr = LoadResourceText(L"IDS_NO_NETWORK_CONNECTIVITY_DIALOG_CLOSE", &button);
    if (FAILED(hr))
    {
        return hr;
    }
    if (!info.Buttons.Append(button))
    {
        return E_OUTOFMEMORY;
    }
    info.Timeout = NoConnectionDialogTime;

    ComPtr<ISystemDialog> dialog;
    hr = CreateSystemDialog(&dialog);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = dialog->Initialize(1, &info);
    if (FAILED(hr))
    {
        return hr;
    }
    DialogResult result;
    hr = dialog->ShowAndWait(&result);
    return FAILED(hr) ? hr : S_OK;
}

HRESULT MinimizedCallPresenter::IsConnectionMissing(BOOL *missing)
{
    *missing = FALSE;
    std::unique_ptr<ShellSettings> settings(new (std::nothrow) ShellSettings());
    if (settings == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = settings->Start();
    if (FAILED(hr))
    {
        return hr;
    }
    DWORD display;
    hr = settings->DisplayNoDataMessageDuringCall.Get(&display);
    if (FAILED(hr))
    {
        return hr;
    }
    if (display != 0)
    {
        BOOL connected;
        hr = IsConnectedToInternet(&connected);
        if (FAILED(hr))
        {
            return hr;
        }
        *missing = !connected;
    }
    return S_OK;
}

HRESULT MinimizedCallPresenter::IsConnectedToInternet(BOOL *connected)
{
    *connected = FALSE;
    ComPtr<INetworkListManager> networks;
    HRESULT hr = CoCreateInstance(CLSID_NetworkListManager, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&networks));
    if (FAILED(hr))
    {
        return hr;
    }
    VARIANT_BOOL isConnected = VARIANT_FALSE;
    hr = networks->get_IsConnectedToInternet(&isConnected);
    if (FAILED(hr))
    {
        return hr;
    }
    *connected = isConnected == VARIANT_TRUE;
    return S_OK;
}

HRESULT MinimizedCallPresenter::SetScreenOn(BOOL on)
{
    ScopedLock lock(m_lock);
    if (m_isScreenOn != on)
    {
        m_isScreenOn = on;
        HRESULT hr = UpdateDurationTimer();
        if (FAILED(hr))
        {
            return hr;
        }
        hr = UpdateHintTimer();
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

HRESULT MinimizedCallPresenter::Hide()
{
    ScopedLock lock(m_lock);
    m_hasHint = FALSE;
    if (m_isVisible)
    {
        m_isVisible = FALSE;
        m_tapAction = MinimizedCallAction::None;
        HRESULT hr = SendChange(MinimizedCallChange::Shown);
        if (FAILED(hr))
        {
            return hr;
        }
        hr = SendChange(MinimizedCallChange::Visible);
        if (FAILED(hr))
        {
            return hr;
        }
        hr = UpdateDurationTimer();
        if (FAILED(hr))
        {
            return hr;
        }
        hr = UpdateHintTimer();
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

BOOL MinimizedCallPresenter::IsVisible()
{
    ScopedLock lock(m_lock);
    return m_isVisible;
}

MinimizedCallAction MinimizedCallPresenter::GetTapAction()
{
    ScopedLock lock(m_lock);
    return m_tapAction;
}

HRESULT MinimizedCallPresenter::Advise(IMinimizedCallPresenterEvents *events)
{
    ScopedLock lock(m_lock);
    return m_events.Add(events);
}

HRESULT MinimizedCallPresenter::Unadvise(IMinimizedCallPresenterEvents *events)
{
    ScopedLock lock(m_lock);
    return m_events.Remove(events);
}

HRESULT MinimizedCallPresenter::GetName(HSTRING *name)
{
    ScopedLock lock(m_lock);
    if (!m_isRecording)
    {
        return m_name.CopyTo(name);
    }
    Text text;
    Text format;
    HRESULT hr = LoadResourceText(L"IDS_RECORDING_MINIMIZED_STATE", &format);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = text.Format(format.Get(), m_name.Get());
    if (FAILED(hr))
    {
        return hr;
    }
    return text.CopyTo(name);
}

HRESULT MinimizedCallPresenter::GetState(HSTRING *state)
{
    ScopedLock lock(m_lock);
    return m_state.CopyTo(state);
}

HRESULT MinimizedCallPresenter::GetDuration(HSTRING *duration)
{
    ScopedLock lock(m_lock);
    *duration = nullptr;
    if (m_isRunning)
    {
        Text text;
        HRESULT hr = FormatDuration(&m_startTime, nullptr, &text);
        if (FAILED(hr))
        {
            return hr;
        }
        return text.CopyTo(duration);
    }
    return S_OK;
}

HRESULT MinimizedCallPresenter::GetBranding(HSTRING *branding)
{
    ScopedLock lock(m_lock);
    return m_branding.CopyTo(branding);
}

HRESULT MinimizedCallPresenter::GetHint(HSTRING *hint)
{
    ScopedLock lock(m_lock);
    return m_hint.CopyTo(hint);
}

DWORD IconOfKind(DWORD kind)
{
    switch (kind)
    {
    case NoCall:
        return 0;

    case CallKindVideo:
        return 3;

    case CallKindRealTimeText:
        return 2;

    default:
        return 1;
    }
}

//
// These and IsLineShown, IsVideoCall do not take the lock
//
DWORD MinimizedCallPresenter::GetKindIcon()
{
    return IconOfKind(m_kind);
}

DWORD MinimizedCallPresenter::GetOtherKindIcon()
{
    return IconOfKind(m_otherKind);
}

BOOL MinimizedCallPresenter::IsHintVisible()
{
    ScopedLock lock(m_lock);
    return m_isHintVisible;
}

BOOL MinimizedCallPresenter::IsLineShown()
{
    return m_isLineShown;
}

BOOL MinimizedCallPresenter::IsVideoCall()
{
    return m_isVideoCall;
}

HRESULT MinimizedCallPresenter::OnTapped(DWORD display)
{
    HRESULT hr = SendTapped(display);
    return FAILED(hr) ? hr : S_OK;
}

HRESULT MinimizedCallPresenter::Advise(IMinimizedCallViewEvents *events)
{
    ScopedLock lock(m_lock);
    return m_viewEvents.Add(events);
}

HRESULT MinimizedCallPresenter::Unadvise(IMinimizedCallViewEvents *events)
{
    ScopedLock lock(m_lock);
    return m_viewEvents.Remove(events);
}

HRESULT MinimizedCallPresenter::Shutdown()
{
    ScopedLock lock(m_lock);
    m_dispatcher->Shutdown();
    StopDurationTimer();
    StopHintTimer(nullptr);
    m_isShutDown = TRUE;
    return S_OK;
}

BOOL MinimizedCallPresenter::IsRecording()
{
    ScopedLock lock(m_lock);
    return m_isRecording;
}

//
// The results of the listeners do not count. The lock stays taken while they run.
//
HRESULT MinimizedCallPresenter::SendChange(MinimizedCallChange change)
{
    ScopedLock lock(m_lock);
    EventSinks<IMinimizedCallViewEvents>::List listeners;
    HRESULT hr = m_viewEvents.Copy(&listeners);
    if (FAILED(hr))
    {
        return hr;
    }
    for (const auto &listener : listeners)
    {
        listener->OnChanged(change);
    }
    return S_OK;
}

HRESULT MinimizedCallPresenter::SendTapped(DWORD display)
{
    ScopedLock lock(m_lock);
    EventSinks<IMinimizedCallPresenterEvents>::List listeners;
    HRESULT hr = m_events.Copy(&listeners);
    if (FAILED(hr))
    {
        return hr;
    }
    for (const auto &listener : listeners)
    {
        listener->OnTapped(m_tapAction, display);
    }
    return S_OK;
}

HRESULT MinimizedCallPresenter::OnTimer(IOneShotTimer *timer)
{
    ComPtr<MinimizedCallPresenter> self(this);
    ComPtr<IOneShotTimer> source(timer);
    PostCall(m_dispatcher.Get(), [self, source]() { self->HandleHintTimer(source.Get()); });
    return S_OK;
}

void MinimizedCallPresenter::HandleHintTimer(IOneShotTimer *timer)
{
    ScopedLock lock(m_lock);

    //
    // An older timer may have been on its way when it was replaced
    //
    if (timer == m_hintTimer.Get())
    {
        OnHintTime();
    }
}

void MinimizedCallPresenter::OnHintTime()
{
    ScopedLock lock(m_lock);
    BOOL wasHintVisible = FALSE;
    if (m_hasHint)
    {
        ToggleHint();
    }
    else
    {
        StopHintTimer(&wasHintVisible);
        if (!wasHintVisible)
        {
            return;
        }
    }
    SendChange(MinimizedCallChange::HintVisible);
}

HRESULT MinimizedCallPresenter::UpdateHintTimer()
{
    ScopedLock lock(m_lock);
    BOOL wasHintVisible = FALSE;
    HRESULT hr;
    if (m_isVisible && m_isScreenOn && m_hasHint)
    {
        hr = StartHintTimer(&wasHintVisible);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    else
    {
        StopHintTimer(&wasHintVisible);
    }
    if (wasHintVisible)
    {
        hr = SendChange(MinimizedCallChange::HintVisible);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

HRESULT MinimizedCallPresenter::CreateHintTimer(DWORD milliseconds)
{
    ScopedLock lock(m_lock);
    HRESULT hr = OneShotTimer_CreateInstance(milliseconds, this, 0, m_hintTimer.ReleaseAndGetAddressOf());
    return FAILED(hr) ? hr : S_OK;
}

HRESULT MinimizedCallPresenter::StartHintTimer(BOOL *wasHintVisible)
{
    ScopedLock lock(m_lock);
    BOOL wasVisible = FALSE;
    FailFastUnless(m_isScreenOn);
    FailFastUnless(m_hasHint);
    FailFastUnless(m_isVisible);
    StopHintTimer(&wasVisible);
    HRESULT hr = CreateHintTimer(FirstHintDelay);
    if (FAILED(hr))
    {
        return hr;
    }
    m_hintTimer->Start();
    if (wasHintVisible != nullptr)
    {
        *wasHintVisible = wasVisible;
    }
    return S_OK;
}

HRESULT MinimizedCallPresenter::ToggleHint()
{
    ScopedLock lock(m_lock);
    FailFastUnless(m_isScreenOn);
    FailFastUnless(m_hasHint);
    FailFastUnless(m_isVisible);

    BOOL show = !m_isHintVisible;
    DWORD milliseconds = show ? HintShownTime : HintHiddenTime;
    StopHintTimer(nullptr);
    m_isHintVisible = show;
    HRESULT hr = CreateHintTimer(milliseconds);
    if (FAILED(hr))
    {
        return hr;
    }
    m_hintTimer->Start();
    return S_OK;
}

void MinimizedCallPresenter::StopHintTimer(BOOL *wasHintVisible)
{
    ScopedLock lock(m_lock);
    if (m_hintTimer != nullptr)
    {
        m_hintTimer->Stop();
        m_hintTimer.Reset();
    }
    if (wasHintVisible != nullptr)
    {
        *wasHintVisible = m_isHintVisible != FALSE;
    }
    m_isHintVisible = FALSE;
}

HRESULT MinimizedCallPresenter::UpdateDurationTimer()
{
    ScopedLock lock(m_lock);
    if (m_isVisible && m_isScreenOn && m_isRunning)
    {
        HRESULT hr = StartDurationTimer();
        if (FAILED(hr))
        {
            return hr;
        }
    }
    else
    {
        StopDurationTimer();
    }
    HRESULT hr = SendChange(MinimizedCallChange::Duration);
    return FAILED(hr) ? hr : S_OK;
}

//
// The timer holds a reference until it is stopped
//
HRESULT MinimizedCallPresenter::StartDurationTimer()
{
    ScopedLock lock(m_lock);
    FailFastUnless(m_isScreenOn);
    FailFastUnless(m_isVisible);
    if (m_durationTimer == nullptr)
    {
        AddRef();
        m_durationTimer = CreateThreadpoolTimer(OnDurationTime, this, nullptr);
        if (m_durationTimer == nullptr)
        {
            HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
            Release();
            return hr;
        }
    }
    LARGE_INTEGER due;
    due.QuadPart = -10000LL * DurationPeriod;
    FILETIME dueTime = {due.LowPart, static_cast<DWORD>(due.HighPart)};
    SetThreadpoolTimer(m_durationTimer, &dueTime, DurationPeriod, 0);
    return S_OK;
}

void MinimizedCallPresenter::StopDurationTimer()
{
    ScopedLock lock(m_lock);
    if (m_durationTimer != nullptr)
    {
        SetThreadpoolTimer(m_durationTimer, nullptr, 0, 0);

        //
        // The callback does not take the lock, so this cannot hang
        //
        WaitForThreadpoolTimerCallbacks(m_durationTimer, TRUE);
        CloseThreadpoolTimer(m_durationTimer);
        m_durationTimer = nullptr;
        Release();
    }
}

void CALLBACK MinimizedCallPresenter::OnDurationTime(PTP_CALLBACK_INSTANCE, void *context, PTP_TIMER)
{
    if (context != nullptr)
    {
        ComPtr<MinimizedCallPresenter> self(static_cast<MinimizedCallPresenter*>(context));
        PostCall(self->m_dispatcher.Get(), [self]() { self->SendChange(MinimizedCallChange::Duration); });
    }
}
}

HRESULT CreateMinimizedCallPresenter(IPresenterDispatcher *dispatcher, IMinimizedCallPresenter **presenter)
{
    *presenter = nullptr;
    ComPtr<MinimizedCallPresenter> made = MakePresenter<MinimizedCallPresenter>();
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = made->Initialize(dispatcher);
    if (FAILED(hr))
    {
        return hr;
    }
    *presenter = made.Detach();
    return S_OK;
}

IMinimizedCallView *GetMinimizedCallView(IMinimizedCallPresenter *presenter)
{
    return static_cast<MinimizedCallPresenter*>(presenter);
}
