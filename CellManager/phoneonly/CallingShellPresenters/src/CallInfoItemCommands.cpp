/*++

Module Name:

    CallInfoItemCommands.cpp

Abstract:

    What can be done with a call. All of it goes to the phone service, which then changes the call
    record, so the results come back through Update.

Environment:

    User mode, ARM64

--*/

#include "CallInfoItemClass.h"

namespace
{
HRESULT FailureOrOk(HRESULT hr)
{
    return FAILED(hr) ? hr : S_OK;
}

const DWORD AnswerKindBluetooth = 2;
const DWORD RealTimeTextAsCaller = 2;
}

DWORD CallInfoItem::ChooseAnswerKind(DWORD kind) const
{
    bool hasBluetooth = m_actions[PhoneActionBluetoothOff] != 0 || m_actions[PhoneActionBluetoothOn] != 0;
    return kind != 0 && hasBluetooth ? AnswerKindBluetooth : kind;
}

IFACEMETHODIMP CallInfoItem::Answer(BOOL upgradeToRealTimeText, BOOL realTimeText, DWORD kind, BOOL endActiveCall)
{
    PhoneAcceptParameters parameters;
    parameters.Call = GetCallId();
    parameters.Kind = ChooseAnswerKind(kind);
    parameters.RealTimeText = realTimeText != 0;
    parameters.EndActiveCall = endActiveCall;
    HRESULT hr = PhoneAcceptIncomingEx(&parameters);
    if (FAILED(hr))
    {
        return hr;
    }
    return upgradeToRealTimeText ? FailureOrOk(UpgradeToRealTimeText()) : S_OK;
}

IFACEMETHODIMP CallInfoItem::AnswerRealTimeText(DWORD kind, BOOL endActiveCall)
{
    PhoneAcceptParameters parameters;
    parameters.Call = GetCallId();
    parameters.Kind = ChooseAnswerKind(kind);
    parameters.RealTimeText = RealTimeTextAsCaller;
    parameters.EndActiveCall = endActiveCall;
    return FailureOrOk(PhoneAcceptIncomingEx(&parameters));
}

IFACEMETHODIMP CallInfoItem::Reject()
{
    PhoneCallId call = GetCallId();
    return FailureOrOk(PhoneRejectIncoming(&call));
}

IFACEMETHODIMP CallInfoItem::EndActiveAndAnswer(DWORD kind)
{
    PhoneDropAcceptParameters parameters = {};
    parameters.IncomingCall = GetCallId();
    parameters.Kind = kind;
    return FailureOrOk(PhoneDropAcceptEx(&parameters));
}

IFACEMETHODIMP CallInfoItem::End()
{
    {
        ScopedLock lock(m_lock);
        m_endRequested = TRUE;
    }
    PhoneCallId call = GetCallId();
    return FailureOrOk(PhoneEnd(&call));
}

IFACEMETHODIMP CallInfoItem::SetHold(BOOL hold)
{
    PhoneCallId call = GetCallId();
    return FailureOrOk(PhoneSetHold(&call, hold));
}

//
// The service finds the two calls itself
//
IFACEMETHODIMP CallInfoItem::Conference()
{
    PhoneCallId active = 0;
    PhoneCallId held = 0;
    return FailureOrOk(PhoneConference(&active, &held));
}

IFACEMETHODIMP CallInfoItem::Flash()
{
    return FailureOrOk(PhoneFlash(nullptr));
}

IFACEMETHODIMP CallInfoItem::Swap()
{
    PhoneCallId active = 0;
    PhoneCallId held = 0;
    return FailureOrOk(PhoneSwap(&active, &held));
}

IFACEMETHODIMP CallInfoItem::SendPendingDtmf()
{
    {
        ScopedLock lock(m_lock);
        if (!m_dtmfWaitPending)
        {
            return E_FAIL;
        }
    }
    return FailureOrOk(PhoneExecutePendingDtmfWait());
}

IFACEMETHODIMP CallInfoItem::SendRealTimeText(PCWSTR text)
{
    PhoneCallId call = GetCallId();
    HRESULT hr = PhoneSendRealTimeTextData(&call, text);
    if (FAILED(hr))
    {
        return hr;
    }
    Notify(CallChangedLocalText);
    return S_OK;
}

