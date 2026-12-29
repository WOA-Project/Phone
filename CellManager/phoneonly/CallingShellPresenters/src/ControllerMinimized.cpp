/*++

Module Name:

    ControllerMinimized.cpp

Abstract:

    Which call is in the full window and which one in the small ones. A blocked call has no full window:
    the app that blocked it shows it.

Environment:

    User mode, ARM64

--*/

#include "ControllerObject.h"
#include "ResourceText.h"
#include "VideoCallAgent.h"

using namespace Microsoft::WRL;

namespace
{
const DWORD UpgradeState10 = 10;

//
// Kind of the second call if there is none, or if the user can see it anyway
//
const DWORD NoCall = 99;

//
// Of ICallInfoItem::GetBlockState
//
const DWORD BlockStateNone = 0;
const DWORD BlockState1 = 1;
const DWORD BlockState2 = 2;
const DWORD BlockStateSilent = 3;

bool IsBlockedByShownApp(DWORD state)
{
    return state == BlockState2 || state == BlockStateSilent;
}
}

//
// Called for a tap on the small window as well
//
HRESULT Controller::OnTapped(MinimizedCallAction action, DWORD display)
{
    ScopedLock lock(m_lock);
    HRESULT hr = S_OK;
    CallPointer callToShow;
    switch (action)
    {
    case MinimizedCallAction::Merge:
        Expect(m_callCount == 2);
        hr = m_current->Conference();
        break;

    case MinimizedCallAction::None:
        break;

    case MinimizedCallAction::ShowProgress:
        callToShow = display == SecondaryDisplay ? m_current : m_minimizedCall;
        CheckCamera(callToShow.Get());
        break;

    case MinimizedCallAction::Swap:
        Expect(m_callCount == 2);
        hr = m_current->Swap();
        break;

    case MinimizedCallAction::ResumeCurrent:
        hr = m_current->SetHold(FALSE);
        if (FAILED(hr))
        {
            return hr;
        }
        callToShow = m_current;
        break;

    case MinimizedCallAction::ResumeOther:
        Expect(m_callCount == 2);
        hr = m_other->SetHold(FALSE);
        break;

    case MinimizedCallAction::ShowIncoming:
        if (SUCCEEDED(hr = ShowIncoming(m_minimizedCall.Get(), TRUE)) && SUCCEEDED(hr = UpdateMinimized()))
        {
            hr = UpdateSecondaryMinimized();
        }
        break;

    default:
        Expect(false);
    }
    if (FAILED(hr))
    {
        return hr;
    }

    if (callToShow != nullptr)
    {
        hr = LaunchCallProgress(callToShow.Get(), FALSE, display);
        if (FAILED(hr))
        {
            return hr;
        }
        MoveBlockingApp(callToShow.Get(), display);
    }
    return S_OK;
}

//
// Brings the call to the front. force: even if the app that blocked it is there already.
//
HRESULT Controller::LaunchCallProgress(ICallInfoItem *call, BOOL force, DWORD display)
{
    ScopedLock lock(m_lock);
    HRESULT hr;
    if (call->IsBlocked())
    {
        DWORD state = call->GetBlockState();
        if (state == BlockStateNone)
        {
            return E_UNEXPECTED;
        }
        if (force || !IsCallVisible(call, display))
        {
            if (!IsBlockedByShownApp(state))
            {
                Expect(false);
                return E_UNEXPECTED;
            }
            hr = LaunchBlockingApp(call);
            if (FAILED(hr))
            {
                return hr;
            }
        }
        if (m_progress->IsVisible())
        {
            hr = m_progress->Hide();
            if (FAILED(hr))
            {
                return hr;
            }
        }
    }
    else
    {
        ComPtr<IVideoCallAgent> agent;
        m_monitor->GetVideoCallAgent(call, &agent);
        hr = m_progress->Show(call, m_callCount, agent.Get());
        if (FAILED(hr))
        {
            return hr;
        }
        UpdateProximity();
        UpdateMinimized();
        UpdateSecondaryMinimized();
    }
    UpdateForegroundLine();
    return S_OK;
}

