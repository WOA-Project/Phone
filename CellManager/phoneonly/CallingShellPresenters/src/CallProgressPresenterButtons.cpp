/*++

Module Name:

    CallProgressPresenterButtons.cpp

Abstract:

    The window of a call in progress: which buttons there are and what they do. The keypad, the
    conference, video and real-time text have files of their own.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <new>
#include "CallProgressPresenterObject.h"
#include "Dialer.h"
#include "Platform.h"

using namespace Microsoft::WRL;

namespace
{
const WCHAR PhoneApplication[] = L"Microsoft.CommsPhone_8wekyb3d8bbwe!App";
const int DialerPivot = 0;
}

BOOL CallProgressPresenter::IsNotEnded()
{
    return m_call->GetState() != CallStateEnded;
}

BOOL CallProgressPresenter::IsActive()
{
    return m_call->GetState() == CallStateActive;
}

BOOL CallProgressPresenter::IsHeld()
{
    return m_call->GetState() == CallStateHeld;
}

BOOL CallProgressPresenter::IsHeldOrHoldSelected()
{
    return IsHeld() || IsHoldButtonSelected();
}

//
// What is in the place of the hold button
//
CallProgressPresenter::HoldPlace CallProgressPresenter::GetHoldPlace()
{
    ScopedLock lock(m_lock);
    if (m_call->CanConference())
    {
        return HoldPlace::Conference;
    }
    if (m_call->IsConference() && IsDropFromConferenceButtonEnabled() && IsVideoCall())
    {
        return HoldPlace::DropFromConference;
    }
    if (m_call->CanResume() || (!m_call->CanFlash() && m_call->SupportsHold()))
    {
        return HoldPlace::Hold;
    }
    return HoldPlace::Flash;
}

//
// What is in the place of the video button
//
CallProgressPresenter::VideoPlace CallProgressPresenter::GetVideoPlace()
{
    ScopedLock lock(m_lock);
    if (IsRealTimeTextCall())
    {
        return VideoPlace::RealTimeTextChat;
    }
    if (m_call->IsDtmfWaitPending())
    {
        return VideoPlace::Send;
    }
    if (m_call->IsConference() && IsPrivateButtonEnabled())
    {
        return VideoPlace::Private;
    }
    if (m_call->IsConference() && IsDropFromConferenceButtonEnabled() && !IsVideoCall())
    {
        return VideoPlace::DropFromConference;
    }
    return IsAddVideoPossible() ? VideoPlace::AddVideo : VideoPlace::Video;
}

BOOL CallProgressPresenter::IsAddVideoPossible()
{
    ScopedLock lock(m_lock);
    if (!m_isVideoSupported)
    {
        return FALSE;
    }
    return m_call->GetState() == CallStateDialing || m_call->GetValue3800() != 0;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsCallInformationInvokeEnabled()
{
    ScopedLock lock(m_lock);
    if (m_call->IsNetworkConference())
    {
        return FALSE;
    }
    if (!m_call->IsConference())
    {
        Text number;
        m_call->GetNumber(&number);
        if (number.IsEmpty())
        {
            return FALSE;
        }
    }
    return !m_call->IsEmergencyCall() && m_isShellReady;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsAssistedDialingLinkVisible()
{
    ScopedLock lock(m_lock);
    return m_call->HasFlagBit7();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsEndCallButtonEnabled()
{
    ScopedLock lock(m_lock);
    return m_call->CanEnd();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsSpeakerButtonVisible()
{
    return TRUE;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsSpeakerButtonEnabled()
{
    ScopedLock lock(m_lock);
    return m_call->CanEnd() && (m_call->CanTurnSpeakerOn() || m_call->CanTurnSpeakerOff());
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsSpeakerButtonSelected()
{
    ScopedLock lock(m_lock);
    return !m_isSpeakerBlocked && m_isSpeakerOn && m_call->CanEnd();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsMuteButtonVisible()
{
    return TRUE;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsMuteButtonEnabled()
{
    ScopedLock lock(m_lock);
    return m_call->CanMute() || m_call->CanUnmute();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsMuteButtonSelected()
{
    ScopedLock lock(m_lock);
    return m_isMuted;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsHoldButtonVisible()
{
    ScopedLock lock(m_lock);
    return GetHoldPlace() == HoldPlace::Hold;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsHoldButtonEnabled()
{
    ScopedLock lock(m_lock);
    return (m_call->CanHold() || m_call->CanResume()) && !m_call->IsUpgradePreparing() && !m_call->IsVideoRequested();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsHoldButtonSelected()
{
    ScopedLock lock(m_lock);
    return m_isHoldSelected;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsConferenceButtonVisible()
{
    ScopedLock lock(m_lock);
    return GetHoldPlace() == HoldPlace::Conference;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsConferenceButtonEnabled()
{
    return TRUE;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsFlashButtonVisible()
{
    ScopedLock lock(m_lock);
    return GetHoldPlace() == HoldPlace::Flash;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsFlashButtonEnabled()
{
    ScopedLock lock(m_lock);
    return m_call->CanFlash() && m_isShellReady;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsBluetoothButtonVisible()
{
    return TRUE;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsBluetoothButtonEnabled()
{
    ScopedLock lock(m_lock);
    return m_call->CanTurnBluetoothOn() || m_call->CanTurnBluetoothOff();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsBluetoothButtonSelected()
{
    ScopedLock lock(m_lock);
    return m_isBluetoothOn;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsAddCallButtonVisible()
{
    return TRUE;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsAddCallButtonEnabled()
{
    ScopedLock lock(m_lock);
    return m_isShellReady && m_call->CanDial() && !m_call->IsUpgradePreparing();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsPrivateButtonVisible()
{
    ScopedLock lock(m_lock);
    return GetVideoPlace() == VideoPlace::Private;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsPrivateButtonEnabled()
{
    ScopedLock lock(m_lock);
    return m_call->CanTalkPrivately();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsDropFromConferenceButtonVisible()
{
    ScopedLock lock(m_lock);
    return GetHoldPlace() == HoldPlace::DropFromConference || GetVideoPlace() == VideoPlace::DropFromConference;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsDropFromConferenceButtonEnabled()
{
    ScopedLock lock(m_lock);
    return m_call->CanDropFromConference();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsSendButtonVisible()
{
    ScopedLock lock(m_lock);
    return GetVideoPlace() == VideoPlace::Send;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsSendButtonEnabled()
{
    return TRUE;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsWaitCursorVisible()
{
    ScopedLock lock(m_lock);
    return m_call->IsUpgradePreparing();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsCallDimmed()
{
    ScopedLock lock(m_lock);
    return IsWaitCursorVisible() || (IsVideoCall() && IsHeld());
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsOutgoingCall()
{
    ScopedLock lock(m_lock);
    return m_call->IsOutgoing();
}

//
// The original never shows this button. Recording has another way in.
//
IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsRecordButtonVisible()
{
    return FALSE;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsRecordButtonEnabled()
{
    ScopedLock lock(m_lock);
    return m_call->CanStartRecording() || m_call->CanPauseRecording();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsRecordButtonSelected()
{
    ScopedLock lock(m_lock);
    return m_call->CanPauseRecording();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsExplicitCallTransferButtonVisible()
{
    ScopedLock lock(m_lock);
    DWORD isEnabled = FALSE;
    if (m_simSettings != nullptr)
    {
        m_simSettings->ExplicitCallTransferEnabled.Get(&isEnabled);
    }
    return isEnabled;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsExplicitCallTransferButtonEnabled()
{
    ScopedLock lock(m_lock);
    return m_call->CanTransfer();
}

IFACEMETHODIMP CallProgressPresenter::EndCall()
{
    ScopedLock lock(m_lock);
    HSTRING before = nullptr;
    GetCallStateDescription(&before);
    HRESULT hr = m_call->End();
    if (SUCCEEDED(hr))
    {
        HSTRING after = nullptr;
        GetCallStateDescription(&after);
        INT32 order = 0;
        WindowsCompareStringOrdinal(before, after, &order);
        if (order != 0)
        {
            Notify(CallProgressProperty::CallStateDescription);
        }
        WindowsDeleteString(after);
        hr = S_OK;
    }
    WindowsDeleteString(before);
    return hr;
}

IFACEMETHODIMP CallProgressPresenter::ToggleSpeaker()
{
    ScopedLock lock(m_lock);
    BOOL wasOn = IsSpeakerButtonSelected();
    HRESULT hr = PhoneSetSpeaker(!wasOn);
    if (FAILED(hr))
    {
        return hr;
    }
    StopSpeakerTimer();
    if (IsVideoCall() && wasOn)
    {
        TurnBluetoothOn();
    }
    UpdateVideoButtons(VideoButtonAction::Refresh);
    return S_OK;
}

IFACEMETHODIMP CallProgressPresenter::ToggleMute()
{
    ScopedLock lock(m_lock);
    HRESULT hr = PhoneSetMute(!IsMuteButtonSelected());
    if (FAILED(hr))
    {
        return hr;
    }
    UpdateVideoButtons(VideoButtonAction::Refresh);
    return S_OK;
}

IFACEMETHODIMP CallProgressPresenter::ToggleHold()
{
    ScopedLock lock(m_lock);
    HRESULT hr = m_call->SetHold(!IsHoldButtonSelected());
    if (FAILED(hr))
    {
        return hr;
    }
    UpdateVideoButtons(VideoButtonAction::Refresh);
    return S_OK;
}

IFACEMETHODIMP CallProgressPresenter::StartConference()
{
    ScopedLock lock(m_lock);
    HRESULT hr = m_call->Conference();
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP CallProgressPresenter::Flash()
{
    ScopedLock lock(m_lock);
    HRESULT hr = m_call->Flash();
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP CallProgressPresenter::ToggleBluetooth()
{
    ScopedLock lock(m_lock);
    HRESULT hr = PhoneEnableBluetoothHandsFree(!IsBluetoothButtonSelected());
    return FAILED(hr) ? hr : S_OK;
}

HRESULT CallProgressPresenter::TurnBluetoothOn()
{
    ScopedLock lock(m_lock);
    if (!m_call->CanTurnBluetoothOn())
    {
        return S_OK;
    }
    HRESULT hr = PhoneEnableBluetoothHandsFree(TRUE);
    return FAILED(hr) ? hr : S_OK;
}

//
// Opens the dialer of the phone app for the line of this call
//
IFACEMETHODIMP CallProgressPresenter::AddCall()
{
    ScopedLock lock(m_lock);
    if (!m_isShellReady)
    {
        return S_OK;
    }
    Text arguments;
    HRESULT hr = GetAddCallArguments(m_call->GetLine(), &arguments);
    if (FAILED(hr))
    {
        return hr;
    }
    const bool desktop = IsDesktopHost();
    hr = Calling::OpenDialer(desktop, PhoneApplication, arguments.Get(), LaunchUri, LaunchApplication);
    if (desktop && FAILED(hr))
    {
        return hr;
    }
    hr = Hide();
    return FAILED(hr) ? hr : S_OK;
}

HRESULT CallProgressPresenter::GetAddCallArguments(const GUID &line, Text *arguments)
{
    PWSTR lineText = nullptr;
    HRESULT hr = PhoneLineIdToUrlEscapedString(&line, &lineText);
    if (SUCCEEDED(hr))
    {
        hr = line == GUID_NULL ? arguments->Format(L"?InitialPivotId=%d", DialerPivot)
                               : arguments->Format(L"?LineId=%s&InitialPivotId=%d", lineText, DialerPivot);
    }
    LocalFree(lineText);
    return hr;
}

IFACEMETHODIMP CallProgressPresenter::SendWaitingTones()
{
    ScopedLock lock(m_lock);
    HRESULT hr = m_call->SendPendingDtmf();
    return FAILED(hr) ? hr : S_OK;
}

//
// Without the lock, as in the original
//
HRESULT CallProgressPresenter::ReadUpgradeLine()
{
    GUID line = {};
    HRESULT hr = PhoneGetPreferredCallUpgradeLine(&line);
    if (FAILED(hr))
    {
        return hr;
    }

    Text name;
    if (line != GUID_NULL)
    {
        PhoneLineInfo info = {};
        hr = PhoneGetProviderLineInfo(&line, &info);
        if (FAILED(hr))
        {
            return hr;
        }
        if (!name.Assign(info.Text1480))
        {
            return E_OUTOFMEMORY;
        }
    }
    if (!IsEqual(m_upgradeLineName, name))
    {
        if (!m_upgradeLineName.Assign(name))
        {
            return E_OUTOFMEMORY;
        }
        Notify(CallProgressProperty::VideoButtonText);
    }
    return S_OK;
}

//
// done: the list of a conference is on the screen. Another call opens the page of the contact.
//
IFACEMETHODIMP CallProgressPresenter::ShowCallInformation(BOOL *done)
{
    ScopedLock lock(m_lock);
    *done = FALSE;
    if (!m_isShellReady || m_isCallInformationBlocked)
    {
        return S_OK;
    }
    if (m_call->IsConference())
    {
        HRESULT hr = ShowListModel();
        if (FAILED(hr))
        {
            return hr;
        }
        *done = TRUE;
        return S_OK;
    }

    PhoneContactId contact = {};
    HRESULT hr = m_call->GetContactId(&contact);
    if (FAILED(hr))
    {
        return hr;
    }
    Text number;
    hr = m_call->GetNumber(&number);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = ShowContact(contact, number.Get(), m_call->GetLine());
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP CallProgressPresenter::OpenPhoneSettings()
{
    ScopedLock lock(m_lock);
    if (!m_isShellReady)
    {
        return S_OK;
    }
    return Calling::OpenSettings(IsDesktopHost(), LaunchUri, [this]() { return Hide(); });
}

IFACEMETHODIMP CallProgressPresenter::OpenAssistedDialingLink()
{
    ScopedLock lock(m_lock);
    if (!m_isShellReady)
    {
        return S_OK;
    }
    Text link;
    HRESULT hr = m_call->GetText4100(&link);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = LaunchUri(link.Get());
    if (FAILED(hr))
    {
        return hr;
    }
    hr = Hide();
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP CallProgressPresenter::ToggleRecording()
{
    ScopedLock lock(m_lock);

    //
    // The original reads whether the user still wants the warning and then does not look at it
    //
    {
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
        DWORD isWarningDisabled = FALSE;
        settings->DisableCallRecordingWarning.Get(&isWarningDisabled);
    }

    HRESULT hr = E_UNEXPECTED;
    if (m_call->CanStartRecording())
    {
        hr = StartRecording(FALSE);
    }
    else if (m_call->CanPauseRecording())
    {
        hr = m_call->PauseRecording();
    }
    return FAILED(hr) ? hr : S_OK;
}

HRESULT CallProgressPresenter::StartRecording(DWORD hideWarning)
{
    ScopedLock lock(m_lock);
    if (hideWarning)
    {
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
        settings->DisableCallRecordingWarning.Set(hideWarning);
    }
    HRESULT hr = m_call->StartRecording();
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP CallProgressPresenter::TransferCall()
{
    ScopedLock lock(m_lock);
    HRESULT hr = m_call->Transfer();
    return FAILED(hr) ? hr : S_OK;
}
