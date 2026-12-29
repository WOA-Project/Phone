/*++

Module Name:

    ControllerCommands.cpp

Abstract:

    What the shell tells and asks the controller: keys, the lid, the apps in the foreground, and reasons
    to hide the call.

Environment:

    User mode, ARM64

--*/

#include "ControllerObject.h"

using namespace Microsoft::WRL;

namespace
{
//
// Where the sound goes if the headset button answers: the Bluetooth headset
//
const DWORD BluetoothRoute = 2;
}

BOOL Controller::OnBackKey()
{
    ScopedLock lock(m_lock);
    if (IsIncomingCallVisible())
    {
        if (m_textReply->IsShown())
        {
            m_textReply->Hide();
        }
        else if (m_remindMe->IsShown())
        {
            m_remindMe->Hide();
        }
        return TRUE;
    }
    if (m_progress->OnBackKey())
    {
        return TRUE;
    }
    if (m_progress->IsVisible())
    {
        m_progress->Hide();
        return TRUE;
    }
    return FALSE;
}

BOOL Controller::OnStartKey()
{
    ScopedLock lock(m_lock);
    if (IsIncomingCallVisible())
    {
        return TRUE;
    }
    m_textReply->Hide();
    m_progress->Hide();
    return FALSE;
}

//
// The original has one function for these four
//
BOOL Controller::OnSearchKey()
{
    return OnStartKey();
}

BOOL Controller::OnCameraKey()
{
    return OnStartKey();
}

BOOL Controller::OnTaskSwitchKey()
{
    return OnStartKey();
}

BOOL Controller::OnPowerKey()
{
    ScopedLock lock(m_lock);
    if (IsIncomingCallVisible())
    {
        StopRinging();
    }
    m_textReply->Hide();
    m_progress->OnPowerKey();
    return FALSE;
}

BOOL Controller::OnVolumeKey()
{
    ScopedLock lock(m_lock);
    m_progress->OnVolumeKey();
    if (IsIncomingCallVisible() && m_ringtoneManager != nullptr)
    {
        StopRinging();
        return TRUE;
    }
    return FALSE;
}

BOOL Controller::OnHeadsetButton()
{
    ScopedLock lock(m_lock);

    if (IsIncomingCallVisible())
    {
        //
        // A video request alone also counts as visible. Keep the key with
        // the page that received it, even if a callback from the ringtone
        // manager has already replaced that page.
        //
        CallPointer call = m_shownIncoming;
        const auto version = m_pickerVersion;

        if (!Showing(call.Get(), version))
        {
            return TRUE;
        }

        StopRinging();

        if (!Showing(call.Get(), version))
        {
            return TRUE;
        }

        const BOOL answer = call->CanAnswer();
        if (!Showing(call.Get(), version))
        {
            return TRUE;
        }

        if (answer)
        {
            //
            // The original passes the route in the place of endActiveCall
            //
            call->Answer(FALSE, FALSE, 0, BluetoothRoute);
        }
        else if (call->CanAnswerAndEnd() && Showing(call.Get(), version))
        {
            call->EndActiveAndAnswer(BluetoothRoute);
        }

        return TRUE;
    }

    CallPointer current = m_current;
    if (m_callCount != 0 && current != nullptr)
    {
        current->End();
        return TRUE;
    }

    return FALSE;
}

BOOL Controller::OnHeadsetButtonHeld()
{
    ScopedLock lock(m_lock);

    if (IsIncomingCallVisible())
    {
        CallPointer call = m_shownIncoming;
        const auto version = m_pickerVersion;

        if (Showing(call.Get(), version))
        {
            StopRinging();

            if (Showing(call.Get(), version))
            {
                call->Reject();
            }
        }

        return TRUE;
    }

    return FALSE;
}

//
// Closing the device ends the call, unless one can go on talking with a headset
//
HRESULT Controller::OnDeviceClosed()
{
    HRESULT hr = S_OK;
    if (m_callCount != 0)
    {
        if (!IsAudioOnExternalDevice())
        {
            hr = EndAllCalls();
        }
        else if (IsIncomingCallVisible())
        {
            hr = StopRinging();
        }
    }
    else if (IsIncomingCallVisible())
    {
        hr = StopRinging();
    }
    return FAILED(hr) ? hr : S_OK;
}

BOOL Controller::IsAudioOnExternalDevice()
{
    ScopedLock lock(m_lock);
    int wiredHeadset = 0;
    int bluetooth = 0;
    HRESULT wiredResult = PhoneGetWiredHeadsetState(&wiredHeadset);
    HRESULT bluetoothResult = PhoneGetBluetoothHandsFreeState(&bluetooth);
    return (SUCCEEDED(wiredResult) && wiredHeadset != 0) || (SUCCEEDED(bluetoothResult) && bluetooth != 0);
}