//
// The app gets the reason from the first '#' on. Without one it gets nothing.
//
HRESULT Controller::LaunchBlockingApp(ICallInfoItem *call)
{
    Text application;
    Text reason;
    HRESULT hr;
    if (FAILED(hr = call->GetBlockingAppId(&application)) || FAILED(hr = call->GetBlockReason(&reason)))
    {
        return hr;
    }
    PCWSTR arguments = wcschr(reason.Get(), L'#');
    if (arguments == nullptr)
    {
        arguments = L"";
    }

    if (m_deviceLock == DeviceLock::Locked0 && call->IsBlockedWithValue5244())
    {
        LaunchApplicationAboveLock(application.Get(), arguments);
    }
    else
    {
        LaunchApplication(application.Get(), arguments);
    }
    return S_OK;
}

BOOL Controller::IsCallVisible(ICallInfoItem *call, DWORD display)
{
    ScopedLock lock(m_lock);
    if (call == nullptr)
    {
        return FALSE;
    }
    if (call->IsBlocked())
    {
        return IsBlockedCallVisible(call,
                                    display == SecondaryDisplay ? m_secondaryApplications : m_visibleApplications);
    }
    return m_progress->IsVisible();
}

//
// If the app that blocked the call is one of these
//
BOOL Controller::IsBlockedCallVisible(ICallInfoItem *call, const ApplicationList &applications)
{
    ScopedLock lock(m_lock);
    if (!call->IsBlocked())
    {
        return FALSE;
    }

    Text application;
    HRESULT hr = call->GetBlockingAppId(&application);
    if (FAILED(hr) || application.IsEmpty())
    {
        Expect(false);
        return FALSE;
    }
    DWORD state = call->GetBlockState();
    Expect(state != BlockStateNone);
    for (const std::wstring &visible : applications)
    {
        if (state == BlockState1)
        {
            continue;
        }
        if (!IsBlockedByShownApp(state))
        {
            Expect(false);
            continue;
        }
        if (visible.compare(0, std::wstring::npos, application.Get(), application.Length()) == 0)
        {
            return TRUE;
        }
    }
    return FALSE;
}

//
// The app moves to the display with the tap. The lists follow before the shell tells of it.
//
void Controller::MoveBlockingApp(ICallInfoItem *call, DWORD display)
{
    if (!m_hasSecondaryDisplay || !call->IsBlocked())
    {
        return;
    }
    if (display == SecondaryDisplay)
    {
        if (IsBlockedCallVisible(m_current.Get(), m_visibleApplications))
        {
            ScopedLock lock(m_lock);
            m_secondaryApplications.swap(m_visibleApplications);
            m_visibleApplications.clear();
        }
    }
    else if (IsBlockedCallVisible(m_current.Get(), m_secondaryApplications))
    {
        ScopedLock lock(m_lock);
        m_visibleApplications.swap(m_secondaryApplications);
        m_secondaryApplications.clear();
    }
}

VisibleCalls Controller::GetVisibleCalls(ICallInfoItem *current, ICallInfoItem *other)
{
    ScopedLock lock(m_lock);
    BOOL isCurrentVisible = IsCallVisible(current, 0);
    BOOL isOtherVisible = IsCallVisible(other, 0);
    if (!isCurrentVisible)
    {
        return isOtherVisible ? VisibleCalls::OtherOnly : VisibleCalls::None;
    }
    if (!isOtherVisible || (!current->IsBlocked() && other->IsBlocked()))
    {
        return VisibleCalls::CurrentOnly;
    }
    return VisibleCalls::Both;
}

