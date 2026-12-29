/*++

Module Name:

    ControllerIncoming.cpp

Abstract:

    Calls that ring: the ringtone, the window, its buttons, and the replies and reminders for a call
    that nobody wants to answer.

Environment:

    User mode, ARM64

--*/

#include "ControllerObject.h"
#include "ResourceText.h"
#include "VideoCallAgent.h"

using namespace Microsoft::WRL;

namespace
{
const int Technology4 = 4;                              // of ICallInfoItem::GetTechnology
const DWORD RecordingState3 = 3;                        // of ICallInfoItem::GetRecordingState

const DWORD ReplySentNoticeTime = 3000;

//
// The list that PhoneUtil.dll gives: a ring with the texts between begin and end
//
struct PresetMessageNode
{
    PresetMessageNode *Next;
    PresetMessageNode *Previous;
    PCWSTR Begin;
    PCWSTR End;
};

struct PresetMessages
{
    PresetMessageNode *Next;
    PresetMessageNode *Previous;
    size_t Count;
};

HRESULT CopyPresetMessages(const PresetMessages *messages, TextList *copy)
{
    const PresetMessageNode *end = reinterpret_cast<const PresetMessageNode*>(messages);
    for (const PresetMessageNode *node = messages->Next; node != end; node = node->Next)
    {
        Text text;
        if (!text.Assign(node->Begin, node->End - node->Begin) || !copy->Append(text))
        {
            return E_OUTOFMEMORY;
        }
    }
    return S_OK;
}
}

//
// PhoneUtil.dll
//
extern "C" HRESULT STDAPICALLTYPE GetTextReplyPresetMessages(PresetMessages **messages);
extern "C" void STDAPICALLTYPE FreeTextReplyPresetMessages(PresetMessages *messages);