HRESULT Controller::EndAllCalls()
{
    ScopedLock lock(m_lock);
    PhoneCallInfo *calls = nullptr;
    UINT count = 0;
    HRESULT hr = PhoneGetState(&calls, &count, nullptr);
    if (SUCCEEDED(hr))
    {
        for (UINT index = 0; index < count; index++)
        {
            if (calls[index].State == CallStateIncoming)
            {
                PhoneRejectIncoming(&calls[index].Id);
            }
            else if (calls[index].State != CallStateEnded)
            {
                PhoneEnd(&calls[index].Id);
            }
        }
        hr = S_OK;
    }
    if (calls != nullptr)
    {
        PhoneFreeCallInfo(calls, count);
    }
    return hr;
}

HRESULT Controller::SetHideReason1(BOOL hide)
{
    ScopedLock lock(m_lock);
    m_hideReasons[0] = hide;
    UpdateHideReasons();
    return S_OK;
}

HRESULT Controller::SetHideReason2(BOOL hide)
{
    ScopedLock lock(m_lock);
    m_hideReasons[1] = hide;
    UpdateHideReasons();
    return S_OK;
}

HRESULT Controller::SetHideReason3(BOOL hide)
{
    ScopedLock lock(m_lock);
    m_hideReasons[2] = hide;
    UpdateHideReasons();
    return S_OK;
}

HRESULT Controller::SetHideReason4(BOOL hide)
{
    ScopedLock lock(m_lock);
    m_hideReasons[3] = hide;
    UpdateHideReasons();
    return S_OK;
}

HRESULT Controller::SetProgressBlocked(BOOL blocked)
{
    ScopedLock lock(m_lock);
    if ((m_isProgressBlocked != FALSE) == (blocked != FALSE))
    {
        return S_OK;
    }
    m_isProgressBlocked = blocked;
    if (blocked && m_callCount != 0 && !m_current->IsBlocked())
    {
        m_mayShowProgress = !m_isProgressBlocked && !m_isProgressHiddenByReason;
        m_textReply->Hide();
        m_remindMe->Hide();
        m_progress->Hide();
    }
    return S_OK;
}

HRESULT Controller::SetCovered1(BOOL covered)
{
    ScopedLock lock(m_lock);
    m_isCovered1 = covered;
    UpdateHideReasons();
    return S_OK;
}

HRESULT Controller::SetCovered2(BOOL covered)
{
    ScopedLock lock(m_lock);
    m_isCovered2 = covered;
    UpdateHideReasons();
    return S_OK;
}

//
// Hides the full window while there is a reason and brings it back after the last one
//
void Controller::UpdateHideReasons()
{
    ScopedLock lock(m_lock);
    bool hasReason = m_hideReasons[0] || m_hideReasons[1] || m_hideReasons[2] || m_hideReasons[3];
    bool hideProgress = false;
    CallPointer callToShow;
    if (hasReason)
    {
        if (m_progress->IsVisible())
        {
            m_isProgressHiddenByReason = TRUE;
            hideProgress = true;
        }
        m_mayShowProgress = FALSE;
    }
    else
    {
        if (m_isProgressHiddenByReason && !m_isProgressBlocked && m_callCount != 0 && !m_current->IsBlocked())
        {
            callToShow = m_current;
        }
        m_isProgressHiddenByReason = FALSE;
        m_mayShowProgress = TRUE;
    }
    UpdateCovered();
    if (hasReason)
    {
        m_textReply->Hide();
        m_remindMe->Hide();
    }
    if (callToShow != nullptr)
    {
        LaunchCallProgress(callToShow.Get(), FALSE, 0);
    }
    else if (hideProgress)
    {
        m_progress->Hide();
    }
}

HRESULT Controller::SetVisibleApp(PCWSTR application)
{
    ScopedLock lock(m_lock);
    std::vector<PCWSTR> applications;
    try
    {
        applications.push_back(application);
    }
    catch (const std::bad_alloc&)
    {
    }
    SetVisibleApps(&applications);
    return S_OK;
}

HRESULT Controller::SetVisibleApps(const std::vector<PCWSTR> *applications)
{
    Expect(applications != nullptr);
    ScopedLock lock(m_lock);
    CopyApplications(applications, &m_visibleApplications);
    if (m_callCount != 0)
    {
        UpdateMinimized();
        UpdateSecondaryMinimized();
    }
    return S_OK;
}

HRESULT Controller::SetSecondaryVisibleApp(PCWSTR application)
{
    ScopedLock lock(m_lock);
    std::vector<PCWSTR> applications;
    try
    {
        applications.push_back(application);
    }
    catch (const std::bad_alloc&)
    {
    }
    SetSecondaryVisibleApps(&applications);
    return S_OK;
}

HRESULT Controller::SetSecondaryVisibleApps(const std::vector<PCWSTR> *applications)
{
    Expect(applications != nullptr);
    ScopedLock lock(m_lock);
    CopyApplications(applications, &m_secondaryApplications);
    if (m_callCount != 0)
    {
        UpdateMinimized();
        UpdateSecondaryMinimized();
    }
    return S_OK;
}

