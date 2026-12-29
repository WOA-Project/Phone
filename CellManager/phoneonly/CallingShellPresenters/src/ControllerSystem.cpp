/*++

Module Name:

    ControllerSystem.cpp

Abstract:

    What comes from the phone and the shell apart from calls: messages of the network, the lock screen,
    the screen, the proximity sensor.

Environment:

    User mode, ARM64

--*/

#include "ControllerObject.h"
#include "ResourceText.h"
#include "VideoCallAgent.h"

using namespace Microsoft::WRL;

namespace
{
//
// Notifications of PhoneOm
//
const DWORD PhoneChange7 = 7;                           // for the full window
const DWORD PhoneChangeLines = 8;
const DWORD PhoneChangeNetworkAlert = 12;
const DWORD PhoneChangeLineService = 26;

const UINT NetworkAlertLength = 81;
const DWORD LinesWithSeveralSims = 0x80;

//
// A number in the service information of a line. The controller tells of new service only if it is set.
//
const size_t ServiceValueOffset = 288;

//
// Flags of the lock screen
//
const DWORD LockFlagLocked = 0x1;
const DWORD LockFlag8 = 0x8;

//
// Asks the resource manager of the phone for the camera
//
struct ResourceRequest
{
    DWORD Resource;
    DWORD Reserved;
    ULONGLONG Count;
    DWORD Value16;
    BYTE Value20;
    BYTE Value21;
    WORD Value22;
};
static_assert(sizeof(ResourceRequest) == 24, "ResourceRequest");
const DWORD ResourceCamera = 4;
const DWORD CameraImportance = 100;
}

//
// RMCLIENT.dll
//
extern "C" HRESULT STDAPICALLTYPE RmAvailabilityCheck(DWORD count, const ResourceRequest *requests, DWORD importance,
                                                      DWORD process);

HRESULT Controller::OnPhoneChange(const PhoneNotifyData *data)
{
    ComPtr<Controller> self = this;
    PhoneNotifyData copy = *data;
    PostCall(m_dispatcher.Get(), [self, copy] { self->HandlePhoneChange(copy); });
    return S_OK;
}

void Controller::HandlePhoneChange(const PhoneNotifyData &data)
{
    ScopedLock lock(m_lock);
    if (m_isShutDown)
    {
        return;
    }
    switch (data.Event)
    {
    case PhoneChange7:
        HandlePhoneChange7();
        break;

    case PhoneChangeLines:
        UpdateLines();
        break;

    case PhoneChangeNetworkAlert:
        ShowNetworkAlert();
        break;

    case PhoneChangeLineService:
        UpdateLineService(data.Line);
        break;

    default:
        Expect(false);
    }
}

void Controller::HandlePhoneChange7()
{
    ScopedLock lock(m_lock);
    m_progress->OnPhoneNotification7();
}

void Controller::UpdateLines()
{
    ScopedLock lock(m_lock);
    GUID *lines = nullptr;
    UINT count = 0;
    if (SUCCEEDED(PhoneGetLinesEx(LinesWithSeveralSims, &lines, &count)))
    {
        m_hasSeveralLines = count > 1;
    }
    if (lines != nullptr)
    {
        LocalFree(lines);
    }
}

void Controller::UpdateLineService(const GUID &line)
{
    PhoneLineServiceInfo info = {};
    PhoneGetProviderLineServiceInfo(&line, &info);

    DWORD value;
    memcpy(&value, reinterpret_cast<const BYTE*>(&info) + ServiceValueOffset, sizeof(value));
    if (value != 0)
    {
        Notify(ControllerEvent::EmergencyCallNumberChanged);
    }
}

//
// A message of the network goes to the window of the ringing call, or into a dialog if there is none
//
HRESULT Controller::ShowNetworkAlert()
{
    ScopedLock lock(m_lock);
    WCHAR text[NetworkAlertLength] = {};
    HRESULT hr = PhoneGetNetworkAlert(text, ARRAYSIZE(text));
    if (FAILED(hr))
    {
        return hr;
    }

    if (m_networkAlert != nullptr)
    {
        m_networkAlert->Close();
        m_networkAlert.Reset();
    }
    m_incoming->SetAlertMessage(text);
    if (text[0] == L'\0' || m_incoming->IsShown())
    {
        return S_OK;
    }

    DialogInfo info;
    info.Sound.Assign(L"ms-winsoundevent:SystemAsterisk");
    info.Timeout = 0;
    hr = LoadResourceText(L"IDS_ALERTMSG_TITLE", &info.Title);
    if (FAILED(hr))
    {
        return hr;
    }
    Text button;
    hr = LoadResourceText(L"IDS_ALERTMSG_DISMISS", &button);
    if (FAILED(hr))
    {
        return hr;
    }
    if (!info.Buttons.Append(button) || !info.Body.Assign(text))
    {
        return E_OUTOFMEMORY;
    }

    ComPtr<ISystemDialog> dialog;
    if (FAILED(hr = CreateSystemDialog(&dialog)) ||
        FAILED(hr = dialog->Initialize(0, &info)) ||
        FAILED(hr = dialog->Show()))
    {
        return hr;
    }
    m_networkAlert = dialog;
    return S_OK;
}