IFACEMETHODIMP CallInfoItem::AcceptRealTimeText()
{
    PhoneCallId call = GetCallId();
    return FailureOrOk(PhoneAcceptUpgradingRealTimeTextCall(&call));
}

IFACEMETHODIMP CallInfoItem::UpgradeToRealTimeText()
{
    PhoneCallId call = GetCallId();
    return FailureOrOk(PhoneUpgradeToRealTimeTextCall(&call));
}

IFACEMETHODIMP CallInfoItem::DowngradeFromRealTimeText()
{
    PhoneCallId call = GetCallId();
    return FailureOrOk(PhoneDowngradeFromRealTimeTextCall(&call));
}

IFACEMETHODIMP CallInfoItem::StartDtmf(WCHAR tone, UINT option)
{
    PhoneCallId call = GetCallId();
    return FailureOrOk(PhoneSendDTMFStart(&call, tone, option));
}

IFACEMETHODIMP CallInfoItem::StopDtmf(WCHAR tone)
{
    PhoneCallId call = GetCallId();
    return FailureOrOk(PhoneSendDTMFStop(&call, tone));
}

IFACEMETHODIMP CallInfoItem::SendDtmf(PCWSTR tones, UINT length)
{
    PhoneCallId call = GetCallId();
    return FailureOrOk(PhoneSendDTMF(&call, reinterpret_cast<UINT_PTR>(tones), length));
}

IFACEMETHODIMP CallInfoItem::SetLocalVideo(BOOL on)
{
    PhoneCallId call = GetCallId();
    return FailureOrOk(PhoneSetLocalVideo(&call, on));
}

IFACEMETHODIMP CallInfoItem::AddVideo()
{
    PhoneCallId call = GetCallId();
    return FailureOrOk(PhoneAddVideo(&call));
}

IFACEMETHODIMP CallInfoItem::DropVideo()
{
    PhoneCallId call = GetCallId();
    return FailureOrOk(PhoneDropVideo(&call));
}

IFACEMETHODIMP CallInfoItem::AcceptVideo()
{
    PhoneCallId call = GetCallId();
    return FailureOrOk(PhoneAcceptVideo(&call));
}

IFACEMETHODIMP CallInfoItem::RejectVideo()
{
    PhoneCallId call = GetCallId();
    return FailureOrOk(PhoneRejectVideo(&call));
}

IFACEMETHODIMP CallInfoItem::SetVideoPaused(BOOL paused)
{
    PhoneCallId call = GetCallId();
    return FailureOrOk(PhoneSetVideoPaused(&call, paused));
}

IFACEMETHODIMP CallInfoItem::StartRecording()
{
    PhoneCallId call = GetCallId();
    return FailureOrOk(PhoneStartRecording(&call));
}

IFACEMETHODIMP CallInfoItem::PauseRecording()
{
    PhoneCallId call = GetCallId();
    return FailureOrOk(PhonePauseRecording(&call));
}

IFACEMETHODIMP CallInfoItem::Transfer()
{
    GUID line = GetLine();
    return FailureOrOk(PhoneExplicitCallTransfer(&line));
}

IFACEMETHODIMP CallInfoItem::RepeatCallerIdLookup()
{
    PhoneCallId call = GetCallId();
    return FailureOrOk(PhoneReinitiateCallerIdLookup(&call));
}

IFACEMETHODIMP CallInfoItem::InitiateUpgrade()
{
    m_upgradeCancelled = FALSE;
    PhoneCallId call = GetCallId();
    return FailureOrOk(PhoneInitiateCallUpgrade(&call));
}

IFACEMETHODIMP CallInfoItem::ConfirmUpgrade()
{
    PhoneCallId call = GetCallId();
    return FailureOrOk(PhoneConfirmNonSeamlessUpgrade(&call));
}

IFACEMETHODIMP CallInfoItem::CancelUpgrade()
{
    m_upgradeCancelled = TRUE;
    PhoneCallId call = GetCallId();
    HRESULT hr = PhoneCancelNonSeamlessUpgrade(&call);
    return FAILED(hr) ? hr : FailureOrOk(Notify(CallChangedUpgradeState));
}
