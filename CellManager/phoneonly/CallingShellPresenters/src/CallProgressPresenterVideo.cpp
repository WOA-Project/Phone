/*++

Module Name:

    CallProgressPresenterVideo.cpp

Abstract:

    The window of a call in progress: video. When the picture is shown, the buttons over it, the choice
    of the camera, and turning a voice call into a video call.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <new>
#include "CallProgressPresenterObject.h"
#include "ResourceText.h"

using namespace Microsoft::WRL;

typedef CallProgressProperty Property;

namespace
{
const WCHAR TransitionSound[] = L"ms-winsoundevent:VideoTransition";
const WCHAR StoreUri[] = L"ms-windows-store://assoc/?tags=voipCall-VoipCallUpgrade,VoIP_DirectlyInitiateVideoCall";

const int TransitionToneCount = 2;
const DWORD TransitionResultTime = 2000;
const DWORD LowQualityHintTime = 2000;

const DWORD VideoPrecondition = 0x1;            // GetVideoPreconditions()
const DWORD VideoCapability2 = 0x2;             // GetVideoCapabilities()
const DWORD VideoCapability4 = 0x4;
const DWORD VideoCapability8 = 0x8;

const DWORD QualityLow = 1;                     // GetQuality()
const DWORD VideoRequestFromOtherSide = 1;      // GetVideoRequest()
const DWORD VideoRequestFromThisSide = 2;
const DWORD VideoRequest3 = 3;
const DWORD VideoRequestDeclined = 1;           // GetVideoRequestResult()

const PhoneUpgradeState UpgradeStatePossible = static_cast<PhoneUpgradeState>(7);

const DWORD DialogKind = 1;

//
// Keeps a dialog where SetIncomingCallVisible() can close it, and closes it at the end
//
class DialogOnScreen
{
public:
    DialogOnScreen(CriticalSection &section, ComPtr<ISystemDialog> &place, ISystemDialog *dialog)
        : m_section(section), m_place(place), m_dialog(dialog)
    {
        ScopedLock lock(m_section);
        m_place = dialog;
    }
    ~DialogOnScreen()
    {
        m_dialog->Close();
        ScopedLock lock(m_section);
        m_place.Reset();
    }
    DialogOnScreen(const DialogOnScreen&) = delete;
    DialogOnScreen& operator=(const DialogOnScreen&) = delete;

private:
    CriticalSection &m_section;
    ComPtr<ISystemDialog> &m_place;
    ComPtr<ISystemDialog> m_dialog;
};

HRESULT AddButton(PCWSTR name, DialogInfo *info)
{
    Text label;
    HRESULT hr = LoadResourceText(name, &label);
    if (FAILED(hr))
    {
        return hr;
    }
    return info->Buttons.Append(label) ? S_OK : E_OUTOFMEMORY;
}

HRESULT MakeDialog(const DialogInfo &info, ComPtr<ISystemDialog> *dialog)
{
    HRESULT hr = CreateSystemDialog(dialog->ReleaseAndGetAddressOf());
    return FAILED(hr) ? hr : (*dialog)->Initialize(DialogKind, &info);
}
}

IFACEMETHODIMP CallProgressPresenter::GetVideoQuestionView(IVideoRequestView **view)
{
    *view = GetQuestionView().Detach();
    return S_OK;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsVideoCall()
{
    ScopedLock lock(m_lock);
    return m_call->IsUnblockedVideoCall();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsVideoButtonVisible()
{
    ScopedLock lock(m_lock);
    return GetVideoPlace() == VideoPlace::Video;
}

//
// Without a line for video the button offers apps for it
//
IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsVideoButtonEnabled()
{
    ScopedLock lock(m_lock);
    GUID line = {};
    if (FAILED(PhoneGetPreferredCallUpgradeLine(&line)))
    {
        return FALSE;
    }
    if (line == GUID_NULL)
    {
        return m_call->GetState() != CallStateEnded;
    }
    return m_call->GetUpgradeState() == UpgradeStatePossible;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsSwitchCameraButtonVisible()
{
    ScopedLock lock(m_lock);
    return IsVideoCall();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsSwitchCameraButtonEnabled()
{
    ScopedLock lock(m_lock);
    return IsVideoCall() && !IsHeldOrHoldSelected();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsDropVideoButtonVisible()
{
    return TRUE;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsDropVideoButtonEnabled()
{
    ScopedLock lock(m_lock);
    return IsVideoCall() && m_call->CanDropVideo();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsVideoPanelVisible()
{
    return IsSwitchCameraButtonVisible();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsAddVideoButtonVisible()
{
    ScopedLock lock(m_lock);
    return GetVideoPlace() == VideoPlace::AddVideo;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::IsAddVideoButtonEnabled()
{
    ScopedLock lock(m_lock);
    return m_call->CanAddVideo();
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::AreCallDetailsVisible()
{
    ScopedLock lock(m_lock);
    return IsVideoCall() && IsNotEnded() ? AreVideoButtonsVisible() : TRUE;
}

//
// While a call is held or dialled the buttons stay anyway
//
IFACEMETHODIMP_(BOOL) CallProgressPresenter::CanPinVideoButtons()
{
    ScopedLock lock(m_lock);
    return !IsHeldOrHoldSelected() && m_call->GetState() != CallStateDialing;
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::AreVideoButtonsVisible()
{
    ScopedLock lock(m_lock);
    return IsVideoCall() && IsNotEnded() && (m_areVideoButtonsShown || !CanPinVideoButtons());
}

IFACEMETHODIMP_(BOOL) CallProgressPresenter::AreVideoButtonsPinned()
{
    ScopedLock lock(m_lock);
    if (m_call->GetState() == CallStateDialing && m_call->IsUnblockedVideoCall())
    {
        return FALSE;
    }
    return m_areVideoButtonsPinned || !CanPinVideoButtons();
}

IFACEMETHODIMP_(DWORD) CallProgressPresenter::GetOrientation()
{
    const DWORD upright = 1;

    ScopedLock lock(m_lock);
    if (!IsVideoCall() || m_isIncomingCallVisible || !IsNotEnded() || !IsVisible())
    {
        return upright;
    }
    return m_deviceOrientation;
}

IFACEMETHODIMP CallProgressPresenter::AddVideo()
{
    ScopedLock lock(m_lock);
    HRESULT hr = m_call->AddVideo();
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP CallProgressPresenter::DropVideo()
{
    ScopedLock lock(m_lock);
    HRESULT hr = m_call->DropVideo();
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP CallProgressPresenter::ToggleVideoButtonsPinned()
{
    ScopedLock lock(m_lock);
    if (CanPinVideoButtons())
    {
        UpdateVideoButtons(m_areVideoButtonsPinned ? VideoButtonAction::Show : VideoButtonAction::Pin);
    }
    return S_OK;
}

IFACEMETHODIMP CallProgressPresenter::ToggleVideoButtons()
{
    ScopedLock lock(m_lock);
    if (!CanVideoButtonsHide())
    {
        return S_OK;
    }
    HRESULT hr = UpdateVideoButtons(AreVideoButtonsVisible() ? VideoButtonAction::Hide : VideoButtonAction::Show);
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP CallProgressPresenter::ChooseCamera()
{
    ScopedLock lock(m_lock);
    CameraChoice current = CameraChoiceOff;
    if (!m_call->CanTurnLocalVideoOn())
    {
        current = GetVideoCallCamera(m_videoCall.Get()) != VideoCamera0 ? CameraChoiceBack : CameraChoiceFront;
    }
    HRESULT hr = m_cameraPicker->Show(current);
    if (FAILED(hr))
    {
        HideCameraPicker();
        return hr;
    }
    return S_OK;
}

HRESULT CallProgressPresenter::HideCameraPicker()
{
    ScopedLock lock(m_lock);
    HRESULT hr = m_cameraPicker->Hide();
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP CallProgressPresenter::OnCameraSelected(CameraChoice choice)
{
    ScopedLock lock(m_lock);
    HRESULT hr = S_OK;
    switch (choice)
    {
    case CameraChoiceFront:
    case CameraChoiceBack:
        if (m_call->CanTurnLocalVideoOn())
        {
            hr = m_call->SetLocalVideo(TRUE);
        }
        if (SUCCEEDED(hr))
        {
            SetVideoCallCamera(m_videoCall.Get(), choice == CameraChoiceFront ? VideoCamera0 : VideoCamera1);
        }
        break;
    case CameraChoiceOff:
        if (m_call->CanTurnLocalVideoOff())
        {
            m_call->SetLocalVideo(FALSE);
        }
        break;
    default:
        Expect(false);
        break;
    }
    HideCameraPicker();
    return S_OK;
}

//
// Shows the picture if the window and the call have one, hides it if not
//
HRESULT CallProgressPresenter::UpdateVideoCallPresenter()
{
    HRESULT hr = S_OK;
    if (IsVisible() && IsNotEnded() && (m_call->IsUnblockedVideoCall() || m_call->IsVideoRequested()))
    {
        hr = m_videoCall->Show(m_agent.Get(), m_call.Get(), FALSE);
    }
    else if (IsVideoCallVisible(m_videoCall.Get()))
    {
        hr = m_videoCall->Hide(IsNotEnded() && m_call->IsUnblockedVideoCall() && !IsVisible());
    }
    return FAILED(hr) ? hr : S_OK;
}

//
// The question whether to turn the call into a video call, or whether the held call may end for it
//
HRESULT CallProgressPresenter::UpdateVideoQuestion()
{
    ScopedLock lock(m_lock);
    if (m_call->IsUpgradeConfirmationNeeded() || m_call->IsVideoRequested())
    {
        m_videoQuestion->Show(m_call.Get());
    }
    else
    {
        m_videoQuestion->Hide();
    }
    return S_OK;
}

BOOL CallProgressPresenter::IsVideoInterrupted()
{
    return (m_call->GetVideoPreconditions() & VideoPrecondition) != 0 ||
           (m_call->GetVideoCapabilities() & VideoCapability8) != 0;
}

//
// The buttons over the picture may only go away while there is a good picture
//
BOOL CallProgressPresenter::CanVideoButtonsHide()
{
    ScopedLock lock(m_lock);
    return IsVideoCall() && IsNotEnded() && !IsHeldOrHoldSelected() && m_call->GetState() != CallStateDialing &&
           !IsVideoInterrupted() && (m_call->GetVideoCapabilities() & VideoCapability4) == 0 &&
           (m_call->GetVideoCapabilities() & VideoCapability2) != 0 && m_lowQuality == LowQuality::None;
}

//
// With a list the changes go there, without one the page is told at once
//
HRESULT CallProgressPresenter::UpdateVideoButtons(VideoButtonAction action, CallProgressPropertyList *list)
{
    HRESULT hr = S_OK;
    switch (action)
    {
    case VideoButtonAction::Pin:
    case VideoButtonAction::Show:
        m_areVideoButtonsPinned = action == VideoButtonAction::Pin;
        m_areVideoButtonsShown = TRUE;
        if (CanVideoButtonsHide())
        {
            hr = StartVideoButtonsTimer();
        }
        else
        {
            StopVideoButtonsTimer();
        }
        break;

    case VideoButtonAction::Hide:
        m_areVideoButtonsShown = FALSE;
        m_areVideoButtonsPinned = FALSE;
        StopVideoButtonsTimer();
        break;

    case VideoButtonAction::Refresh:
        if (!CanVideoButtonsHide())
        {
            m_areVideoButtonsShown = TRUE;
            StopVideoButtonsTimer();
            m_areVideoButtonsPinned = IsHeldOrHoldSelected();
        }
        else if (AreVideoButtonsVisible())
        {
            hr = StartVideoButtonsTimer();
        }
        break;

    default:
        if (static_cast<DWORD>(action) == 0)
        {
            return E_INVALIDARG;
        }
        Expect(false);
        break;
    }
    if (FAILED(hr))
    {
        return hr;
    }

    hr = list != nullptr ? AddVideoButtons(list) : NotifyVideoButtons();
    return FAILED(hr) ? hr : S_OK;
}

HRESULT CallProgressPresenter::UpdateVideoButtonsForState(PhoneCallState before, PhoneCallState now,
                                                          CallProgressPropertyList *list)
{
    if (before == now)
    {
        return S_OK;
    }

    VideoButtonAction action = VideoButtonAction::Hide;
    if (IsVideoCall())
    {
        switch (now)
        {
        case CallStateNone:
        case CallStateActive:
            //
            // A call that was just taken while the phone is held sideways starts with nothing but the picture
            //
            if (before != CallStateDialing || !IsLandscape() || IsVideoInterrupted())
            {
                action = VideoButtonAction::Refresh;
            }
            break;
        case CallStateDialing:
            action = VideoButtonAction::Show;
            break;
        case CallStateHeld:
            action = VideoButtonAction::Pin;
            break;
        case CallStateEnded:
            break;
        default:
            return S_OK;
        }
    }
    HRESULT hr = UpdateVideoButtons(action, list);
    return FAILED(hr) ? hr : S_OK;
}

HRESULT CallProgressPresenter::UpdateVideoButtonsForChange(CallInfoChange change, CallProgressPropertyList *list)
{
    VideoButtonAction action;
    switch (change)
    {
    case CallChangedKind:
        action = IsVideoCall() ? VideoButtonAction::Show : VideoButtonAction::Hide;
        break;
    case CallChangedHold:
    case CallChangedVideoPrecondition:
    case CallChangedVideoCapability2:
    case CallChangedVideoCapability4:
    case CallChangedVideoCapability8:
        action = VideoButtonAction::Refresh;
        break;
    default:
        return S_OK;
    }
    HRESULT hr = UpdateVideoButtons(action, list);
    return FAILED(hr) ? hr : S_OK;
}

//
// A bad picture for some time: first a hint, then the picture of this side is dropped
//
HRESULT CallProgressPresenter::UpdateLowQuality()
{
    DWORD quality = 0;
    if (m_agent != nullptr && m_agent->IsStarted())
    {
        quality = m_agent->GetQuality(VideoSourceRemote);
    }

    bool isLow = m_isVisible && m_call->GetState() == CallStateActive && quality == QualityLow;
    if (!isLow && m_call->GetState() == CallStateActive && m_lowQuality == LowQuality::DropVideo)
    {
        return S_OK;
    }
    if (isLow == (m_lowQualityTimer != nullptr))
    {
        return S_OK;
    }

    if (m_lowQuality != LowQuality::None)
    {
        m_lowQuality = LowQuality::None;
        Notify(Property::CallStateDescription);
    }
    HRESULT hr;
    if (isLow)
    {
        hr = StartLowQualityTimer();
    }
    else
    {
        StopLowQualityTimer();
        hr = UpdateVideoButtons(VideoButtonAction::Refresh);
    }
    return FAILED(hr) ? hr : S_OK;
}

HRESULT CallProgressPresenter::OnLowQualityTimer()
{
    ScopedLock lock(m_lock);
    StopTimer(&m_lowQualityTimer);

    HRESULT hr = S_OK;
    VideoButtonAction action = VideoButtonAction::Pin;
    switch (m_lowQuality)
    {
    case LowQuality::None:
        m_lowQuality = LowQuality::Warning;
        Notify(Property::CallStateDescription);
        if (m_lowQualityTimeout / 2 != 0)
        {
            hr = StartTimer(&m_lowQualityTimer, m_lowQualityTimeout / 2);
        }
        break;

    case LowQuality::Warning:
        m_lowQuality = LowQuality::DropVideo;
        Notify(Property::CallStateDescription);
        if (m_call->CanDropVideo())
        {
            hr = m_call->DropVideo();
        }
        if (SUCCEEDED(hr))
        {
            hr = StartTimer(&m_lowQualityTimer, LowQualityHintTime);
        }
        break;

    case LowQuality::DropVideo:
        m_lowQuality = LowQuality::None;
        Notify(Property::CallStateDescription);
        action = VideoButtonAction::Refresh;
        break;

    default:
        Expect(false);
        return S_OK;
    }
    if (FAILED(hr))
    {
        return hr;
    }
    UpdateVideoButtons(action);
    return S_OK;
}

void CallProgressPresenter::HandleVideoCallChange(VideoCallChange change)
{
    ScopedLock lock(m_lock);
    if (m_agent == nullptr)
    {
        return;
    }
    if (change == VideoCallChangedRemoteQuality)
    {
        UpdateLowQuality();
    }
    else
    {
        Expect(change >= VideoCallChangedVisibility && change < VideoCallChangedRemoteQuality);
    }
}

HRESULT CallProgressPresenter::HandleVideoQuestionChange(VideoRequestProperty property)
{
    ScopedLock lock(m_lock);
    if (property != VideoRequestProperty::IsVisible)
    {
        bool isKnown = property <= VideoRequestProperty::IsConfirmationToo;
        Expect(isKnown);
        return isKnown ? S_OK : E_INVALIDARG;
    }

    Notify(Property::DimActiveCall);
    Notify(Property::ReminderPanelVisible);
    HRESULT hr = NotifyKeypad();
    if (SUCCEEDED(hr))
    {
        hr = WriteProgressState();
    }
    return FAILED(hr) ? hr : S_OK;
}

//
// What the window says about the request of this side for video. The result goes away after two seconds.
//
HRESULT CallProgressPresenter::SetTransitionText(TransitionText text)
{
    ScopedLock lock(m_lock);
    if (m_transitionText == text)
    {
        return S_OK;
    }

    //
    // CallProgressPresenter: Video transition text changed
    //
    m_transitionText = text;
    Notify(Property::CallStateDescription);
    Notify(Property::OperatorBrandingTextVisible);
    if (text != TransitionText::None)
    {
        StartTransitionTextTimer(text == TransitionText::Requested ? m_transitionTimeout : TransitionResultTime);
    }
    else
    {
        StopTransitionTextTimer();
    }
    return S_OK;
}

HRESULT CallProgressPresenter::UpdateTransitionText()
{
    ScopedLock lock(m_lock);
    TransitionText text = TransitionText::None;
    DWORD request = m_call->GetVideoRequest();
    if (request == VideoRequestFromThisSide)
    {
        text = TransitionText::Requested;
    }
    else if (request != 0)
    {
        if (request != VideoRequestFromOtherSide && request != VideoRequest3)
        {
            Expect(false);
            return S_OK;
        }
    }
    else if (m_transitionText == TransitionText::Requested)
    {
        //
        // The request is over. If the timer still runs, it was not for the time.
        //
        if (m_call->GetVideoRequestResult() == VideoRequestDeclined)
        {
            text = TransitionText::Declined;
        }
        else if (!m_call->IsUnblockedVideoCall())
        {
            text = m_transitionTextTimer != nullptr ? TransitionText::Failed : TransitionText::TimedOut;
        }
    }
    else
    {
        if (m_transitionText == TransitionText::None)
        {
            return S_OK;
        }
        if (m_transitionText > TransitionText::Failed)
        {
            Expect(false);
            return S_OK;
        }
    }
    SetTransitionText(text);
    return S_OK;
}

//
// The other side asks for video: a sound, twice, and a limited time for the answer
//
HRESULT CallProgressPresenter::UpdateTransition()
{
    ScopedLock lock(m_lock);
    if (m_call->GetVideoRequest() == VideoRequestFromOtherSide)
    {
        if (m_isTransitionStarted)
        {
            return S_OK;
        }
        HRESULT hr = StartTransitionTimer();
        if (FAILED(hr))
        {
            return hr;
        }
        m_tonesLeft = TransitionToneCount;
        hr = PlayTransitionTone();
        if (FAILED(hr))
        {
            return hr;
        }
        m_isTransitionStarted = TRUE;
        return S_OK;
    }

    StopTransitionTimer();
    m_isTransitionStarted = FALSE;
    if (m_tonesLeft > 0)
    {
        m_soundPlayer->Stop();
        StopTones();
    }
    return S_OK;
}

HRESULT CallProgressPresenter::PlayTransitionTone()
{
    ScopedLock lock(m_lock);
    if (!m_isIncomingCallVisible)
    {
        HRESULT hr = m_soundPlayer->PlayEvent(TransitionSound);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    HRESULT hr = StartToneTimer();
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP CallProgressPresenter::UpgradeToVideo()
{
    ScopedLock lock(m_lock);
    GUID line = {};
    HRESULT hr = PhoneGetPreferredCallUpgradeLine(&line);
    if (FAILED(hr))
    {
        return hr;
    }
    if (line != GUID_NULL)
    {
        hr = m_call->InitiateUpgrade();
        return FAILED(hr) ? hr : S_OK;
    }

    //
    // No app can do it. The questions wait for the user, so they need another thread.
    //
    DWORD isStoreDisabled = FALSE;
    {
        std::unique_ptr<ShellSettings> settings(new (std::nothrow) ShellSettings());
        if (settings == nullptr)
        {
            return E_OUTOFMEMORY;
        }
        hr = settings->Start();
        if (FAILED(hr))
        {
            return hr;
        }
        settings->DisableVideoUpgradeStoreNavigation.Get(&isStoreDisabled);
    }
    if (isStoreDisabled)
    {
        hr = PostCall(m_workQueue.Get(),
                      [self = ComPtr<CallProgressPresenter>(this)] { self->ReportNoVideoApplication(); });
    }
    else
    {
        BOOL canUseSpeaker = CanTurnSpeakerOnForVideo();
        hr = PostCall(m_workQueue.Get(), [self = ComPtr<CallProgressPresenter>(this), canUseSpeaker]
        {
            self->OfferVideoApplications(canUseSpeaker);
        });
    }
    return FAILED(hr) ? hr : S_OK;
}

//
// Asks whether to look for a video app in the store. The call goes on, on the speaker if possible.
//
HRESULT CallProgressPresenter::OfferVideoApplications(BOOL canUseSpeaker)
{
    DialogInfo info;
    HRESULT hr;
    if (FAILED(hr = LoadResourceText(L"IDS_NAVIGATE_STORE_ARD_TITLE", &info.Title)) ||
        FAILED(hr = LoadResourceText(canUseSpeaker ? L"IDS_NAVIGATE_STORE_ARD_BODY_SPEAKERPHONE"
                                                   : L"IDS_NAVIGATE_STORE_ARD_BODY_NO_SPEAKERPHONE", &info.Body)) ||
        FAILED(hr = AddButton(L"IDS_NAVIGATE_STORE_ARD_YES", &info)) ||
        FAILED(hr = AddButton(L"IDS_NAVIGATE_STORE_ARD_NO", &info)))
    {
        return hr;
    }
    info.Timeout = 0;

    ComPtr<ISystemDialog> dialog;
    hr = MakeDialog(info, &dialog);
    if (FAILED(hr))
    {
        return hr;
    }
    DialogOnScreen onScreen(m_dialogLock, m_storeDialog, dialog.Get());
    DialogResult result;
    hr = dialog->ShowAndWait(&result);
    if (FAILED(hr))
    {
        return hr;
    }
    if (result.Reason == 0 && result.Button == 0)
    {
        hr = LaunchUri(StoreUri);
        if (FAILED(hr))
        {
            return hr;
        }
        PostCall(m_dispatcher.Get(), [self = ComPtr<CallProgressPresenter>(this)] { self->Hide(); });
        PostCall(m_dispatcher.Get(), [self = ComPtr<CallProgressPresenter>(this)] { self->TurnSpeakerOnForVideo(); });
    }
    return S_OK;
}

HRESULT CallProgressPresenter::ReportNoVideoApplication()
{
    DialogInfo info;
    HRESULT hr;
    if (FAILED(hr = LoadResourceText(L"IDS_NO_VIDEO_APP_ARD_TITLE", &info.Title)) ||
        FAILED(hr = LoadResourceText(L"IDS_NO_VIDEO_APP_ARD_BODY", &info.Body)) ||
        FAILED(hr = AddButton(L"IDS_NO_VIDEO_APP_ARD_CLOSE", &info)))
    {
        return hr;
    }
    info.Timeout = 0;

    ComPtr<ISystemDialog> dialog;
    hr = MakeDialog(info, &dialog);
    if (FAILED(hr))
    {
        return hr;
    }
    DialogOnScreen onScreen(m_dialogLock, m_noApplicationDialog, dialog.Get());
    DialogResult result;
    hr = dialog->ShowAndWait(&result);
    return FAILED(hr) ? hr : S_OK;
}

BOOL CallProgressPresenter::CanTurnSpeakerOnForVideo()
{
    ScopedLock lock(m_lock);
    return m_call->GetWiredHeadsetState() == 0 && !m_call->CanTurnBluetoothOff();
}

void CallProgressPresenter::TurnSpeakerOnForVideo()
{
    ScopedLock lock(m_lock);
    if (CanTurnSpeakerOnForVideo())
    {
        PhoneSetSpeaker(TRUE);
    }
}
