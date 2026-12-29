/*++

Module Name:

    IncomingCallRingtoneManager.cpp

Abstract:

    When a call begins to ring. The phone looks up who calls first, because the ringtone and the spoken
    text depend on it. So there are two timers: RingDelay is waited for in any case, then up to
    RingWait more if the search is not finished.

Environment:

    User mode, ARM64

--*/

#include "IncomingCallRingtoneManagerObject.h"
#include "ListenerIds.h"
#include "PresenterSupport.h"

using Microsoft::WRL::ComPtr;

namespace
{
//
// Only these say something about the sound
//
bool ConcernsSound(CallInfoChange change)
{
    switch (change)
    {
    case CallChangedDisplayName:
    case CallChangedNumber:
    case CallChangedState:
    case CallChangedSystemType:
    case CallChangedText1912:
    case CallChangedValue3032:
    case CallChangedLine:
    case CallChangedWaiting:
        return true;
    default:
        return false;
    }
}
}

HRESULT CreateRingtoneManager(ICallInfoItem *incoming, ICallInfoItem *current, IPresenterDispatcher *dispatcher,
                              IRingtoneManager **manager)
{
    *manager = nullptr;
    ComPtr<IncomingCallRingtoneManager> made;
    made.Attach(new (std::nothrow) IncomingCallRingtoneManager);
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = made->Initialize(incoming, current, dispatcher);
    if (FAILED(hr))
    {
        return hr;
    }
    *manager = made.Detach();
    return S_OK;
}

IncomingCallRingtoneManager::~IncomingCallRingtoneManager()
{
    ScopedLock lock(m_lock);
    Expect(m_sinks.IsEmpty());
    Expect(m_isShutDown);
}

HRESULT IncomingCallRingtoneManager::Initialize(ICallInfoItem *incoming, ICallInfoItem *current,
                                                IPresenterDispatcher *dispatcher)
{
    HRESULT hr = m_shellSettings.Start();
    if (FAILED(hr))
    {
        return hr;
    }
    if (SUCCEEDED(m_testSettings.Start()))
    {
        m_testSettings.Started = TRUE;
    }
    m_dispatcher = dispatcher;
    hr = CreateRingtonePlayer(&m_player);
    if (FAILED(hr))
    {
        return hr;
    }
    m_current = current;
    hr = SetIncomingCall(incoming, true);
    if (FAILED(hr))
    {
        return hr;
    }
    m_isShutDown = FALSE;
    return S_OK;
}

IFACEMETHODIMP IncomingCallRingtoneManager::QueryInterface(REFIID iid, void **object)
{
    if (object != nullptr && iid == IID_CallInfoItemListener)
    {
        *object = static_cast<ICallInfoItemListener*>(this);
        AddRef();
        return S_OK;
    }
    if (object != nullptr && iid == IID_OneShotTimerEvents)
    {
        *object = static_cast<IOneShotTimerEvents*>(this);
        AddRef();
        return S_OK;
    }
    return PresenterObject::QueryInterface(iid, object);
}

IFACEMETHODIMP IncomingCallRingtoneManager::Shutdown()
{
    ScopedLock lock(m_lock);
    StopTimer(m_delayTimer);
    StopTimer(m_waitTimer);
    if (!m_isShutDown)
    {
        HRESULT hr = Stop();
        if (FAILED(hr))
        {
            return hr;
        }
        m_state = State::ShutDown;
        hr = m_incoming->RemoveListener(this);
        if (FAILED(hr))
        {
            return hr;
        }
        m_isShutDown = TRUE;
    }
    return S_OK;
}

IFACEMETHODIMP IncomingCallRingtoneManager::Advise(IRingtoneManagerEvents *events)
{
    ScopedLock lock(m_lock);
    HRESULT hr = m_sinks.Add(events);
    if (FAILED(hr))
    {
        return hr;
    }
    ComPtr<ICallInfoItem> call = m_incoming;
    if (IsRinging())
    {
        events->OnRingingStarted(call.Get());
    }
    return S_OK;
}