//
// The three of IShellStates, on a thread of the system
//
void Controller::OnShellReady(void *context)
{
    ComPtr<Controller> self = static_cast<Controller*>(context);
    PostCall(self->m_dispatcher.Get(), [self] { self->HandleShellReady(); });
}

void Controller::OnDeviceLock(void *context, DWORD flags)
{
    DeviceLock state = DeviceLock::NotLocked;
    if (flags & LockFlagLocked)
    {
        state = (flags & LockFlag8) ? DeviceLock::Locked0 : DeviceLock::Locked1;
    }
    ComPtr<Controller> self = static_cast<Controller*>(context);
    PostCall(self->m_dispatcher.Get(), [self, state] { self->HandleDeviceLock(state); });
}

void Controller::OnScreen(void *context, BOOL on)
{
    ComPtr<Controller> self = static_cast<Controller*>(context);
    PostCall(self->m_dispatcher.Get(), [self, on] { self->HandleScreen(on); });
}

HRESULT Controller::HandleShellReady()
{
    ScopedLock lock(m_lock);
    if (m_isShutDown)
    {
        return S_FALSE;
    }
    m_isShellReady = TRUE;
    HRESULT hr = m_progress->SetShellReady(TRUE);
    return FAILED(hr) ? hr : S_OK;
}

void Controller::HandleDeviceLock(DeviceLock state)
{
    ScopedLock lock(m_lock);
    if (m_isShutDown)
    {
        return;
    }
    m_deviceLock = state;
    m_incoming->SetLockState(static_cast<DWORD>(state));
    m_progress->SetDeviceLock(static_cast<DWORD>(m_deviceLock));
    UpdateMinimized();
    UpdateSecondaryMinimized();
}

//
// A call comes back to the front when the screen goes on
//
void Controller::HandleScreen(BOOL on)
{
    ScopedLock lock(m_lock);
    if (m_isShutDown)
    {
        return;
    }
    BOOL keptOn = ShouldKeepScreenOn();
    m_isScreenOn = on;
    if (m_firstIncoming == nullptr && m_secondIncoming == nullptr)
    {
        m_wasScreenOnBeforeCall = on;
    }
    BOOL keepsOn = ShouldKeepScreenOn();

    CallPointer callToShow;
    if (on && m_callCount != 0 && !m_incoming->IsShown() && m_mayShowProgress)
    {
        callToShow = m_current;
    }
    if (m_callCount != 0)
    {
        UpdateScreenState();
    }
    else if (m_incoming->IsShown())
    {
        m_incoming->SetWindowActive(on);
    }
    if (callToShow != nullptr)
    {
        LaunchCallProgress(callToShow.Get(), FALSE, 0);
    }
    if (keptOn != keepsOn)
    {
        Notify(ControllerEvent::StateChanged);
    }
    if (m_isProximityOn)
    {
        m_screenChangesByProximity++;
    }
}

void Controller::TurnScreenOn()
{
    ScopedLock lock(m_lock);
    Notify(ControllerEvent::TurnScreenOn);
}

void Controller::TurnScreenOff()
{
    ScopedLock lock(m_lock);
    Notify(ControllerEvent::TurnScreenOff);
}

BOOL Controller::IsCameraInUse()
{
    ResourceRequest request = {};
    request.Resource = ResourceCamera;
    request.Count = 1;
    request.Value16 = 8;
    request.Value20 = 1;
    return FAILED(RmAvailabilityCheck(1, &request, CameraImportance, GetCurrentProcessId()));
}

void Controller::UpdateScreenState()
{
    ScopedLock lock(m_lock);
    m_progress->SetScreenOn(m_isScreenOn);
    m_minimized->SetScreenOn(m_isScreenOn);
    m_secondaryMinimized->SetScreenOn(m_isScreenOn);
    m_incoming->SetWindowActive(m_isScreenOn);
}

void Controller::UpdateCovered()
{
    ScopedLock lock(m_lock);
    BOOL isCovered = m_isCovered1 || m_textReply->IsShown() || m_isCovered2;
    m_progress->SetCovered(isCovered);
}

