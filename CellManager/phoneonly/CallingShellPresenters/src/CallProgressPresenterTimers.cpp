/*++

Module Name:

    CallProgressPresenterTimers.cpp

Abstract:

    The window of a call in progress: its timers. They all come in on threads of their own and are
    worked off on the thread of the window.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include "CallProgressPresenterObject.h"

using namespace Microsoft::WRL;

namespace
{
const DWORD DroppedDismissTime = 10000;
const DWORD BriefDismissTime = 1000;
const DWORD RequestedDismissTime = 750;
const DWORD DismissTime = 5000;
const DWORD KeypadTime = 800;
const DWORD SpeakerTime = 1000;
const DWORD ToneTime = 10000;
const DWORD DurationPeriod = 1000;
const LONGLONG DurationDueTime = -10000000;     // in a second
}

HRESULT CallProgressPresenter::StartTimer(Timer *timer, DWORD milliseconds)
{
    HRESULT hr = OneShotTimer_CreateInstance(milliseconds, static_cast<IOneShotTimerEvents *>(this), 0,
                                             timer->ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        return hr;
    }
    (*timer)->Start();
    return S_OK;
}

void CallProgressPresenter::StopTimer(Timer *timer)
{
    if (*timer != nullptr)
    {
        (*timer)->Stop();
        timer->Reset();
    }
}

IFACEMETHODIMP CallProgressPresenter::OnTimer(IOneShotTimer *timer)
{
    PostCall(m_dispatcher.Get(), [self = ComPtr<CallProgressPresenter>(this), expired = Timer(timer)]
    {
        self->HandleTimer(expired.Get());
    });
    return S_OK;
}

//
// A timer that was stopped or started again in the meantime is not one of these any more
//
void CallProgressPresenter::HandleTimer(IOneShotTimer *timer)
{
    ScopedLock lock(m_lock);
    if (timer == m_dismissTimer.Get())
    {
        OnDismissTimer();
    }
    else if (timer == m_keypadTimer.Get())
    {
        StopKeypadTimer();
    }
    else if (timer == m_speakerTimer.Get())
    {
        StopSpeakerTimer();
    }
    else if (timer == m_videoButtonsTimer.Get())
    {
        OnVideoButtonsTimer();
    }
    else if (timer == m_transitionTimer.Get())
    {
        OnTransitionTimer();
    }
    else if (timer == m_toneTimer.Get())
    {
        OnToneTimer();
    }
    else if (timer == m_lowQualityTimer.Get())
    {
        OnLowQualityTimer();
    }
    else if (timer == m_transitionTextTimer.Get())
    {
        OnTransitionTextTimer();
    }
}

//
// How long the window stays when the call has ended
//
HRESULT CallProgressPresenter::StartDismissTimer()
{
    ScopedLock lock(m_lock);
    Expect(!IsNotEnded());
    StopDismissTimer();

    DWORD time;
    if (m_call->GetEndReason() == CallProgressReasonDropped)
    {
        time = DroppedDismissTime;
    }
    else if (m_call->GetEndReason() == CallProgressReasonBrief)
    {
        time = BriefDismissTime;
    }
    else
    {
        time = m_call->IsEndRequested() ? RequestedDismissTime : DismissTime;
    }
    return StartTimer(&m_dismissTimer, time);
}

void CallProgressPresenter::StopDismissTimer()
{
    ScopedLock lock(m_lock);
    StopTimer(&m_dismissTimer);
}

void CallProgressPresenter::OnDismissTimer()
{
    ScopedLock lock(m_lock);
    StopDismissTimer();
    if (!IsNotEnded())
    {
        Hide();
    }
}

//
// How long a held call keeps the keypad
//
HRESULT CallProgressPresenter::StartKeypadTimer()
{
    ScopedLock lock(m_lock);
    StopTimer(&m_keypadTimer);
    HRESULT hr = OneShotTimer_CreateInstance(KeypadTime, static_cast<IOneShotTimerEvents *>(this), 0,
                                             m_keypadTimer.ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        return hr;
    }
    m_isKeypadKept = TRUE;
    m_keypadTimer->Start();
    return S_OK;
}

//
// Also when the time is over
//
void CallProgressPresenter::StopKeypadTimer()
{
    ScopedLock lock(m_lock);
    StopTimer(&m_keypadTimer);

    BOOL wasEnabled = IsKeypadToggleButtonEnabled();
    m_isKeypadKept = FALSE;
    BOOL isEnabled = IsKeypadToggleButtonEnabled();
    if (!isEnabled)
    {
        SetKeypadClosed(TRUE);
    }
    if (wasEnabled != isEnabled)
    {
        Notify(CallProgressProperty::KeypadToggleButtonEnabled);
    }
}

HRESULT CallProgressPresenter::UpdateKeypadTimer()
{
    ScopedLock lock(m_lock);
    if (IsHeld())
    {
        return StartKeypadTimer();
    }
    StopKeypadTimer();
    return S_OK;
}

//
// How long the speaker button of a new call stays off
//
HRESULT CallProgressPresenter::StartSpeakerTimer()
{
    ScopedLock lock(m_lock);
    StopTimer(&m_speakerTimer);
    HRESULT hr = StartTimer(&m_speakerTimer, SpeakerTime);
    if (FAILED(hr))
    {
        return hr;
    }
    m_isSpeakerBlocked = TRUE;
    Notify(CallProgressProperty::SpeakerButtonSelected);
    return S_OK;
}

//
// Also when the time is over
//
void CallProgressPresenter::StopSpeakerTimer()
{
    ScopedLock lock(m_lock);
    StopTimer(&m_speakerTimer);
    m_isSpeakerBlocked = FALSE;
    Notify(CallProgressProperty::SpeakerButtonSelected);
}

//
// How long the buttons over the picture stay
//
HRESULT CallProgressPresenter::StartVideoButtonsTimer()
{
    ScopedLock lock(m_lock);
    StopTimer(&m_videoButtonsTimer);
    DWORD time = 0;
    HRESULT hr = m_settings->VideoCallingDismissButtonsTimerMilliseconds.Get(&time);
    return FAILED(hr) ? hr : StartTimer(&m_videoButtonsTimer, time);
}

void CallProgressPresenter::StopVideoButtonsTimer()
{
    ScopedLock lock(m_lock);
    StopTimer(&m_videoButtonsTimer);
}

void CallProgressPresenter::OnVideoButtonsTimer()
{
    ScopedLock lock(m_lock);
    StopVideoButtonsTimer();
    m_areVideoButtonsShown = FALSE;
    m_areVideoButtonsPinned = FALSE;
    NotifyVideoButtons();
}

//
// The time between the sounds of a request for video
//
HRESULT CallProgressPresenter::StartToneTimer()
{
    ScopedLock lock(m_lock);
    StopToneTimer();
    return StartTimer(&m_toneTimer, ToneTime);
}

void CallProgressPresenter::StopToneTimer()
{
    ScopedLock lock(m_lock);
    StopTimer(&m_toneTimer);
}

void CallProgressPresenter::StopTones()
{
    ScopedLock lock(m_lock);
    m_tonesLeft = 0;
    StopToneTimer();
}

void CallProgressPresenter::OnToneTimer()
{
    ScopedLock lock(m_lock);
    StopToneTimer();
    if (m_tonesLeft > 0)
    {
        m_tonesLeft--;
        PlayTransitionTone();
    }
}

//
// The time to answer a request for video. After it the answer is no.
//
HRESULT CallProgressPresenter::StartTransitionTimer()
{
    ScopedLock lock(m_lock);
    StopTransitionTimer();
    return StartTimer(&m_transitionTimer, m_transitionTimeout);
}

void CallProgressPresenter::StopTransitionTimer()
{
    ScopedLock lock(m_lock);
    StopTimer(&m_transitionTimer);
}

void CallProgressPresenter::OnTransitionTimer()
{
    ScopedLock lock(m_lock);
    StopTransitionTimer();
    StopTones();
    GetQuestionView()->Dismiss();
}

//
// Half of the time for the hint, the other half until the picture is dropped
//
HRESULT CallProgressPresenter::StartLowQualityTimer()
{
    ScopedLock lock(m_lock);
    if (m_lowQualityTimeout == 0)
    {
        return S_OK;
    }
    StopTimer(&m_lowQualityTimer);
    return StartTimer(&m_lowQualityTimer, m_lowQualityTimeout / 2);
}

void CallProgressPresenter::StopLowQualityTimer()
{
    ScopedLock lock(m_lock);
    StopTimer(&m_lowQualityTimer);
}

HRESULT CallProgressPresenter::StartTransitionTextTimer(DWORD milliseconds)
{
    ScopedLock lock(m_lock);
    StopTransitionTextTimer();
    return StartTimer(&m_transitionTextTimer, milliseconds);
}

void CallProgressPresenter::StopTransitionTextTimer()
{
    ScopedLock lock(m_lock);
    StopTimer(&m_transitionTextTimer);
}

HRESULT CallProgressPresenter::OnTransitionTextTimer()
{
    ScopedLock lock(m_lock);
    StopTimer(&m_transitionTextTimer);
    HRESULT hr = UpdateTransitionText();
    return FAILED(hr) ? hr : S_OK;
}

//
// The duration on the screen runs only while somebody can see it
//
HRESULT CallProgressPresenter::UpdateDurationTimer()
{
    ScopedLock lock(m_lock);
    if (!m_isVisible || !m_isScreenOn || m_call->GetState() == CallStateEnded)
    {
        StopDurationTimer();
        return S_OK;
    }
    HRESULT hr = StartDurationTimer();
    if (FAILED(hr))
    {
        return hr;
    }
    Notify(CallProgressProperty::CallDuration);
    return S_OK;
}

//
// The timer holds a reference until it is stopped
//
HRESULT CallProgressPresenter::StartDurationTimer()
{
    ScopedLock lock(m_lock);
    FailFastUnless(m_isScreenOn);
    FailFastUnless(m_isVisible);
    if (m_durationTimer == nullptr)
    {
        m_durationTimer = CreateThreadpoolTimer(OnDurationTimer, this, nullptr);
        if (m_durationTimer == nullptr)
        {
            return HRESULT_FROM_WIN32(GetLastError());
        }
        AddRef();
    }

    LARGE_INTEGER due;
    due.QuadPart = DurationDueTime;
    FILETIME dueTime = { due.LowPart, static_cast<DWORD>(due.HighPart) };
    SetThreadpoolTimer(m_durationTimer, &dueTime, DurationPeriod, 0);
    return S_OK;
}

void CallProgressPresenter::StopDurationTimer()
{
    ScopedLock lock(m_lock);
    if (m_durationTimer != nullptr)
    {
        SetThreadpoolTimer(m_durationTimer, nullptr, 0, 0);
        WaitForThreadpoolTimerCallbacks(m_durationTimer, TRUE);
        CloseThreadpoolTimer(m_durationTimer);
        m_durationTimer = nullptr;
        Release();
    }
}

void CALLBACK CallProgressPresenter::OnDurationTimer(PTP_CALLBACK_INSTANCE, void *context, PTP_TIMER)
{
    CallProgressPresenter *presenter = static_cast<CallProgressPresenter *>(context);
    if (presenter != nullptr)
    {
        PostCall(presenter->m_dispatcher.Get(), [self = ComPtr<CallProgressPresenter>(presenter)]
        {
            self->Notify(CallProgressProperty::CallDuration);
        });
    }
}