//
// The call for the small window, or none, with what it says about a tap and what the tap does
//
HRESULT Controller::ChooseMinimizedCall(ICallInfoItem **call, MinimizedCallHint *hint, MinimizedCallAction *action)
{
    ScopedLock lock(m_lock);
    m_visibleCalls = GetVisibleCalls(m_current.Get(), m_other.Get());

    CallPointer chosen;
    MinimizedCallHint chosenHint = MinimizedCallHint::None;
    MinimizedCallAction chosenAction = MinimizedCallAction::None;
    bool resumeCurrent = false;
    if (m_incoming->IsShown())
    {
        if (m_secondIncoming != nullptr)
        {
            //
            // Two calls ring: the small window has the one that the big one does not have
            //
            Expect(m_firstIncoming != nullptr);
            if (m_firstIncoming == m_shownIncoming)
            {
                chosen = m_secondIncoming;
            }
            else
            {
                Expect(m_secondIncoming == m_shownIncoming);
                chosen = m_firstIncoming;
            }
            chosenHint = MinimizedCallHint::Expand;
            chosenAction = MinimizedCallAction::ShowIncoming;
        }
        else if (m_current != nullptr && m_current->GetState() != CallStateEnded)
        {
            chosen = m_current;
        }
    }
    else if (m_callCount != 0 && m_current != nullptr &&
             !(m_callCount == 1 && m_visibleCalls == VisibleCalls::CurrentOnly))
    {
        switch (m_visibleCalls)
        {
        case VisibleCalls::None:
            chosen = m_current;
            chosenAction = MinimizedCallAction::ShowProgress;
            chosenHint = GetExpandHint(m_current.Get());
            break;

        case VisibleCalls::Both:
            if (!m_current->IsBlocked())
            {
                chosen = m_other;
                if (chosen->IsBlocked() || chosen->CanSwap())
                {
                    chosenHint = MinimizedCallHint::Swap;
                    chosenAction = MinimizedCallAction::Swap;
                }
                else if (chosen->CanConference())
                {
                    chosenHint = MinimizedCallHint::Merge;
                    chosenAction = MinimizedCallAction::Merge;
                }
            }
            else if (!m_other->IsBlocked())
            {
                resumeCurrent = true;
            }
            break;

        case VisibleCalls::CurrentOnly:
            Expect(m_callCount == 2);
            chosen = m_other;
            if (m_current->GetUpgradeState() == UpgradeState10 || m_other->GetUpgradeState() == UpgradeState10)
            {
                chosenHint = MinimizedCallHint::Expand;
                chosenAction = MinimizedCallAction::ShowProgress;
            }
            else
            {
                chosenHint = MinimizedCallHint::Swap;
                chosenAction = m_current->GetState() == CallStateHeld ? MinimizedCallAction::ResumeOther
                                                                       : MinimizedCallAction::Swap;
            }
            break;

        case VisibleCalls::OtherOnly:
            resumeCurrent = true;
            break;
        }
        if (resumeCurrent)
        {
            chosen = m_current;
            chosenHint = GetExpandHint(m_current.Get());
            chosenAction = m_current->GetState() == CallStateHeld ? MinimizedCallAction::ResumeCurrent
                                                                   : MinimizedCallAction::ShowProgress;
        }
    }

    if (call == nullptr)
    {
        return E_POINTER;
    }
    *call = chosen.Detach();
    *hint = chosenHint;
    if (action != nullptr)
    {
        *action = chosenAction;
    }
    return S_OK;
}

MinimizedCallHint Controller::GetExpandHint(ICallInfoItem *call)
{
    if (call->IsBlocked() && IsDeviceLocked() && !call->IsBlockedWithValue5244())
    {
        return MinimizedCallHint::Unlock;
    }
    return call->GetState() == CallStateHeld ? MinimizedCallHint::Swap : MinimizedCallHint::Expand;
}

BOOL Controller::IsDeviceLocked()
{
    ScopedLock lock(m_lock);
    return m_deviceLock != DeviceLock::NotLocked;
}

