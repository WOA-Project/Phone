/*++

Module Name:

    CallProgressPresenterEvents.cpp

Abstract:

    The window of a call in progress: what the call, the agent and the lists report, and what the page
    has to read again after it

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <new>
#include "CallProgressPresenterObject.h"

using namespace Microsoft::WRL;

typedef CallProgressProperty Property;

namespace
{
HRESULT AddTo(CallProgressPropertyList *list, std::initializer_list<CallProgressProperty> properties)
{
    return list->Add(properties) ? S_OK : E_OUTOFMEMORY;
}
}

IFACEMETHODIMP CallProgressPresenter::Advise(ICallProgressPresenterEvents *events)
{
    ScopedLock lock(m_lock);
    return m_events.Add(events);
}

IFACEMETHODIMP CallProgressPresenter::Unadvise(ICallProgressPresenterEvents *events)
{
    ScopedLock lock(m_lock);
    return m_events.Remove(events);
}

IFACEMETHODIMP CallProgressPresenter::AddEvents(ICallProgressViewEvents *events)
{
    ScopedLock lock(m_lock);
    return m_viewEvents.Add(events);
}

IFACEMETHODIMP CallProgressPresenter::RemoveEvents(ICallProgressViewEvents *events)
{
    ScopedLock lock(m_lock);
    return m_viewEvents.Remove(events);
}

IFACEMETHODIMP CallProgressPresenter::AddEvents(IRealTimeTextViewEvents *events)
{
    ScopedLock lock(m_lock);
    return m_textEvents.Add(events);
}

IFACEMETHODIMP CallProgressPresenter::RemoveEvents(IRealTimeTextViewEvents *events)
{
    ScopedLock lock(m_lock);
    return m_textEvents.Remove(events);
}

//
// The original ends the process if there is no memory for the copy of the list
//
void CallProgressPresenter::Notify(CallProgressProperty property)
{
    HRESULT hr = SendToAll(m_lock, m_viewEvents,
                           [property](ICallProgressViewEvents *events) { events->OnPropertyChanged(property); });
    FailFastUnless(SUCCEEDED(hr));
}

void CallProgressPresenter::Notify(const CallProgressPropertyList &list)
{
    for (CallProgressProperty property : list)
    {
        Notify(property);
    }
}

HRESULT CallProgressPresenter::NotifyHidden()
{
    return SendToAll(m_lock, m_events, [](ICallProgressPresenterEvents *events) { events->OnProgressHidden(); });
}

HRESULT CallProgressPresenter::NotifyOrientation()
{
    ScopedLock lock(m_lock);
    DWORD orientation = GetOrientation();
    return SendToAll(m_lock, m_events, [orientation](ICallProgressPresenterEvents *events)
    {
        events->OnOrientationChanged(orientation);
    });
}

HRESULT CallProgressPresenter::NotifyTextSent(IRealTimeTextViewEvents *sender)
{
    return SendToAll(m_lock, m_textEvents, [sender](IRealTimeTextViewEvents *events)
    {
        if (events != sender)
        {
            events->OnTextSent();
        }
    });
}

IFACEMETHODIMP CallProgressPresenter::OnCallInfoChanged(ICallInfoItem *item, CallInfoChange change)
{
    PostCall(m_dispatcher.Get(),
             [self = ComPtr<CallProgressPresenter>(this), call = ComPtr<ICallInfoItem>(item), change]
             {
                 self->HandleCallChange(call.Get(), change);
             });
    return S_OK;
}

IFACEMETHODIMP CallProgressPresenter::OnVideoCallChanged(VideoCallChange change)
{
    PostCall(m_dispatcher.Get(), [self = ComPtr<CallProgressPresenter>(this), change]
    {
        self->HandleVideoCallChange(change);
    });
    return S_OK;
}

IFACEMETHODIMP CallProgressPresenter::OnPropertyChanged(VideoRequestProperty property)
{
    PostCall(m_dispatcher.Get(), [self = ComPtr<CallProgressPresenter>(this), property]
    {
        self->HandleVideoQuestionChange(property);
    });
    return S_OK;
}

void CallProgressPresenter::HandleCallChange(ICallInfoItem *item, CallInfoChange change)
{
    ScopedLock lock(m_lock);
    if (m_call.Get() != item)
    {
        return;
    }

    CallProgressPropertyList list;
    if (!CollectCallChange(item, change, &list))
    {
        return;
    }
    Notify(list);
    if (change == CallChangedHold)
    {
        UpdateKeypadTimer();
    }
}

//
// Does what the change needs and collects what the page has to read again. False: it is told nothing.
//
bool CallProgressPresenter::CollectCallChange(ICallInfoItem *item, CallInfoChange change,
                                              CallProgressPropertyList *list)
{
    switch (static_cast<int>(change))
    {
    case CallChangedEverything:
        if (!list->Add({ Property::EverythingOfNewCall }))
        {
            return false;
        }
        ReadCallState();
        return true;

    case CallChangedDisplayName:
        return list->Add({ Property::CallIdentifier });

    case CallChangedNumber:
    case 5:
    case CallChangedNameFromNumber:
    case CallChangedNumberLocation:
        return list->Add({ Property::PhoneNumber, Property::PhoneNumberVisible, Property::NumberMethodSeparatorVisible });

    case CallChangedNumberLabel:
        return list->Add({ Property::MethodDescription, Property::MethodDescriptionVisible,
                           Property::NumberMethodSeparatorVisible });

    case CallChangedState:
        return SUCCEEDED(CollectStateChange(list)) && SUCCEEDED(VibrateIfAnswered(item));

    case CallChangedPicture:
        return list->Add({ Property::CallEnded, Property::ContactImageVisible });

    case CallChangedStartTime:
        return list->Add({ Property::CallDuration });

    case CallChangedParticipants:
        if (m_picker->IsShown())
        {
            RefreshPicker(m_pickerUse);
        }
        if (m_listModel->IsShown())
        {
            RefreshListModel();
        }
        return list->Add({ Property::ConferenceMemberIdentifiers, Property::ConferenceMemberIdentifiersVisible });

    case CallChangedBrandingText:
    case CallChangedAudioCodec:
        return list->Add({ Property::OperatorBrandingText, Property::OperatorBrandingTextVisible });

    case CallChangedForwarded:
        return list->Add({ Property::ForwardIndicatorVisible, Property::PhoneNumber, Property::PhoneNumberVisible,
                           Property::NumberMethodSeparatorVisible });

    case CallChangedFlagBit7:
        return list->Add({ Property::AssistedDialingLinkVisible });

    case CallChangedForwardedFrom:
        return list->Add({ Property::ForwardNumber, Property::PhoneNumber, Property::PhoneNumberVisible,
                           Property::NumberMethodSeparatorVisible });

    case CallChangedKind:
        return SUCCEEDED(UpdateVideoCallPresenter()) && SUCCEEDED(UpdateVideoButtonsForChange(change, list)) &&
               list->Add({ Property::VideoCall, Property::ContactImageVisible, Property::VideoLayout }) &&
               SUCCEEDED(NotifyOrientation());

    case CallChangedConferenceUpdated:
        if (FAILED(ReadRealTimeTextState()) || !list->Add({ Property::CallRealTimeTextStateDescription }))
        {
            return false;
        }
        __fallthrough;

    case CallChangedKindAgain:
        if (FAILED(PlayRealTimeTextSound()))
        {
            return false;
        }
        RememberKind();
        __fallthrough;

    case CallChangedUpgradeToRealTimeText:
    case CallChangedDowngradeFromRealTimeText:
        return list->Add({ Property::RealTimeTextCall, Property::RealTimeTextButtonEnabled,
                           Property::RealTimeTextButtonVisible, Property::RealTimeTextButtonSelected,
                           Property::RealTimeTextChatButtonEnabled, Property::RealTimeTextChatButtonVisible,
                           Property::RealTimeTextProperty92, Property::RealTimeTextProperty93,
                           Property::RealTimeTextProperty94, Property::RealTimeTextProperty95,
                           Property::RealTimeTextProperty96, Property::RealTimeTextProperty97,
                           Property::VideoButtonVisible, Property::VideoButtonText, Property::VideoButtonEnabled,
                           Property::CallStateDescription });

    case CallChangedValue6584:
        return list->Add({ Property::RealTimeTextButtonEnabled });

    case CallChangedHoldSupport:
        return SUCCEEDED(AddHoldPlace(list));

    case CallChangedDial:
        return list->Add({ Property::AddCallButtonEnabled });

    case CallChangedEnd:
        if (!list->Add({ Property::SpeakerButtonEnabled, Property::SpeakerButtonSelected }) || FAILED(NotifyKeypad()))
        {
            return false;
        }
        UpdateVideoQuestion();
        return true;

    case CallChangedSpeaker:
        //
        // CallProgressPresenter: Speaker state changed
        //
        m_isSpeakerOn = m_call->CanTurnSpeakerOff() && m_call->CanEnd();
        return list->Add({ Property::SpeakerButtonEnabled, Property::SpeakerButtonSelected,
                           Property::SpeakerButtonVisible, Property::CallStateDescription });

    case CallChangedMute:
        m_isMuted = m_call->CanUnmute();
        return list->Add({ Property::MuteButtonEnabled, Property::MuteButtonSelected, Property::MuteButtonVisible,
                           Property::CallStateDescription });

    case CallChangedHold:
        m_isHoldSelected = m_call->CanResume();
        if (FAILED(AddHoldPlace(list)) ||
            !list->Add({ Property::HoldButtonEnabled, Property::HoldButtonSelected, Property::CallStateDescription }) ||
            FAILED(UpdateVideoButtonsForChange(change, list)))
        {
            return false;
        }
        return !IsVideoCall() || list->Add({ Property::Property76, Property::Property72 });

    case CallChangedMerge:
        return SUCCEEDED(AddHoldPlace(list)) && list->Add({ Property::ConferenceButtonEnabled });

    case CallChangedFlash:
        return SUCCEEDED(AddHoldPlace(list)) && list->Add({ Property::FlashButtonEnabled });

    case CallChangedBluetooth:
        m_isBluetoothOn = m_call->CanTurnBluetoothOff();
        return list->Add({ Property::BluetoothButtonEnabled, Property::BluetoothButtonSelected });

    case CallChangedPrivate:
        return SUCCEEDED(AddVideoPlace(list)) && list->Add({ Property::PrivateButtonEnabled });

    case CallChangedDtmfWait:
        return SUCCEEDED(AddVideoPlace(list)) && list->Add({ Property::SendButtonEnabled });

    case CallChangedDropFromConference:
        return SUCCEEDED(AddHoldPlace(list)) && SUCCEEDED(AddVideoPlace(list)) &&
               list->Add({ Property::DropFromConferenceButtonEnabled });

    case CallChangedUpgradeState:
        if (!list->Add({ Property::HoldButtonEnabled, Property::AddCallButtonEnabled, Property::VideoButtonEnabled,
                         Property::WaitCursorVisible, Property::DimActiveCall }))
        {
            return false;
        }
        UpdateVideoQuestion();
        return true;

    case CallChangedText3844:
        return list->Add({ Property::ReminderText, Property::ReminderPanelVisible });

    case CallChangedVideoPrecondition:
    case CallChangedVideoCapability8:
        return SUCCEEDED(UpdateVideoButtonsForChange(change, list)) &&
               list->Add({ Property::Property76, Property::CallStateDescription });

    case CallChangedAddVideo:
        return list->Add({ Property::Property79 });

    case CallChangedDropVideo:
        return list->Add({ Property::Property74 });

    case CallChangedVideoCapability2:
    case CallChangedVideoCapability4:
        return SUCCEEDED(UpdateVideoButtonsForChange(change, list)) && list->Add({ Property::Property76 });

    case CallChangedVideoRequest:
        //
        // CallProgressPresenter: Video call transition
        //
        if (!list->Add({ Property::HoldButtonEnabled }))
        {
            return false;
        }
        UpdateTransition();
        UpdateTransitionText();
        UpdateVideoQuestion();
        return true;

    case CallChangedValue3800:
        return SUCCEEDED(AddVideoPlace(list));

    case CallChangedStartRecording:
    case CallChangedPauseRecording:
        return list->Add({ Property::RecordButtonEnabled, Property::RecordButtonSelected, Property::CallDuration });

    case CallChangedTransfer:
        return list->Add({ Property::ExplicitCallTransferButtonEnabled });

    case CallChangedTransferState:
        return list->Add({ Property::CallTransferStateDescription, Property::CallStateDescription });

    case CallChangedReceivedText:
        return list->Add({ Property::ReceivedText });

    case CallChangedRemoteHold:
        return list->Add({ Property::CallStateDescription });

    default:
        return true;
    }
}

//
// The state of the call is another one, or the call itself is
//
HRESULT CallProgressPresenter::CollectStateChange(CallProgressPropertyList *list)
{
    if (IsNotEnded())
    {
        StopDismissTimer();
    }
    else
    {
        m_hadDtmfWait = FALSE;
        m_isChatCardVisible = true;
        m_isSpeakerBlocked = FALSE;
        m_lastKind = NoKind;
        UpdateDurationTimer();
        StartDismissTimer();
        ClearRealTimeTextState();
        if (m_cameraPicker->IsShown())
        {
            HideCameraPicker();
        }
        if (m_picker->IsShown())
        {
            HidePicker();
        }
        if (m_listModel->IsShown())
        {
            HideListModel();
        }
    }
    UpdateKeypadTimer();

    if (!list->Add({ Property::CallIdentifier, Property::KeypadVisible, Property::ButtonGridVisible,
                     Property::KeypadToggleButtonEnabled, Property::CallStateDescription, Property::CallDuration,
                     Property::CallDurationVisible, Property::VideoButtonEnabled, Property::CallState,
                     Property::RealTimeTextCall, Property::RealTimeTextChatButtonEnabled,
                     Property::RealTimeTextChatButtonVisible, Property::RealTimeTextProperty92,
                     Property::RealTimeTextProperty93, Property::RealTimeTextProperty94,
                     Property::RealTimeTextProperty95, Property::RealTimeTextProperty96,
                     Property::RealTimeTextProperty97, Property::RealTimeTextButtonVisible,
                     Property::RealTimeTextButtonEnabled, Property::RealTimeTextButtonSelected,
                     Property::CallRealTimeTextStateDescription }))
    {
        return E_OUTOFMEMORY;
    }
    if (IsRealTimeTextCall() && IsActive() &&
        !list->Add({ Property::RealTimeTextChatCardVisible, Property::RealTimeTextProperty101,
                     Property::RealTimeTextProperty102 }))
    {
        return E_OUTOFMEMORY;
    }
    if (m_call->GetEndReason() == CallProgressReasonDropped &&
        !list->Add({ Property::WiFiCallDisconnectErrorText, Property::WiFiCallDisconnectErrorTextVisible }))
    {
        return E_OUTOFMEMORY;
    }

    HRESULT hr = AddVideoPlace(list);
    if (FAILED(hr))
    {
        return hr;
    }
    if (IsVideoCall() && !list->Add({ Property::Property76, Property::ContactImageVisible, Property::DimActiveCall,
                                      Property::Property72 }))
    {
        return E_OUTOFMEMORY;
    }

    if (m_picker->IsShown())
    {
        RefreshPicker(m_pickerUse);
    }
    if (m_listModel->IsShown())
    {
        RefreshListModel();
    }
    UpdateLowQuality();

    PhoneCallState state = m_call->GetState();
    UpdateVideoButtonsForState(m_lastState, state, list);
    m_lastState = state;
    RememberKind();
    return S_OK;
}

//
// A short vibration when the other side takes an outgoing call. Networks of technology 1 do not say
// when that is.
//
HRESULT CallProgressPresenter::VibrateIfAnswered(ICallInfoItem *item)
{
    const int technologyWithoutAnswer = 1;

    if (!item->IsOutgoing() || item->GetState() != CallStateActive)
    {
        return S_OK;
    }

    DWORD vibrate = FALSE;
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
        settings->EnableAnswerVibrate.Get(&vibrate);
    }
    if (!vibrate)
    {
        return S_OK;
    }

    PhoneLineServiceInfo service = {};
    GUID line = m_call->GetLine();
    PhoneGetProviderLineServiceInfo(&line, &service);
    if (service.Technology != technologyWithoutAnswer)
    {
        PostCall(m_workQueue.Get(), [self = ComPtr<CallProgressPresenter>(this)] { Vibrate(); });
    }
    return S_OK;
}

//
// Hold, flash, conference and drop share a place
//
HRESULT CallProgressPresenter::AddHoldPlace(CallProgressPropertyList *list)
{
    return AddTo(list, { Property::ConferenceButtonVisible, Property::DropFromConferenceButtonVisible,
                         Property::FlashButtonVisible, Property::HoldButtonVisible });
}

//
// Send, private, drop, video, add video and the text panel share another one
//
HRESULT CallProgressPresenter::AddVideoPlace(CallProgressPropertyList *list)
{
    return AddTo(list, { Property::SendButtonVisible, Property::PrivateButtonVisible,
                         Property::DropFromConferenceButtonVisible, Property::VideoButtonVisible, Property::Property78,
                         Property::RealTimeTextChatButtonVisible });
}

void CallProgressPresenter::NotifyVideoPlace()
{
    CallProgressPropertyList list;
    AddVideoPlace(&list);
    Notify(list);
}

HRESULT CallProgressPresenter::AddKeypad(CallProgressPropertyList *list)
{
    return AddTo(list, { Property::EndCallButtonEnabled, Property::ButtonGridVisible, Property::KeypadVisible });
}

HRESULT CallProgressPresenter::NotifyKeypad()
{
    CallProgressPropertyList list;
    HRESULT hr = AddKeypad(&list);
    if (FAILED(hr))
    {
        return hr;
    }
    Notify(list);
    return S_OK;
}

HRESULT CallProgressPresenter::AddVideoButtons(CallProgressPropertyList *list)
{
    return AddTo(list, { Property::VideoButtonsVisible, Property::VideoButtonsPinned, Property::Property80,
                         Property::RecordButtonVisible });
}

HRESULT CallProgressPresenter::NotifyVideoButtons()
{
    CallProgressPropertyList list;
    HRESULT hr = AddVideoButtons(&list);
    if (FAILED(hr))
    {
        return hr;
    }
    Notify(list);
    return S_OK;
}