//
// If there is no ringtone the window comes all the same
//
HRESULT Controller::StartRinging(ICallInfoItem *call, ICallInfoItem *current)
{
    if (FAILED(StartRingtone(call, current)))
    {
        HRESULT hr = HandleRingingStarted(call);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

HRESULT Controller::StartRingtone(ICallInfoItem *call, ICallInfoItem *current)
{
    HRESULT hr = m_ringtoneManager == nullptr ? CreateRingtone(call, current) : m_ringtoneManager->Ring(call);
    return FAILED(hr) ? hr : S_OK;
}

HRESULT Controller::CreateRingtone(ICallInfoItem *call, ICallInfoItem *current)
{
    HRESULT hr = CreateRingtoneManager(call, current, m_dispatcher.Get(), &m_ringtoneManager);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = m_ringtoneManager->Advise(this);
    if (FAILED(hr))
    {
        m_ringtoneManager->Shutdown();
        m_ringtoneManager.Reset();
        return hr;
    }
    return S_OK;
}

HRESULT Controller::StopRinging()
{
    ScopedLock lock(m_lock);
    if (m_ringtoneManager != nullptr)
    {
        m_ringtoneManager->Stop();
        m_ringtoneManager->Unadvise(this);
        m_ringtoneManager->Shutdown();
        m_ringtoneManager.Reset();
    }
    return S_OK;
}

HRESULT Controller::OnRingingStarted(ICallInfoItem *call)
{
    ComPtr<Controller> self = this;
    CallPointer ringingCall = call;
    PostCall(m_dispatcher.Get(), [self, ringingCall] { self->HandleRingingStarted(ringingCall.Get()); });
    return S_OK;
}

HRESULT Controller::HandleRingingStarted(ICallInfoItem *call)
{
    ScopedLock lock(m_lock);
    if (!InRoster(call))
    {
        return S_FALSE;
    }
    bool hasEnded = m_current != nullptr && m_current->GetState() == CallStateEnded;

    DWORD turnOnScreen = 1;
    m_shellSettings->TurnOnScreen.Get(&turnOnScreen);
    if (turnOnScreen != 0)
    {
        TurnScreenOn();
    }
    if (hasEnded)
    {
        m_progress->Hide();
    }

    return ShowIncoming(call, FALSE);
}

HRESULT Controller::ShowIncoming(ICallInfoItem *call, BOOL isUpdate)
{
    CallPointer keep = call;
    if (!InRoster(call)) return S_FALSE;
    if (!isUpdate || m_shownIncoming.Get() != call)
    {
        const HRESULT result = RetirePickers();
        if (FAILED(result)) return result;
    }
    if (!InRoster(call)) return S_FALSE;
    const auto version = m_pickerVersion;
    IncomingCallInfo info;
    HRESULT hr = FillIncomingInfo(call, &info);
    if (FAILED(hr))
    {
        return hr;
    }

    if (!InRoster(call) || version != m_pickerVersion) return S_FALSE;
    m_shownIncoming = call;
    ComPtr<IVideoCallAgent> agent;
    m_monitor->GetVideoCallAgent(call, &agent);
    if (m_shownIncoming.Get() != call || !InRoster(call)) return S_FALSE;
    m_progress->SetIncomingCallVisible(TRUE);
    if (m_shownIncoming.Get() != call || !InRoster(call)) return S_FALSE;
    hr = m_incoming->Show(&info, isUpdate, agent.Get());
    if (FAILED(hr))
    {
        if (m_shownIncoming.Get() == call)
        {
            m_shownIncoming.Reset();
            RetirePickers();
        }
        return hr;
    }
    UpdateForegroundLine();
    m_displayOfTap = 0;
    return S_OK;
}

HRESULT Controller::RefreshIncoming()
{
    ScopedLock lock(m_lock);
    CallPointer call = m_shownIncoming;
    const auto version = m_pickerVersion;
    if (!Showing(call.Get(), version)) return S_FALSE;
    IncomingCallInfo info;
    HRESULT hr = FillIncomingInfo(call.Get(), &info);
    if (FAILED(hr))
    {
        return hr;
    }
    ComPtr<IVideoCallAgent> agent;
    m_monitor->GetVideoCallAgent(call.Get(), &agent);
    if (!Showing(call.Get(), version)) return S_FALSE;
    hr = m_incoming->Show(&info, FALSE, agent.Get());
    return FAILED(hr) ? hr : S_OK;
}

HRESULT Controller::HideIncoming()
{
    ScopedLock lock(m_lock);
    CallPointer previous = m_shownIncoming;
    RetirePickers();
    if (m_shownIncoming != previous) return S_FALSE;
    StopRinging();
    HRESULT hr;
    if (FAILED(hr = m_incoming->Hide()) ||
        FAILED(hr = m_progress->SetIncomingCallVisible(FALSE)) ||
        FAILED(hr = UpdateMinimized()))
    {
        return hr;
    }
    if (m_shownIncoming == previous) m_shownIncoming.Reset();
    UpdateForegroundLine();
    return S_OK;
}

//
// A call that cannot be rejected goes on without a window. If a second one rings it is next.
//
HRESULT Controller::IgnoreIncoming()
{
    ScopedLock lock(m_lock);
    CallPointer call = m_shownIncoming;
    const auto version = m_pickerVersion;
    if (!Showing(call.Get(), version)) return S_FALSE;
    const BOOL reject = call->CanReject();
    if (!Showing(call.Get(), version)) return S_FALSE;
    HRESULT hr;
    if (reject)
    {
        hr = call->Reject();
    }
    else
    {
        call->RemoveListener(this);
        if (!Showing(call.Get(), version)) return S_FALSE;
        CallPointer next = call != m_firstIncoming ? m_firstIncoming : m_secondIncoming;
        hr = next != nullptr ? StartRinging(next.Get(), m_current.Get()) : HideIncoming();
    }
    return FAILED(hr) ? hr : S_OK;
}

HRESULT Controller::OnVisibilityChanged(BOOL visible)
{
    ScopedLock lock(m_lock);
    if (visible)
    {
        HRESULT hr = UpdateMinimized();
        if (FAILED(hr))
        {
            return hr;
        }
        HideWindows();
        UpdateForegroundLine();
    }
    return S_OK;
}

HRESULT Controller::OnAction(IncomingCallAction action, DWORD route)
{
    ScopedLock lock(m_lock);
    CallPointer call = m_shownIncoming;
    const auto version = m_pickerVersion;
    if (!Showing(call.Get(), version)) return S_FALSE;
    StopRinging();
    if (!Showing(call.Get(), version)) return S_FALSE;
    m_wasScreenOnBeforeCall = TRUE;

    HRESULT hr = S_OK;
    switch (action)
    {
    case IncomingCallAction::Answer:
        hr = call->Answer(FALSE, FALSE, route, FALSE);
        if (SUCCEEDED(hr) && !call->IsBlocked())
        {
            hr = UnlockForCall();
        }
        break;

    case IncomingCallAction::Ignore:
        hr = IgnoreIncoming();
        break;

    case IncomingCallAction::EndActiveAndAnswer:
        hr = call->EndActiveAndAnswer(0);
        if (SUCCEEDED(hr) && !call->IsBlocked())
        {
            hr = UnlockForCall();
        }
        break;

    case IncomingCallAction::AnswerWithVideo:
        //
        // The second argument is the video, whatever ICallInfoItem calls it
        //
        hr = call->Answer(FALSE, TRUE, route, FALSE);
        if (SUCCEEDED(hr))
        {
            CheckCamera(call.Get());
        }
        break;

    case IncomingCallAction::IgnoreWithText:
        hr = ShowTextReplies();
        break;

    case IncomingCallAction::IgnoreWithReminder:
        hr = ShowReminderTimes();
        break;

    case IncomingCallAction::AnswerRealTimeText:
        hr = call->AnswerRealTimeText(route, FALSE);
        break;

    case IncomingCallAction::AnswerAndRequestRealTimeText:
        hr = call->Answer(m_isTechnology4, FALSE, route, FALSE);
        break;
    }
    return FAILED(hr) ? hr : S_OK;
}

HRESULT Controller::UnlockForCall()
{
    return DismissLockScreen();
}

bool Controller::InRoster(ICallInfoItem *call)
{
    return !m_isShutDown && call &&
        Calling::InRoster(call, m_firstIncoming.Get(), m_secondIncoming.Get(),
                          call->GetState() == CallStateIncoming, m_isShutDown != FALSE);
}

bool Controller::Showing(ICallInfoItem *call, ULONGLONG version)
{
    return InRoster(call) && m_incoming->IsShown() && m_shownIncoming.Get() == call &&
           version == m_pickerVersion && !m_isShutDown;
}

HRESULT Controller::RetirePickers()
{
    // Hide can call back into the controller. Revoke both owners first.
    const auto version = ++m_pickerVersion;
    m_replyTarget.Reset();
    m_callForTextReply.Reset();
    m_callForReminder.Reset();
    HRESULT hr = m_textReply->Hide();
    if (version != m_pickerVersion) return E_ABORT;
    HRESULT times = m_remindMe->Hide();
    if (version != m_pickerVersion) return E_ABORT;
    return FAILED(hr) ? hr : times;
}

HRESULT Controller::ShowTextReplies()
{
    ScopedLock lock(m_lock);
    StopRinging();
    CallPointer call = m_shownIncoming;
    HRESULT hr = RetirePickers();
    if (FAILED(hr)) return hr;
    const auto version = m_pickerVersion;
    Calling::ReplyTarget opening;
    if (!opening.Read(call.Get(), true) || !Showing(call.Get(), version)) return S_FALSE;

    PresetMessages *messages = nullptr;
    hr = GetTextReplyPresetMessages(&messages);
    if (SUCCEEDED(hr))
    {
        TextList texts;
        if (messages != nullptr)
        {
            hr = CopyPresetMessages(messages, &texts);
        }
        if (SUCCEEDED(hr) && opening.Matches(call.Get(), true) && Showing(call.Get(), version))
        {
            // Show may synchronously request the custom composer.
            m_replyTarget.Swap(opening);
            m_callForTextReply = call;
            hr = m_textReply->Show(messages != nullptr ? &texts : nullptr);
            if (version == m_pickerVersion)
            {
                if (FAILED(hr)) RetirePickers();
                else UpdateCovered();
            }
        }
    }
    if (messages != nullptr)
    {
        FreeTextReplyPresetMessages(messages);
    }
    return hr;
}

HRESULT Controller::ShowReminderTimes()
{
    ScopedLock lock(m_lock);
    StopRinging();
    CallPointer call = m_shownIncoming;
    HRESULT hr = RetirePickers();
    if (FAILED(hr)) return hr;
    const auto version = m_pickerVersion;
    Calling::ReplyTarget opening;
    if (!opening.Read(call.Get(), false)) return S_FALSE;
    TextList times;
    hr = GetReminderTimes(&times);
    if (FAILED(hr)) return hr;
    if (!opening.Matches(call.Get(), false) || !Showing(call.Get(), version)) return S_FALSE;
    m_replyTarget.Swap(opening);
    m_callForReminder = call;
    hr = m_remindMe->Show(&times);
    if (version == m_pickerVersion)
    {
        if (FAILED(hr)) RetirePickers();
        else UpdateCovered();
    }
    return hr;
}

HRESULT Controller::OnSelected(PCWSTR text)
{
    return text ? CompletePicker(text, false) : E_INVALIDARG;
}

HRESULT Controller::OnCustom()
{
    return CompletePicker(nullptr, true);
}

HRESULT Controller::CompletePicker(PCWSTR text, bool custom)
{
    ScopedLock lock(m_lock);
    if (m_isShutDown || m_selecting) return S_FALSE;
    CallPointer call = m_shownIncoming;
    const auto version = m_pickerVersion;
    const auto reply = Calling::Selection(custom, call.Get(), m_callForTextReply.Get(), m_callForReminder.Get(),
                                           m_textReply->IsShown() != FALSE, m_remindMe->IsShown() != FALSE);
    m_selecting = true;
    auto current = [&]
    {
        return m_replyTarget.Matches(call.Get(), reply != Calling::Reply::Reminder) && Showing(call.Get(), version);
    };
    HRESULT hr = Calling::FinishSelection(reply, current,
        [&](Calling::Reply choice)
        {
            if (choice == Calling::Reply::Text) return SendReply(call.Get(), version, text);
            if (choice == Calling::Reply::Custom) return WriteOwnReply(call.Get(), version);
            return RemindMe(call.Get(), version, text);
        }, [this] { return IgnoreIncoming(); });
    m_selecting = false;
    return hr;
}

HRESULT Controller::OnHidden()
{
    ScopedLock lock(m_lock);
    if (m_isShutDown) return S_OK;
    if (m_callForTextReply && !m_textReply->IsShown())
    {
        ++m_pickerVersion;
        m_replyTarget.Reset();
        m_callForTextReply.Reset();
    }
    if (m_callForReminder && !m_remindMe->IsShown())
    {
        ++m_pickerVersion;
        m_replyTarget.Reset();
        m_callForReminder.Reset();
    }
    UpdateCovered();
    return S_OK;
}

HRESULT Controller::SendReply(ICallInfoItem *call, ULONGLONG version, PCWSTR text)
{
    Text number;
    HRESULT hr = call->GetNumber(&number);
    if (SUCCEEDED(hr))
    {
        GUID line = call->GetLine();
        if (!m_replyTarget.Address(line, number) || !m_replyTarget.Matches(call, true) ||
            !Showing(call, version)) return S_FALSE;
        hr = SendTextMessage(&line, number.Get(), text);
    }
    if (SUCCEEDED(hr) && Showing(call, version))
    {
        Text status;
        hr = LoadResourceText(L"IDS_TEXTREPLYPICKER_STATUS", &status);
        if (SUCCEEDED(hr) && Showing(call, version))
        {
            hr = m_notice->Show(status.Get(), ReplySentNoticeTime);
        }
    }
    return FAILED(hr) ? hr : S_OK;
}

HRESULT Controller::WriteOwnReply(ICallInfoItem *call, ULONGLONG version)
{
    Text number;
    HRESULT hr = call->GetNumber(&number);
    if (SUCCEEDED(hr))
    {
        GUID line = call->GetLine();
        if (!m_replyTarget.Address(line, number) || !m_replyTarget.Matches(call, true) ||
            !Showing(call, version)) return S_FALSE;
        hr = ComposeTextMessage(&line, number.Get());
    }
    return FAILED(hr) ? hr : S_OK;
}

HRESULT Controller::RemindMe(ICallInfoItem *call, ULONGLONG version, PCWSTR time)
{
    IncomingCallInfo info;
    HRESULT hr = FillIncomingInfo(call, &info);
    if (FAILED(hr))
    {
        return hr;
    }

    CallReminder reminder = {};
    if (!reminder.Number.Assign(info.Number) || !reminder.NumberLabel.Assign(info.NumberLabel) ||
        !reminder.Name.Assign(info.Name))
    {
        return E_OUTOFMEMORY;
    }
    reminder.Line = call->GetLine();
    if (!m_replyTarget.Address(reminder.Line, reminder.Number)) return S_FALSE;

    Text uri;
    if (FAILED(hr = SetReminderTime(time, &reminder)) ||
        FAILED(hr = GetReminderUri(&reminder, &uri)))
    {
        return hr;
    }
    if (!m_replyTarget.Matches(call, false) || !Showing(call, version)) return S_FALSE;
    hr = UnlockForCall();
    if (FAILED(hr)) return hr;
    return m_replyTarget.Matches(call, false) && Showing(call, version) ? LaunchUri(uri.Get()) : S_FALSE;
}

HRESULT Controller::OnNoticeTapped()
{
    ScopedLock lock(m_lock);
    HRESULT hr = m_notice->Hide();
    return FAILED(hr) ? hr : S_OK;
}

HRESULT Controller::OnNoticeHidden()
{
    return S_OK;
}

HRESULT Controller::OnProgressHidden()
{
    ScopedLock lock(m_lock);
    UpdateProximity();
    UpdateMinimized();
    UpdateForegroundLine();
    return S_OK;
}

HRESULT Controller::OnOrientationChanged(DWORD orientation)
{
    ScopedLock lock(m_lock);
    m_orientation = orientation;
    return S_OK;
}

//
// What cannot be had stays empty
//
HRESULT Controller::FillIncomingInfo(ICallInfoItem *call, IncomingCallInfo *info)
{
    ScopedLock lock(m_lock);
    CallPointer keep = call;
    call->GetDisplayName(&info->Name);
    call->GetNumber(&info->Number);
    call->GetHiddenCallerText(&info->HiddenCallerText);
    info->IsUnknownCaller = call->IsNameFromNumber();
    call->GetNumberLabel(&info->NumberLabel);
    call->GetContactId(&info->Contact);
    call->GetBrandingText(&info->OperatorText);
    call->GetBrandingLogo(&info->OperatorImage);
    call->GetForwardedFrom(&info->ForwardedFrom);
    info->IsForwarded = call->IsForwarded();
    call->GetNumberLocation(&info->NumberLocation);
    call->GetText416(&info->CallDetails);
    call->GetOriginLocation(&info->CallerLocation);
    call->GetOriginDescription(&info->CategoryDescription);
    info->HasReminder = call->HasFlagBit2();
    call->GetText3844(&info->ReminderText);
    info->IsBlocked = call->IsBlocked();
    info->IsVideoCall = call->IsVideoCall();
    info->IsRealTimeTextCall = call->IsRealTimeTextCall();
    info->CanDropAndAnswer = m_callCount == 1 && call->CanAnswerAndEnd();
    info->CanAnswerWithVideo = call->IsVideoCall();

    bool twoRing = m_firstIncoming != nullptr && m_secondIncoming != nullptr;
    m_hasOtherVideoCall = HasOtherVideoCall(call);
    m_isTechnology4 = call->GetTechnology() == Technology4;
    info->CanReplyWithText = AreActionsEnabled() && call->IsCallerIdAvailable() && !call->IsBlocked() && !twoRing &&
                             !(m_hasOtherVideoCall && call->IsUnblockedVideoCall());
    info->CanAnswer = !m_hasOtherVideoCall;
    info->IsCameraInUse = call->IsVideoCall() && IsCameraInUse();
    return S_OK;
}

BOOL Controller::AreActionsEnabled()
{
    ScopedLock lock(m_lock);
    DWORD isTextReplyOn = 1;
    m_phoneSettings->TextReplySetting.Get(&isTextReplyOn);
    return isTextReplyOn != 0 && m_isShellReady;
}

//
// Another call of the same kind of network has its video going, so this one cannot be answered
//
BOOL Controller::HasOtherVideoCall(ICallInfoItem *call)
{
    ScopedLock lock(m_lock);
    bool isTechnology4 = call->GetTechnology() == Technology4;
    bool hasVideo = IsRecordedVideoCall(m_current.Get()) || IsRecordedVideoCall(m_other.Get());
    return isTechnology4 && hasVideo;
}

bool Controller::IsRecordedVideoCall(ICallInfoItem *call)
{
    return call != nullptr && call->IsUnblockedVideoCall() && call->GetRecordingState() == RecordingState3;
}