HRESULT Controller::UpdateMinimized()
{
    ScopedLock lock(m_lock);
    CallPointer call;
    MinimizedCallHint hint = MinimizedCallHint::None;
    MinimizedCallAction action = MinimizedCallAction::None;
    HRESULT hr = ChooseMinimizedCall(&call, &hint, &action);
    if (FAILED(hr))
    {
        return hr;
    }

    //
    // The monitor may have a new item for the same call
    //
    BOOL isNewCall = m_minimizedCall != call &&
                     (m_minimizedCall == nullptr || call == nullptr ||
                      m_minimizedCall->GetCallId() != call->GetCallId());
    if (isNewCall)
    {
        UpdateForegroundLine();
    }
    if (m_minimizedCall != nullptr)
    {
        m_minimizedCall->RemoveListener(this);
    }
    m_minimizedCall = call;
    if (m_minimizedCall != nullptr)
    {
        m_minimizedCall->AddListener(this);
    }
    if (m_isUpdatingCalls)
    {
        return S_OK;
    }

    ComPtr<IMinimizedCallPresenter> minimized = m_minimized;
    BOOL wasVisible = IsMinimizedVisible();
    if (call == nullptr)
    {
        if (minimized->IsVisible())
        {
            minimized->Hide();
        }
    }
    else
    {
        MinimizedCallInfo info;
        hr = FillMinimizedInfo(m_minimizedCall.Get(), hint, &info);
        if (FAILED(hr))
        {
            return hr;
        }
        info.IsNewCall = isNewCall;
        info.TapAction = action;
        hr = minimized->Show(&info);
        if (FAILED(hr))
        {
            return hr;
        }
        m_minimizedCall->SetMark2();
    }

    if (wasVisible != IsMinimizedVisible())
    {
        UpdateUpgradeNotice();
        Notify(ControllerEvent::MinimizedCallChanged);
        Notify(ControllerEvent::MinimizedCallStateChanged);
    }
    return S_OK;
}