IFACEMETHODIMP IncomingCallRingtoneManager::Unadvise(IRingtoneManagerEvents *events)
{
    ScopedLock lock(m_lock);
    return m_sinks.Remove(events);
}

HRESULT IncomingCallRingtoneManager::NotifyRinging()
{
    ScopedLock lock(m_lock);
    if (m_areListenersTold)
    {
        return S_OK;
    }
    m_areListenersTold = TRUE;
    return SendToAll(m_lock, m_sinks,
                     [this](IRingtoneManagerEvents *events) { events->OnRingingStarted(m_incoming.Get()); });
}

IFACEMETHODIMP IncomingCallRingtoneManager::Stop()
{
    ScopedLock lock(m_lock);
    if (m_state == State::Playing)
    {
        HRESULT hr = StopSound();
        if (FAILED(hr))
        {
            return hr;
        }
        m_state = State::Stopped;
    }
    return S_OK;
}

//
// The call waiting tone depends on the line of the current call
//
IFACEMETHODIMP IncomingCallRingtoneManager::SetCurrentCall(ICallInfoItem *call)
{
    ScopedLock lock(m_lock);
    if (call == m_current.Get())
    {
        return S_OK;
    }
    m_current = call;
    if (IsRinging() && m_sound == Sound::CallWaiting)
    {
        HRESULT hr = Play();
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (IsRinging())
    {
        HRESULT hr = NotifyRinging();
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

IFACEMETHODIMP_(BOOL) IncomingCallRingtoneManager::IsRinging()
{
    ScopedLock lock(m_lock);
    return m_areListenersTold || m_state == State::Playing || m_state == State::Stopped;
}

IFACEMETHODIMP IncomingCallRingtoneManager::Ring(ICallInfoItem *call)
{
    HRESULT hr = SetIncomingCall(call, false);
    return FAILED(hr) ? hr : S_OK;
}

//
// The tone for a second call comes at once. The first call waits for RingDelay even if the caller is known.
//
HRESULT IncomingCallRingtoneManager::SetIncomingCall(ICallInfoItem *call, bool isFirst)
{
    ScopedLock lock(m_lock);
    if (m_incoming.Get() == call)
    {
        return S_OK;
    }

    Sound sound;
    HRESULT hr = GetSound(call, &sound, nullptr);
    if (FAILED(hr))
    {
        return hr;
    }
    ForgetIncomingCall();
    m_incoming = call;
    hr = m_incoming->AddListener(this);
    if (FAILED(hr))
    {
        return hr;
    }

    if (sound == Sound::CallWaiting || (!isFirst && CanPlayNow()))
    {
        hr = Play();
        if (SUCCEEDED(hr))
        {
            NotifyRinging();
        }
    }
    else
    {
        hr = StartDelayTimer();
    }
    if (FAILED(hr))
    {
        m_incoming->RemoveListener(this);
        return hr;
    }
    return S_OK;
}

void IncomingCallRingtoneManager::ForgetIncomingCall()
{
    if (m_incoming != nullptr)
    {
        m_incoming->RemoveListener(this);
    }
    m_areListenersTold = FALSE;
    m_state = State::Idle;
    m_sound = Sound::None;
    StopTimer(m_delayTimer);
    StopTimer(m_waitTimer);
}

IFACEMETHODIMP IncomingCallRingtoneManager::OnCallInfoChanged(ICallInfoItem *item, CallInfoChange change)
{
    ComPtr<IncomingCallRingtoneManager> self = this;
    ComPtr<ICallInfoItem> call = item;
    PostCall(m_dispatcher.Get(), [self, call, change] { self->HandleCallChange(call.Get(), change); });
    return S_OK;
}

HRESULT IncomingCallRingtoneManager::HandleCallChange(ICallInfoItem *item, CallInfoChange change)
{
    ScopedLock lock(m_lock);
    if (m_incoming.Get() == item && item != nullptr && item->GetState() == CallStateIncoming && ConcernsSound(change))
    {
        HRESULT hr = Refresh();
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

//
// Something about the call is known now that may change the sound
//
HRESULT IncomingCallRingtoneManager::Refresh()
{
    ScopedLock lock(m_lock);
    Text ringtone;
    Sound sound;
    HRESULT hr = GetSound(m_incoming.Get(), &sound, &ringtone);
    if (FAILED(hr))
    {
        return hr;
    }
    DWORD ringSwitch;
    hr = m_shellSettings.RingSwitch.Get(&ringSwitch);
    if (FAILED(hr))
    {
        return hr;
    }

    bool isLookupOver = m_state == State::LookingUp && CanPlayNow();
    bool isOwnRingtoneFound = m_state == State::Playing && sound != m_sound && sound == Sound::OfCaller &&
                              ringSwitch != 0;
    bool isNoSecondCallAnyMore = m_sound == Sound::CallWaiting && sound != Sound::CallWaiting;
    if (isLookupOver || isOwnRingtoneFound || isNoSecondCallAnyMore)
    {
        Play();
    }
    if (IsRinging())
    {
        hr = NotifyRinging();
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

HRESULT IncomingCallRingtoneManager::StartDelayTimer()
{
    ScopedLock lock(m_lock);
    Expect(m_delayTimer == nullptr);
    DWORD milliseconds;
    HRESULT hr = m_shellSettings.RingDelay.Get(&milliseconds);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = CreateTimer(milliseconds, m_delayTimer);
    if (FAILED(hr))
    {
        return hr;
    }
    m_delayTimer->Start();
    return S_OK;
}

HRESULT IncomingCallRingtoneManager::StartWaitTimer()
{
    ScopedLock lock(m_lock);
    Expect(m_waitTimer == nullptr);
    DWORD milliseconds;
    HRESULT hr = m_shellSettings.RingWait.Get(&milliseconds);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = CreateTimer(milliseconds, m_waitTimer);
    if (FAILED(hr))
    {
        return hr;
    }
    m_waitTimer->Start();
    return S_OK;
}

HRESULT IncomingCallRingtoneManager::CreateTimer(DWORD milliseconds, ComPtr<IOneShotTimer> &timer)
{
    ScopedLock lock(m_lock);
    HRESULT hr = OneShotTimer_CreateInstance(milliseconds, this, 0, timer.GetAddressOf());
    return FAILED(hr) ? hr : S_OK;
}

void IncomingCallRingtoneManager::StopTimer(ComPtr<IOneShotTimer> &timer)
{
    ScopedLock lock(m_lock);
    if (timer != nullptr)
    {
        timer->Stop();
        timer.Reset();
    }
}

IFACEMETHODIMP IncomingCallRingtoneManager::OnTimer(IOneShotTimer *timer)
{
    ComPtr<IncomingCallRingtoneManager> self = this;
    ComPtr<IOneShotTimer> expired = timer;
    PostCall(m_dispatcher.Get(), [self, expired] { self->HandleTimer(expired.Get()); });
    return S_OK;
}

//
// A timer that was stopped meanwhile is not one of the two any more
//
void IncomingCallRingtoneManager::HandleTimer(IOneShotTimer *timer)
{
    ScopedLock lock(m_lock);
    if (timer == m_delayTimer.Get())
    {
        OnDelayOver();
    }
    else if (timer == m_waitTimer.Get())
    {
        OnWaitOver();
    }
}

void IncomingCallRingtoneManager::OnDelayOver()
{
    ScopedLock lock(m_lock);
    StopTimer(m_delayTimer);
    m_state = State::LookingUp;
    if (CanPlayNow())
    {
        Play();
    }
    else
    {
        StartWaitTimer();
    }
    if (IsRinging())
    {
        NotifyRinging();
    }
}

void IncomingCallRingtoneManager::OnWaitOver()
{
    ScopedLock lock(m_lock);
    StopTimer(m_waitTimer);
    Expect(!IsRinging());
    Play();
    NotifyRinging();
}