//
// An app that does not fit into memory any more is left out
//
void Controller::CopyApplications(const std::vector<PCWSTR> *applications, ApplicationList *copy)
{
    copy->clear();
    for (PCWSTR application : *applications)
    {
        try
        {
            copy->emplace_back(application != nullptr ? application : L"");
        }
        catch (const std::bad_alloc&)
        {
        }
    }
}

HRESULT Controller::SetSecondaryDisplay(BOOL connected)
{
    ScopedLock lock(m_lock);
    m_hasSecondaryDisplay = connected;
    UpdateProximity();
    if (m_callCount != 0)
    {
        UpdateSecondaryMinimized();
    }
    return S_OK;
}

//
// The app that asks for the camera of a video call comes to the front itself, that must not hide the call
//
HRESULT Controller::HideWindows()
{
    ScopedLock lock(m_lock);
    if (m_isWaitingForCamera)
    {
        m_isWaitingForCamera = FALSE;
        return S_OK;
    }
    m_textReply->Hide();
    m_remindMe->Hide();
    m_progress->Hide();
    return S_OK;
}

HRESULT Controller::RefreshEmergencyCallbackMode()
{
    PhoneRefreshEcbmState();
    return S_OK;
}

BOOL Controller::IsMinimizedOrNoticeVisible()
{
    ScopedLock lock(m_lock);
    return m_minimized->IsVisible() || m_notice->IsVisible();
}

BOOL Controller::IsMinimizedVisible()
{
    ScopedLock lock(m_lock);
    return m_minimized->IsVisible();
}

BOOL Controller::IsSecondaryMinimizedVisible()
{
    ScopedLock lock(m_lock);
    return m_secondaryMinimized->IsVisible();
}

BOOL Controller::IsIncomingCallVisible()
{
    ScopedLock lock(m_lock);
    return m_incoming->IsShown() || m_isVideoRequestShown;
}

BOOL Controller::IsAnyCallVisible()
{
    ScopedLock lock(m_lock);
    return m_minimized->IsVisible() || m_incoming->IsShown() || m_progress->IsVisible();
}

BOOL Controller::IsMinimizedOrProgressVisible()
{
    ScopedLock lock(m_lock);
    return m_minimized->IsVisible() || m_progress->IsVisible();
}

BOOL Controller::IsNoticeVisible()
{
    ScopedLock lock(m_lock);
    return m_notice->IsVisible();
}

BOOL Controller::IsAnyCallVisible2()
{
    return IsAnyCallVisible();
}

BOOL Controller::IsAnyCallVisible3()
{
    return IsAnyCallVisible();
}

BOOL Controller::HasCalls()
{
    ScopedLock lock(m_lock);
    return m_callCount != 0 || m_firstIncoming != nullptr;
}

BOOL Controller::IsFullScreenCallVisible()
{
    ScopedLock lock(m_lock);
    return m_incoming->IsShown() || m_progress->IsVisible();
}

BOOL Controller::IsFullScreenCallVisible2()
{
    return IsFullScreenCallVisible();
}

BOOL Controller::ShouldKeepScreenOn()
{
    ScopedLock lock(m_lock);
    BOOL isVideoCall = m_current != nullptr && m_current->IsVideoCall();
    if (!m_isScreenOn || !(isVideoCall || IsHandsetInUse()))
    {
        return FALSE;
    }
    BOOL isIncomingShown = m_incoming->IsShown();
    return m_callCount != 0 || isIncomingShown;
}

//
// The phone is at the ear: neither loudspeaker nor headset. Also true without a call.
//
BOOL Controller::IsHandsetInUse()
{
    ScopedLock lock(m_lock);
    CallPointer call = m_current != nullptr ? m_current : m_firstIncoming;
    if (call == nullptr)
    {
        return TRUE;
    }
    return !call->CanTurnSpeakerOff() && !call->CanTurnBluetoothOff() && !call->GetWiredHeadsetState();
}

//
// 1 for the second SIM, 0 for the first one or if it does not matter
//
DWORD Controller::GetLineOfVisibleCall()
{
    if (!m_hasSeveralLines)
    {
        return 0;
    }
    CallPointer call = m_incoming->IsShown() ? m_shownIncoming : m_current;
    if (call == nullptr)
    {
        return 0;
    }
    DWORD hasSeveralSims = call->HasSeveralSims();
    int slot = call->GetSimSlot();
    if (hasSeveralSims == 0 || slot == 0)
    {
        return 0;
    }
    Expect(slot == 1);
    return slot == 1 ? 1 : 0;
}

DWORD Controller::GetProgressOrientation()
{
    ScopedLock lock(m_lock);
    return m_orientation;
}

BOOL Controller::IsInitialized()
{
    return m_isInitialized;
}

HRESULT Controller::HideCallerImage(BOOL hide)
{
    ScopedLock lock(m_lock);
    m_incoming->HideCallerImage(hide);
    m_progress->HideCallerImage(hide);
    return S_OK;
}

HRESULT Controller::SetLanguage(LCID language, BOOL isEastAsian)
{
    ScopedLock lock(m_lock);
    m_incoming->SetLanguage(language, isEastAsian);
    return S_OK;
}