//
// A video call that nobody can see yet wants the camera while another app has it
//
void Controller::CheckCamera(ICallInfoItem *call)
{
    if (m_monitor == nullptr || m_isShutDown)
    {
        return;
    }
    ComPtr<IVideoCallAgent> agent;
    m_monitor->GetVideoCallAgent(call, &agent);
    if (agent != nullptr && call->IsVideoCall() && !agent->IsVisible() && IsCameraInUse())
    {
        Notify(ControllerEvent::CameraNeeded);
        m_isWaitingForCamera = TRUE;
    }
}

HRESULT Controller::UpdateProximity()
{
    BOOL isNeeded = IsProximityNeeded();
    if (m_isProximityOn == isNeeded)
    {
        return S_OK;
    }
    m_isProximityOn = isNeeded;
    HRESULT hr;
    if (isNeeded)
    {
        hr = AdviseSensor();
        if (FAILED(hr))
        {
            return hr;
        }
        SetScreenOffOnObscurity(TRUE);
    }
    else
    {
        SetScreenOffOnObscurity(FALSE);
        hr = UnadviseSensor();
        if (FAILED(hr))
        {
            return hr;
        }
        TurnScreenOn();
    }
    return S_OK;
}

void Controller::SetScreenOffOnObscurity(BOOL enable)
{
    ScopedLock lock(m_lock);
    Notify(enable ? ControllerEvent::EnableScreenOffOnObscurity : ControllerEvent::DisableScreenOffOnObscurity);
}

BOOL Controller::IsProximityNeeded()
{
    ScopedLock lock(m_lock);
    if (m_isShutDown || m_testSettings == nullptr)
    {
        return FALSE;
    }
    if (m_testSettings->Started)
    {
        DWORD isDisabled = 0;
        m_testSettings->DisableProximitySensor.Get(&isDisabled);
        if (isDisabled != 0)
        {
            return FALSE;
        }
    }

    BOOL isEndRequested = FALSE;
    if (m_current != nullptr)
    {
        if (m_current->CanTurnSpeakerOff() || m_current->CanTurnBluetoothOff() || m_current->GetWiredHeadsetState() ||
            m_hasSecondaryDisplay)
        {
            return FALSE;
        }
        if (m_progress->IsVisible())
        {
            if (m_current->IsVideoCall())
            {
                return FALSE;
            }
            isEndRequested = m_current->IsEndRequested();
        }
    }
    if (m_callCount != 0)
    {
        return TRUE;
    }
    return m_progress->IsVisible() && !isEndRequested;
}

//
// The loudspeaker follows the sensor if the user chose that and no headset is there
//
void Controller::UpdateSpeakerByProximity()
{
    ScopedLock lock(m_lock);
    if (m_isShutDown || m_phoneSettings == nullptr)
    {
        m_isSpeakerByProximity = FALSE;
        return;
    }
    DWORD isAutomatic = 0;
    m_phoneSettings->AutomaticCallAudioRoutingBasedOnProximitySensor.Get(&isAutomatic);
    BOOL hasHeadset = m_current != nullptr && (m_current->CanTurnBluetoothOn() || m_current->CanTurnBluetoothOff() ||
                                               m_current->GetWiredHeadsetState());
    m_isSpeakerByProximity = isAutomatic != 0 && !hasHeadset && m_callCount != 0;
}

HRESULT Controller::OnReadingChanged(IProximitySensor *)
{
    // The sensor takes a copy of the listeners before delivering a reading.
    // One last callback can arrive after the host has begun to close.
    ScopedLock lock(m_lock);
    if (m_isShutDown)
    {
        return S_OK;
    }
    int wiredHeadset = 0;
    int bluetooth = 0;
    HRESULT hr;
    if (FAILED(hr = PhoneGetWiredHeadsetState(&wiredHeadset)) ||
        FAILED(hr = PhoneGetBluetoothHandsFreeState(&bluetooth)))
    {
        return hr;
    }
    if (m_isSpeakerByProximity && wiredHeadset == 0 && bluetooth == 0)
    {
        DWORD isNear = FALSE;
        if (FAILED(hr = m_sensor->IsNear(&isNear)) || FAILED(hr = PhoneSetSpeaker(isNear == FALSE)))
        {
            return hr;
        }
    }
    return S_OK;
}

HRESULT Controller::AdviseSensor()
{
    if (!m_isSensorAdvised)
    {
        HRESULT hr = m_sensor->Advise(this);
        if (FAILED(hr))
        {
            return hr;
        }
        m_isSensorAdvised = TRUE;
    }
    return S_OK;
}

HRESULT Controller::UnadviseSensor()
{
    if (m_isSensorAdvised)
    {
        HRESULT hr = m_sensor->Unadvise(this);
        if (FAILED(hr))
        {
            return hr;
        }
        m_isSensorAdvised = FALSE;
    }
    return S_OK;
}