//
// The second display has a small window whenever there is a call, unless the app that blocked the call
// is there
//
HRESULT Controller::UpdateSecondaryMinimized()
{
    ScopedLock lock(m_lock);
    if ((!m_hasSecondaryDisplay && !m_secondaryMinimized->IsVisible()) || m_isUpdatingCalls)
    {
        return S_OK;
    }

    BOOL wasVisible = m_secondaryMinimized->IsVisible();
    bool isInView = m_current != nullptr && m_current->IsBlocked() &&
                    IsBlockedCallVisible(m_current.Get(), m_secondaryApplications);
    if (m_hasSecondaryDisplay && m_callCount != 0 && !isInView)
    {
        MinimizedCallHint hint = MinimizedCallHint::SecondaryDisplay;
        MinimizedCallAction action = MinimizedCallAction::None;
        if (m_current->IsBlocked())
        {
            hint = MinimizedCallHint::Expand;
            action = MinimizedCallAction::ShowProgress;
        }

        MinimizedCallInfo info;
        HRESULT hr = FillMinimizedInfo(m_current.Get(), hint, &info);
        if (FAILED(hr))
        {
            return hr;
        }
        info.TapAction = action;
        hr = m_secondaryMinimized->Show(&info);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    else if (m_secondaryMinimized->IsVisible())
    {
        m_secondaryMinimized->Hide();
    }

    if (wasVisible != m_secondaryMinimized->IsVisible())
    {
        Notify(ControllerEvent::SecondaryMinimizedCallChanged);
    }
    return S_OK;
}

//
// Texts that cannot be had stay empty
//
HRESULT Controller::FillMinimizedInfo(ICallInfoItem *call, MinimizedCallHint hint, MinimizedCallInfo *info)
{
    CallPointer other = m_current;
    if (other.Get() == call)
    {
        other = m_other;
    }

    info->Kind = call->GetKind();
    info->OtherKind = other != nullptr && !IsCallVisible(other.Get(), 0) ? static_cast<DWORD>(other->GetKind()) : NoCall;
    GetStateText(call, &info->State);
    call->GetBrandingText(&info->Branding);
    GetHintText(hint, &info->Hint);
    if (call->GetState() != CallStateIncoming)
    {
        call->GetDisplayName(&info->Name);
        call->GetStartTime(&info->StartTime);
        info->IsRunning = call->GetState() != CallStateHeld;
    }
    info->ShowLine = m_hasSeveralLines && call->HasSeveralSims() && call->GetSimSlot() != 0;
    info->WasShownBefore = call->HasMark2();
    info->IsRecording = call->CanPauseRecording();
    info->IsVideoCall = call->IsVideoCall();
    return S_OK;
}

HRESULT Controller::GetStateText(ICallInfoItem *call, Text *text)
{
    HRESULT hr;
    text->Clear();
    PhoneCallState state = call->GetState();
    if (state == CallStateIncoming)
    {
        Text format;
        Text name;
        Text formatted;
        if (FAILED(hr = LoadResourceText(L"IDS_CALLSTATE_RINGING_MINIMIZED", &format)) ||
            FAILED(hr = call->GetDisplayName(&name)) ||
            FAILED(hr = formatted.Format(format.Get(), name.Get())))
        {
            return hr;
        }
        text->Swap(formatted);
    }
    else if (state == CallStateDialing || state == CallStateEnded)
    {
        hr = LoadResourceText(state == CallStateDialing ? L"IDS_CALLSTATE_DIALING" : L"IDS_CALLSTATE_ENDED", text);
        if (FAILED(hr))
        {
            return hr;
        }
    }

    PCWSTR holdText = nullptr;
    if (call->IsRemotelyHeld())
    {
        holdText = state == CallStateHeld ? L"IDS_CALLSTATE_HOLDBOTHPARTY" : L"IDS_CALLSTATE_HELDREMOTELY";
    }
    else if (state == CallStateHeld)
    {
        holdText = L"IDS_CALLSTATE_ONHOLD";
    }
    if (holdText != nullptr)
    {
        hr = LoadResourceText(holdText, text);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

HRESULT Controller::GetHintText(MinimizedCallHint hint, Text *text)
{
    PCWSTR name = nullptr;
    switch (hint)
    {
    case MinimizedCallHint::None:
        text->Clear();
        return S_OK;

    case MinimizedCallHint::Expand:
        name = L"IDS_EXPAND_HINT";
        break;

    case MinimizedCallHint::Swap:
        name = L"IDS_SWAP_HINT";
        break;

    case MinimizedCallHint::Merge:
        name = L"IDS_MERGE_HINT";
        break;

    case MinimizedCallHint::Unlock:
        name = L"IDS_UNLOCK_HINT";
        break;

    case MinimizedCallHint::SecondaryDisplay:
        name = L"IDS_MINIMIZED_SECONDARY_DISPLAY_HINT";
        break;

    default:
        Expect(false);
        return S_OK;
    }
    HRESULT hr = LoadResourceText(name, text);
    return FAILED(hr) ? hr : S_OK;
}

//
// Says that the call moves to the line that can do video
//
HRESULT Controller::UpdateUpgradeNotice()
{
    Text text;
    if (m_minimizedCall != nullptr && m_minimizedCall->IsUpgradePreparing())
    {
        HRESULT hr = LoadResourceText(L"IDS_CALLUPGRADE_PROCESSING", &text);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (text.IsEmpty())
    {
        m_notice->Hide();
    }
    else
    {
        m_notice->Show(text.Get(), 0);
    }
    return S_OK;
}

//
// Tells the phone which line the user deals with
//
HRESULT Controller::UpdateForegroundLine()
{
    ScopedLock lock(m_lock);
    GUID line = GUID_NULL;
    if (IsIncomingCallVisible() && !m_isVideoRequestShown)
    {
        line = m_shownIncoming->GetLine();
    }
    else if (m_callCount != 0 && m_current != nullptr)
    {
        line = m_current->GetLine();
    }
    if (!m_progress->IsVisible() || line != GUID_NULL)
    {
        PhoneSetForegroundLine(&line);
    }
    return S_OK;
}
