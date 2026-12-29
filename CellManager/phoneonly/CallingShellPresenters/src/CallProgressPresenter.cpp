/*++

Module Name:

    CallProgressPresenter.cpp

Abstract:

    The window of a call in progress: how it is made, shown and hidden. The other parts are in
    CallProgressPresenterButtons, Conference, Events, Keypad, Orientation, Text, Texts, Timers and Video.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <new>
#include <functional>
#include "CallProgressPresenterObject.h"
#include "Platform.h"

using namespace Microsoft::WRL;

namespace
{
//
// How much of the screen the window takes, for the rest of the shell
//
const WCHAR StateKeyPath[] = L"Software\\Microsoft\\Phone\\ShellUI\\Volatile";
const WCHAR StateValueName[] = L"CallProgressState";
const DWORD StateHidden = 0;
const DWORD StateAlone = 2;

const DWORD DefaultTransitionTimeout = 30000;

const GUID VideoQuestionEventsId = { 0xc08c25ef, 0xde5c, 0x424b, { 0xbd, 0xb2, 0x30, 0xf2, 0x03, 0xd0, 0xdd, 0xb3 } };
const GUID CallInfoListenerId = { 0xea7c060c, 0x25d2, 0x476d, { 0x99, 0x70, 0xe7, 0x4e, 0xe7, 0x28, 0x3a, 0x20 } };
const GUID PickerEventsId = { 0xddd8dd83, 0xd527, 0x4ffd, { 0x9a, 0xc0, 0x04, 0x7d, 0x0c, 0xe7, 0xb2, 0x1b } };
const GUID RosterEventsId = { 0x79035883, 0x95f1, 0x44d1, { 0x9b, 0x4d, 0x72, 0x49, 0x95, 0xeb, 0xa9, 0xa1 } };
const GUID AgentListenerId = { 0xf1f05faa, 0x3ca4, 0x4298, { 0x9d, 0x8f, 0xe1, 0x16, 0x3c, 0xaf, 0xa7, 0xa6 } };
const GUID TimerEventsId = { 0x03d89e50, 0x4c2e, 0x49ae, { 0xa2, 0x12, 0x06, 0x94, 0xe4, 0xa6, 0xa0, 0xe5 } };

//
// Takes back a registration if Initialize fails later
//
class UndoOnFailure
{
public:
    UndoOnFailure(const bool &done, std::function<void()> function) : m_done(done), m_function(std::move(function)) {}
    ~UndoOnFailure()
    {
        if (!m_done)
        {
            m_function();
        }
    }
    UndoOnFailure(const UndoOnFailure&) = delete;
    UndoOnFailure& operator=(const UndoOnFailure&) = delete;

private:
    const bool &m_done;
    const std::function<void()> m_function;
};
}

CallProgressPresenter::CallProgressPresenter() : m_rosterEvents(this)
{
}

CallProgressPresenter::~CallProgressPresenter()
{
    {
        ScopedLock lock(m_lock);
        Expect(m_viewEvents.IsEmpty());
        Expect(m_events.IsEmpty());
        Expect(m_isShutDown);
    }

    if (m_stateKey != nullptr)
    {
        RegCloseKey(m_stateKey);
    }
    m_simSettings.reset();
    m_settings.reset();
    if (m_isPhoneApiInitialized)
    {
        PhoneAPIUninitialize();
    }
    if (m_durationTimer != nullptr)
    {
        CloseThreadpoolTimer(m_durationTimer);
    }
}

IFACEMETHODIMP CallProgressPresenter::QueryInterface(REFIID iid, void **object)
{
    if (object == nullptr)
    {
        return E_POINTER;
    }

    IUnknown *found = nullptr;
    if (iid == __uuidof(IUnknown) || iid == __uuidof(ICallProgressPresenter))
    {
        found = static_cast<ICallProgressPresenter *>(this);
    }
    else if (iid == __uuidof(ICallProgressView))
    {
        found = static_cast<ICallProgressView *>(this);
    }
    else if (iid == __uuidof(IRealTimeTextView))
    {
        found = static_cast<IRealTimeTextView *>(this);
    }
    else if (iid == CallInfoListenerId)
    {
        found = static_cast<ICallInfoItemListener *>(this);
    }
    else if (iid == PickerEventsId)
    {
        found = static_cast<IListPickerEvents *>(this);
    }
    else if (iid == RosterEventsId)
    {
        found = &m_rosterEvents;
    }
    else if (iid == __uuidof(ICameraPickerEvents))
    {
        found = static_cast<ICameraPickerEvents *>(this);
    }
    else if (iid == VideoQuestionEventsId)
    {
        found = static_cast<IVideoRequestViewEvents *>(this);
    }
    else if (iid == AgentListenerId)
    {
        found = static_cast<IVideoCallAgentListener *>(this);
    }
    else if (iid == TimerEventsId)
    {
        found = static_cast<IOneShotTimerEvents *>(this);
    }

    *object = found;
    if (found == nullptr)
    {
        return E_NOINTERFACE;
    }
    AddRef();
    return S_OK;
}

HRESULT CallProgressPresenter::Initialize(IListPicker *picker, ICameraPicker *cameraPicker,
                                          IPresenterDispatcher *dispatcher, IListModel *listModel)
{
    m_picker = picker;
    m_cameraPicker = cameraPicker;
    m_dispatcher = dispatcher;
    m_listModel = listModel;

    if (!m_isPhoneApiInitialized)
    {
        m_isPhoneApiInitialized = SUCCEEDED(PhoneAPIInitialize());
    }

    {
        std::unique_ptr<ShellSettings> shellSettings(new (std::nothrow) ShellSettings());
        if (shellSettings == nullptr)
        {
            return E_OUTOFMEMORY;
        }
        HRESULT hr = shellSettings->Start();
        if (FAILED(hr))
        {
            return hr;
        }
        shellSettings->EnableSoftwareProximitySensorMitigation.Get(&m_isCallInformationBlocked);
        shellSettings->DisableVoicemailPhoneNumberDisplay.Get(&m_hideVoicemailNumber);
        shellSettings->VideoTransitionTimeout.Get(&m_transitionTimeout);
        if (m_transitionTimeout == 0)
        {
            m_transitionTimeout = DefaultTransitionTimeout;
        }
    }

    HKEY stateKey = nullptr;
    LSTATUS status = CreatePhoneKey(HKEY_CURRENT_USER, StateKeyPath, REG_OPTION_VOLATILE,
                                    KEY_QUERY_VALUE | KEY_SET_VALUE, &stateKey, nullptr);
    if (status != ERROR_SUCCESS)
    {
        return HRESULT_FROM_WIN32(status);
    }
    if (m_stateKey != nullptr)
    {
        RegCloseKey(m_stateKey);
    }
    m_stateKey = stateKey;

    std::unique_ptr<PhoneSettings> settings(new (std::nothrow) PhoneSettings());
    if (settings == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = settings->Start();
    if (FAILED(hr))
    {
        return hr;
    }
    m_settings = std::move(settings);

    bool done = false;
    hr = m_picker->AddEvents(this);
    if (FAILED(hr))
    {
        return hr;
    }
    UndoOnFailure pickerUndo(done, [this] { m_picker->RemoveEvents(this); });

    hr = m_cameraPicker->AddEvents(this);
    if (FAILED(hr))
    {
        return hr;
    }
    UndoOnFailure cameraUndo(done, [this] { m_cameraPicker->RemoveEvents(this); });

    hr = m_listModel->AddEvents(&m_rosterEvents);
    if (FAILED(hr))
    {
        return hr;
    }
    UndoOnFailure rosterUndo(done, [this] { m_listModel->RemoveEvents(&m_rosterEvents); });

    //
    // An empty call until the first Show
    //
    hr = CreateCallInfoItem(&m_call);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = m_call->AddListener(this);
    if (FAILED(hr))
    {
        return hr;
    }
    UndoOnFailure callUndo(done, [this] { m_call->RemoveListener(this); });

    hr = CreateVideoRequestPresenter(&m_videoQuestion);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = GetQuestionView()->Advise(this);
    if (FAILED(hr))
    {
        return hr;
    }
    UndoOnFailure questionUndo(done, [this] { GetQuestionView()->Unadvise(this); });

    if (FAILED(hr = CreateVideoCallPresenter(m_dispatcher.Get(), &m_videoCall)) ||
        FAILED(hr = CreateAudioHardwareHelper(&m_audioHardware)) ||
        FAILED(hr = CreateWorkQueue(&m_workQueue)) ||
        FAILED(hr = CreateWorkQueue(&m_orientationQueue)) ||
        FAILED(hr = CreateRingtonePlayer(&m_soundPlayer)))
    {
        return hr;
    }

    m_isShutDown = FALSE;
    done = true;
    return S_OK;
}

IFACEMETHODIMP CallProgressPresenter::Shutdown()
{
    ScopedLock lock(m_lock);
    m_dispatcher->Shutdown();

    if (m_orientationQueue != nullptr)
    {
        PostCall(m_orientationQueue.Get(), [self = ComPtr<CallProgressPresenter>(this)] { self->EndOrientation(); });
        m_orientationQueue->Wait();
        m_orientationQueue->Shutdown();
    }
    if (m_workQueue != nullptr)
    {
        m_workQueue->Shutdown();
    }

    // Closing a held or ended call's keypad can query the video question
    // from WriteProgressState. Keep that presenter alive through the close.
    StopKeypadTimer();
    if (m_videoQuestion != nullptr)
    {
        GetQuestionView()->Unadvise(this);
        m_videoQuestion.Reset();
    }
    if (m_videoCall != nullptr)
    {
        ShutdownVideoCallPresenter(m_videoCall.Get());
        m_videoCall.Reset();
    }

    m_picker->RemoveEvents(this);
    m_cameraPicker->RemoveEvents(this);
    m_listModel->RemoveEvents(&m_rosterEvents);
    m_call->RemoveListener(this);
    if (m_agent != nullptr)
    {
        m_agent->RemoveListener(this);
    }

    StopDurationTimer();

    StopDismissTimer();
    StopSpeakerTimer();
    StopVideoButtonsTimer();
    StopToneTimer();
    StopLowQualityTimer();
    StopTransitionTextTimer();
    StopTransitionTimer();

    m_settings.reset();
    if (m_audioHardware != nullptr)
    {
        m_audioHardware->Shutdown();
        m_audioHardware.Reset();
    }
    m_isShutDown = TRUE;
    return S_OK;
}

IFACEMETHODIMP CallProgressPresenter::Show(ICallInfoItem *call, DWORD callCount, IVideoCallAgent *agent)
{
    ScopedLock lock(m_lock);

    //
    // CallProgressPresenter: Call Progress Show() requested
    //
    bool hasKindChanged = false;
    if (m_call.Get() != call)
    {
        BOOL wasVideoCall = m_call->IsUnblockedVideoCall();
        hasKindChanged = wasVideoCall != call->IsUnblockedVideoCall();
        SetCall(call, callCount);
    }
    if (m_agent.Get() != agent)
    {
        SetAgent(agent);
    }
    UpdateTransition();

    HRESULT hr = PostCall(m_orientationQueue.Get(),
                          [self = ComPtr<CallProgressPresenter>(this)] { self->StartOrientation(); });
    if (FAILED(hr))
    {
        return hr;
    }

    BOOL wasVisible = m_isVisible;
    m_isVisible = TRUE;
    m_call->RepeatCallerIdLookup();

    bool hasEnded = m_call->GetState() == CallStateEnded;
    hr = UpdateVideoCallPresenter();
    if (FAILED(hr))
    {
        return hr;
    }
    if (!hasEnded && IsVideoCallVisible(m_videoCall.Get()))
    {
        UpdateLowQuality();
    }

    VideoButtonAction action = VideoButtonAction::Hide;
    if (IsVideoCall() && !hasEnded)
    {
        action = wasVisible && !hasKindChanged ? VideoButtonAction::Refresh : VideoButtonAction::Show;
    }
    UpdateVideoButtons(action);

    hr = NotifyOrientation();
    if (FAILED(hr))
    {
        return hr;
    }

    if (!wasVisible)
    {
        //
        // CallProgressPresenter: Changing Call Progress visibility
        //
        Notify(CallProgressProperty::ViewVisible);
        NotifyVideoPlace();
        Notify(CallProgressProperty::ContactImageVisible);
        UpdateDurationTimer();
        WriteProgressState();
        ReadUpgradeLine();
    }

    if (hasKindChanged || !wasVisible || hasEnded)
    {
        Notify(CallProgressProperty::VideoCall);
        Notify(CallProgressProperty::VideoLayout);
        if (hasEnded)
        {
            StartDismissTimer();
        }
    }
    return S_OK;
}

IFACEMETHODIMP CallProgressPresenter::Hide()
{
    ScopedLock lock(m_lock);

    //
    // CallProgressPresenter: Call Progress Hide() requested.
    //
    HRESULT hr = PostCall(m_orientationQueue.Get(),
                          [self = ComPtr<CallProgressPresenter>(this)] { self->StopOrientation(); });
    if (FAILED(hr))
    {
        return hr;
    }

    BOOL wasVisible = m_isVisible;
    m_isVisible = FALSE;

    //
    // A call that did not come through stays until the window goes away
    //
    ComPtr<ICallInfoItem> failedCall;
    if (m_call->GetState() == CallStateEnded &&
        (m_call->GetEndReason() == CallProgressReasonBusy || m_call->GetEndReason() == CallProgressReasonCongestion ||
         m_call->GetEndReason() == CallProgressReasonCongestion2))
    {
        failedCall = m_call;
    }

    SetKeypadAudio(FALSE);
    if (failedCall != nullptr)
    {
        failedCall->End();
    }

    if (IsVideoCallVisible(m_videoCall.Get()))
    {
        hr = UpdateVideoCallPresenter();
        if (FAILED(hr))
        {
            return hr;
        }
        Notify(CallProgressProperty::VideoLayout);
        hr = NotifyOrientation();
        if (FAILED(hr))
        {
            return hr;
        }
    }
    SetAgent(nullptr);

    if (wasVisible)
    {
        //
        // CallProgressPresenter: Changing Call Progress visibility
        //
        Notify(CallProgressProperty::ViewVisible);
        NotifyHidden();
        WriteProgressState();
    }
    if (m_call->GetState() == CallStateEnded)
    {
        Notify(CallProgressProperty::CallEnded);
    }
    if (m_videoQuestion->IsShown())
    {
        GetQuestionView()->Dismiss();
    }

    HidePicker();
    HideCameraPicker();
    HideListModel();
    UpdateDurationTimer();
    StopKeypadTimer();
    StopDismissTimer();
    StopVideoButtonsTimer();
    StopTones();
    UpdateLowQuality();
    StopTransitionTimer();
    return S_OK;
}

//
// The original takes the lock for the page and not for the presenter
//
IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsVisible()
{
    return m_isVisible;
}

IFACEMETHODIMP CallProgressPresenter::HideCallerImage(BOOL hide)
{
    ScopedLock lock(m_lock);
    BOOL wasImageVisible = IsContactImageVisible();
    m_hideCallerImage = hide;
    if (wasImageVisible != IsContactImageVisible() && m_isVisible)
    {
        Notify(CallProgressProperty::ContactImageVisible);
    }
    return S_OK;
}

IFACEMETHODIMP CallProgressPresenter::SetScreenOn(BOOL on)
{
    ScopedLock lock(m_lock);
    BOOL wasOn = m_isScreenOn;
    m_isScreenOn = on;
    if (!on)
    {
        HidePicker();
        HideCameraPicker();
        HideListModel();
        if (IsVideoCallVisible(m_videoCall.Get()))
        {
            PauseVideoCall(m_videoCall.Get(), TRUE, TRUE);
        }
    }
    SetKeypadAudio(!m_isKeypadClosed && m_isVisible && m_isScreenOn);
    if (wasOn != on)
    {
        UpdateDurationTimer();
    }
    return S_OK;
}

IFACEMETHODIMP CallProgressPresenter::SetDeviceLock(DWORD state)
{
    ScopedLock lock(m_lock);
    m_deviceLock = state;
    return S_OK;
}

IFACEMETHODIMP CallProgressPresenter::SetShellReady(BOOL ready)
{
    ScopedLock lock(m_lock);
    if (m_isShellReady != ready)
    {
        m_isShellReady = ready;
        Notify(CallProgressProperty::FlashButtonEnabled);
        Notify(CallProgressProperty::AddCallButtonEnabled);
        Notify(CallProgressProperty::CallInformationInvokeEnabled);
    }
    return S_OK;
}

//
// Without the lock, as in the original
//
IFACEMETHODIMP CallProgressPresenter::OnPhoneNotification7()
{
    ReadLineCapabilities();
    NotifyVideoPlace();
    Notify(CallProgressProperty::RecordButtonVisible);
    ReadUpgradeLine();
    return S_OK;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::OnBackKey()
{
    ScopedLock lock(m_lock);
    if (m_picker->IsShown())
    {
        HidePicker();
        return TRUE;
    }
    if (m_cameraPicker->IsShown())
    {
        HideCameraPicker();
        return TRUE;
    }
    if (m_listModel->IsShown())
    {
        HideListModel();
        return TRUE;
    }
    if (m_videoQuestion->IsShown() && GetQuestionView()->OnBackKey())
    {
        return TRUE;
    }
    if (IsVisible())
    {
        Hide();
        return TRUE;
    }
    return FALSE;
}

//
// The return value of the original says whether a list was closed. Nobody looks at it. An open list for
// a conference is closed, but does not count.
//
IFACEMETHODIMP CallProgressPresenter::OnPowerKey()
{
    ScopedLock lock(m_lock);
    if (m_picker->IsShown())
    {
        HidePicker();
    }
    if (m_cameraPicker->IsShown())
    {
        HideCameraPicker();
        return TRUE;
    }
    if (m_listModel->IsShown())
    {
        HideListModel();
        return TRUE;
    }
    return FALSE;
}

IFACEMETHODIMP CallProgressPresenter::OnVolumeKey()
{
    StopTones();
    return S_OK;
}

IFACEMETHODIMP CallProgressPresenter::SetIncomingCallVisible(BOOL visible)
{
    ScopedLock lock(m_lock);
    HRESULT hr;
    if (m_isIncomingCallVisible != visible)
    {
        m_isIncomingCallVisible = visible;
        hr = WriteProgressState();
        if (FAILED(hr))
        {
            return hr;
        }
    }

    if (visible)
    {
        if (m_picker->IsShown() && FAILED(hr = HidePicker()))
        {
            return hr;
        }
        if (m_cameraPicker->IsShown() && FAILED(hr = HideCameraPicker()))
        {
            return hr;
        }
        if (m_listModel->IsShown() && FAILED(hr = HideListModel()))
        {
            return hr;
        }
        if (IsVisible() && (IsVideoCall() || m_call->IsVideoRequested()))
        {
            PauseVideoCall(m_videoCall.Get(), TRUE, TRUE);
            Notify(CallProgressProperty::VideoLayout);
            hr = NotifyOrientation();
            if (FAILED(hr))
            {
                return hr;
            }
        }
    }

    ScopedLock dialogLock(m_dialogLock);
    if (visible)
    {
        CloseDialog(&m_storeDialog);
        CloseDialog(&m_noApplicationDialog);
        CloseDialog(&m_unusedDialog);
    }
    return S_OK;
}

IFACEMETHODIMP CallProgressPresenter::SetCovered(BOOL covered)
{
    ScopedLock lock(m_lock);
    if (m_isCovered != covered)
    {
        m_isCovered = covered;
        HRESULT hr = WriteProgressState();
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

//
// The page's side of the question whether to turn the call into a video call
//
ComPtr<IVideoRequestView> CallProgressPresenter::GetQuestionView()
{
    ComPtr<IVideoRequestView> view;
    FailFastUnless(SUCCEEDED(m_videoQuestion.As(&view)));
    return view;
}

void CallProgressPresenter::CloseDialog(ComPtr<ISystemDialog> *dialog)
{
    if (*dialog != nullptr)
    {
        (*dialog)->Close();
        dialog->Reset();
    }
}

void CallProgressPresenter::SetCall(ICallInfoItem *call, DWORD callCount)
{
    ScopedLock lock(m_lock);
    if (m_call != nullptr)
    {
        m_call->RemoveListener(this);
    }
    m_call = call;
    m_call->AddListener(this);

    ReadLineCapabilities();
    m_accumulator.Clear();
    ClearRealTimeTextState();
    ReadCallState();

    Notify(CallProgressProperty::Property67);
    if (m_isVisible)
    {
        Notify(CallProgressProperty::Everything);
    }
    else
    {
        if (callCount == 1)
        {
            StartSpeakerTimer();
        }
        Notify(CallProgressProperty::EverythingOfNewCall);
    }
    UpdateDurationTimer();
    UpdateTransitionText();

    CallProgressPropertyList changes;
    CollectStateChange(&changes);
    Notify(changes);
}

void CallProgressPresenter::SetAgent(IVideoCallAgent *agent)
{
    ScopedLock lock(m_lock);
    if (m_agent != nullptr)
    {
        m_agent->RemoveListener(this);
    }
    m_agent = agent;
    if (m_agent != nullptr)
    {
        m_agent->AddListener(this);
    }
    m_settings->LowVideoQualityTimeout.Get(&m_lowQualityTimeout);
}

HRESULT CallProgressPresenter::ReadCallState()
{
    ScopedLock lock(m_lock);
    m_hadDtmfWait = m_hadDtmfWait || m_call->IsDtmfWaitPending();
    m_isSpeakerOn = m_call->CanTurnSpeakerOff();
    m_isMuted = m_call->CanUnmute();
    m_isHoldSelected = m_call->CanResume();
    m_isBluetoothOn = m_call->CanTurnBluetoothOff();
    m_lastState = m_call->GetState();

    HRESULT hr = UpdateVideoQuestion();
    if (FAILED(hr))
    {
        return hr;
    }

    //
    // Numbers that expect more digits open the keypad, once for each call
    //
    if (!IsHeld() && m_call->HasFlagBit5() && !m_call->HasMark1())
    {
        m_call->SetMark1();
        SetKeypadAudio(m_isVisible && m_isScreenOn);
        hr = SetKeypadClosed(FALSE);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

HRESULT CallProgressPresenter::WriteProgressState()
{
    ScopedLock lock(m_lock);
    bool isSomethingOverIt = m_picker->IsShown() || m_listModel->IsShown() || m_videoQuestion->IsShown() ||
                             m_isIncomingCallVisible || m_isCovered;
    DWORD state = m_isVisible && !isSomethingOverIt ? StateAlone : StateHidden;
    if (m_stateKey == nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_READY);
    }
    LSTATUS status = RegSetValueExW(m_stateKey, StateValueName, 0, REG_DWORD, reinterpret_cast<const BYTE *>(&state),
                                    sizeof(state));
    return HRESULT_FROM_WIN32(status);
}

void CallProgressPresenter::ReadLineCapabilities()
{
    const int videoCalls = 0x100;
    const int capabilityBit10 = 0x400;

    if (m_call == nullptr || m_call->GetLine() == GUID_NULL)
    {
        m_isVideoSupported = FALSE;
        return;
    }

    PhoneLineServiceInfo service = {};
    GUID line = m_call->GetLine();
    PhoneGetProviderLineServiceInfo(&line, &service);
    m_isVideoSupported = (service.Capabilities & videoCalls) != 0 && !IsTTYEnabled();
    m_lineCapabilityBit10 = (service.Capabilities & capabilityBit10) != 0;

    SimComponentInfo sim = {};
    line = m_call->GetLine();
    PhoneGetCellularApiComponentInfo(&line, &sim);
    UpdateSimSettings(sim);
}

HRESULT CallProgressPresenter::UpdateSimSettings(const SimComponentInfo &info)
{
    HRESULT hr = E_INVALIDARG;
    if ((info.Flags & SimComponentHasSettingsName) != 0)
    {
        Text name;
        hr = name.Assign(info.SettingsName) ? S_OK : E_OUTOFMEMORY;
        if (SUCCEEDED(hr))
        {
            if (IsEqual(m_simName, name))
            {
                return S_OK;
            }
            hr = LoadSimSettings(name.Get());
        }
        if (SUCCEEDED(hr))
        {
            if (m_simName.Assign(info.SettingsName))
            {
                return S_OK;
            }
            hr = E_OUTOFMEMORY;
        }
    }

    m_simName.Clear();
    m_simSettings.reset();
    return hr;
}

HRESULT CallProgressPresenter::LoadSimSettings(PCWSTR sim)
{
    m_simSettings.reset();
    SimSettings *settings = nullptr;
    HRESULT hr = CreateSimSettings(sim, &settings);
    if (FAILED(hr))
    {
        return hr;
    }
    m_simSettings.reset(settings);

    //
    // CallProgressPresenter: Per sim settings updated
    //
    return S_OK;
}

HRESULT CreateCallProgressPresenter(IListPicker *picker, IProgressPart1 *cameraPicker, IPresenterDispatcher *dispatcher,
                                    IListModel *listModel, ICallProgressPresenter **presenter)
{
    *presenter = nullptr;
    ComPtr<CallProgressPresenter> made = MakePresenter<CallProgressPresenter>();
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = made->Initialize(picker, static_cast<ICameraPicker *>(cameraPicker), dispatcher, listModel);
    if (FAILED(hr))
    {
        return hr;
    }
    *presenter = made.Detach();
    return S_OK;
}

HRESULT GetCallProgressView(ICallProgressPresenter *presenter, ICallProgressView **view)
{
    return presenter->QueryInterface(IID_PPV_ARGS(view));
}

HRESULT ShutdownCallProgressPresenter(ICallProgressPresenter *presenter)
{
    return static_cast<CallProgressPresenter *>(presenter)->Shutdown();
}
