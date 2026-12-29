/*++

Module Name:

    CallProgressPresenterKeypad.cpp

Abstract:

    The window of a call in progress: the keypad and the tones

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include "CallProgressPresenterObject.h"

//
// Sent with each tone. The original has no names for them.
//
static const UINT StartOption = 1;
static const UINT ToneLength = 1;

IFACEMETHODIMP CallProgressPresenter::GetAccumulatorText(HSTRING *text)
{
    ScopedLock lock(m_lock);
    HRESULT hr = m_accumulator.CopyTo(text);
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsAccumulatorVisible()
{
    return IsKeypadVisible();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsPasteButtonVisible()
{
    ScopedLock lock(m_lock);
    return !m_call->IsEmergencyCall() && m_canPaste;
}

IFACEMETHODIMP CallProgressPresenter::SetCanPaste(BOOL canPaste)
{
    ScopedLock lock(m_lock);
    BOOL wasVisible = IsPasteButtonVisible();
    m_canPaste = canPaste;
    if (wasVisible != IsPasteButtonVisible())
    {
        Notify(CallProgressProperty::PasteButtonVisible);
    }
    return S_OK;
}

//
// A held call keeps the keypad for a moment, so that a short hold does not close it
//
IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsKeypadToggleButtonEnabled()
{
    ScopedLock lock(m_lock);
    return m_call->GetState() != CallStateEnded && (!IsHeld() || m_isKeypadKept);
}

BOOL CallProgressPresenter::CanShowButtons()
{
    return !IsVideoCall() && IsEndCallButtonEnabled() && !m_videoQuestion->IsShown();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsKeypadVisible()
{
    ScopedLock lock(m_lock);
    return !m_isKeypadClosed && CanShowButtons();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsButtonGridVisible()
{
    ScopedLock lock(m_lock);
    return m_isKeypadClosed == TRUE && CanShowButtons();
}

IFACEMETHODIMP CallProgressPresenter::ToggleKeypad()
{
    ScopedLock lock(m_lock);
    HRESULT hr = SetKeypadClosed(m_isKeypadClosed != TRUE);
    return FAILED(hr) ? hr : S_OK;
}

HRESULT CallProgressPresenter::SetKeypadClosed(BOOL closed)
{
    ScopedLock lock(m_lock);
    BOOL wasClosed = m_isKeypadClosed;
    m_isKeypadClosed = closed;
    SetKeypadAudio(!closed && m_isVisible && m_isScreenOn);
    if (closed == wasClosed)
    {
        return S_OK;
    }

    if (!closed)
    {
        m_accumulator.Clear();
        Notify(CallProgressProperty::AccumulatorText);
    }
    Notify(CallProgressProperty::AccumulatorVisible);
    NotifyKeypad();
    HRESULT hr = WriteProgressState();
    return FAILED(hr) ? hr : S_OK;
}

//
// While the keypad is open the audio hardware is in a mode for its tones
//
HRESULT CallProgressPresenter::SetKeypadAudio(BOOL on)
{
    ScopedLock lock(m_lock);
    HRESULT hr = on ? m_audioHardware->StartKeypadMode() : m_audioHardware->StopKeypadMode();
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP CallProgressPresenter::SendTone(WCHAR tone)
{
    ScopedLock lock(m_lock);
    HRESULT hr = SendOneTone(tone);
    return FAILED(hr) ? hr : AppendTone(tone);
}

//
// Some providers want the tone for as long as the key is down
//
IFACEMETHODIMP CallProgressPresenter::OnKeypadKey(WCHAR tone, BOOL isDown)
{
    ScopedLock lock(m_lock);
    DWORD isContinuous = TRUE;
    GetNumberSetting(m_settings->ContinuousDTMFEnabled, &isContinuous);

    HRESULT hr;
    if (isContinuous)
    {
        if (!isDown)
        {
            hr = StopTone(tone);
            return FAILED(hr) ? hr : S_OK;
        }
        hr = StartTone(tone);
        if (SUCCEEDED(hr))
        {
            //
            // BUG in the original: nothing sets it back when the key goes up
            //
            m_isToneKeyDown = isContinuous;
        }
    }
    else
    {
        if (!isDown)
        {
            return S_OK;
        }
        hr = SendOneTone(tone);
    }
    return FAILED(hr) ? hr : AppendTone(tone);
}

IFACEMETHODIMP CallProgressPresenter::PasteTones(PCWSTR tones)
{
    ScopedLock lock(m_lock);
    HRESULT hr = m_call->SendDtmf(tones, ToneLength);
    if (FAILED(hr))
    {
        return hr;
    }
    if (tones != nullptr && !m_accumulator.Append(tones))
    {
        return E_OUTOFMEMORY;
    }
    Notify(CallProgressProperty::AccumulatorText);
    return S_OK;
}

HRESULT CallProgressPresenter::AppendTone(WCHAR tone)
{
    if (!m_accumulator.Append(&tone, 1))
    {
        return E_OUTOFMEMORY;
    }
    Notify(CallProgressProperty::AccumulatorText);
    return S_OK;
}

HRESULT CallProgressPresenter::StartTone(WCHAR tone)
{
    ScopedLock lock(m_lock);
    Expect(m_heldTone == L'\0');
    HRESULT hr = m_call->StartDtmf(tone, StartOption);
    return FAILED(hr) ? hr : S_OK;
}

HRESULT CallProgressPresenter::StopTone(WCHAR tone)
{
    ScopedLock lock(m_lock);
    HRESULT hr = m_isToneKeyDown ? m_call->StopDtmf(tone) : S_OK;
    m_heldTone = L'\0';
    return FAILED(hr) ? hr : S_OK;
}

HRESULT CallProgressPresenter::SendOneTone(WCHAR tone)
{
    ScopedLock lock(m_lock);
    Expect(m_heldTone == L'\0');
    const WCHAR tones[] = { tone, L'\0' };
    HRESULT hr = m_call->SendDtmf(tones, ToneLength);
    return FAILED(hr) ? hr : S_OK;
}
