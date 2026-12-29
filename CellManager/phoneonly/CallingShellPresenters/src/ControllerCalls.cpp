/*++

Module Name:

    ControllerCalls.cpp

Abstract:

    What happens if a call comes, goes or changes.

Environment:

    User mode, ARM64

--*/

#include "ControllerObject.h"

using namespace Microsoft::WRL;

namespace
{
const DWORD BlockStateSilent = 3;                       // of ICallInfoItem::GetBlockState
const DWORD UpgradeState10 = 10;
const DWORD VideoRequestFromOtherSide = 1;              // of ICallInfoItem::GetVideoRequest

//
// A call that ended longer ago is not shown if it was not known before
//
const ULONGLONG RecentlyEndedSeconds = 10;

ULONGLONG ToSeconds(const FILETIME &time)
{
    ULARGE_INTEGER value;
    value.LowPart = time.dwLowDateTime;
    value.HighPart = time.dwHighDateTime;
    return value.QuadPart / 10000000;
}
}

HRESULT Controller::OnCallsChanged()
{
    ComPtr<Controller> self = this;
    PostCall(m_dispatcher.Get(), [self] { self->HandleCallsChanged(); });
    return S_OK;
}

HRESULT Controller::HandleCallsChanged()
{
    ScopedLock lock(m_lock);
    CallPointer firstIncoming;
    CallPointer secondIncoming;
    CallPointer current;
    CallPointer other;
    DWORD count = 0;
    HRESULT hr = m_monitor->GetCalls(&firstIncoming, &secondIncoming, &current, &other, &count);
    if (FAILED(hr))
    {
        return hr;
    }

    if (count > m_callCount)
    {
        Notify(ControllerEvent::CallAdded);
    }
    else if (count < m_callCount)
    {
        Notify(ControllerEvent::CallRemoved);
    }

    DWORD oldCount = m_callCount;
    BOOL countChanged = oldCount != count;
    m_callCount = count;
    m_other = other;
    CallPointer oldFirstIncoming = m_firstIncoming;
    CallPointer oldSecondIncoming = m_secondIncoming;
    CallPointer oldCurrent = m_current;

    m_isUpdatingCalls = true;
    UpdateIncomingCalls(firstIncoming.Get(), secondIncoming.Get(), current.Get(), countChanged);
    SetCurrentCall(current.Get());

    if (ShouldShowCall(current.Get(), oldCurrent.Get(), oldFirstIncoming.Get(), oldSecondIncoming.Get(), count,
                       countChanged))
    {
        //
        // An incoming call that was answered. A silent one opens the app that blocked it even if that
        // app is in the foreground already.
        //
        bool wasIncoming = (current == oldSecondIncoming || current == oldFirstIncoming) &&
                           current->GetState() != CallStateEnded;
        BOOL force = wasIncoming && current->IsBlocked() && current->GetBlockState() == BlockStateSilent;
        LaunchCallProgress(current.Get(), force, wasIncoming ? m_displayOfTap : 0);
    }
    else
    {
        UpdateForegroundLine();
    }

    if (countChanged)
    {
        if (oldCount == 0)
        {
            UpdateScreenState();
        }
        if (m_callCount == 0)
        {
            m_screenChangesByProximity = 0;
        }

        //
        // The screen goes back to what it was before a call that nobody looked at
        //
        if (m_current != nullptr && m_current->IsValue4972Set() && !m_wasScreenOnBeforeCall)
        {
            TurnScreenOff();
        }
        else
        {
            TurnScreenOn();
        }
    }

    m_isUpdatingCalls = false;
    UpdateMinimized();
    UpdateSecondaryMinimized();
    UpdateSpeakerByProximity();
    UpdateProximity();
    Notify(ControllerEvent::StateChanged);
    return S_OK;
}

//
// If the full window has to come (or another call into it) after the calls changed
//
BOOL Controller::ShouldShowCall(ICallInfoItem *call, ICallInfoItem *oldCurrent, ICallInfoItem *oldFirstIncoming,
                                ICallInfoItem *oldSecondIncoming, DWORD count, BOOL countChanged)
{
    ScopedLock lock(m_lock);
    if (call == nullptr)
    {
        return FALSE;
    }
    if (m_incoming->IsShown() && !(oldFirstIncoming != nullptr && oldSecondIncoming != nullptr))
    {
        return FALSE;
    }

    //
    // It rang and nobody answered
    //
    if ((call == oldSecondIncoming || call == oldFirstIncoming) && call->GetState() == CallStateEnded)
    {
        return FALSE;
    }

    if (call->GetState() == CallStateEnded && oldCurrent == nullptr)
    {
        FILETIME end = {};
        if (FAILED(call->GetEndTime(&end)))
        {
            return FALSE;
        }
        FILETIME now;
        GetSystemTimeAsFileTime(&now);
        if (ToSeconds(now) > ToSeconds(end) + RecentlyEndedSeconds ||
            ToSeconds(end) > ToSeconds(now) + RecentlyEndedSeconds)
        {
            return FALSE;
        }
    }

    BOOL isVideoCall = call->IsUnblockedVideoCall();
    if (!countChanged && oldCurrent == call && !(isVideoCall && oldFirstIncoming != nullptr))
    {
        return FALSE;
    }
    if (call->GetState() == CallStateEnded && call->GetEndReason() == EndReason25)
    {
        return FALSE;
    }
    if (call->IsBlocked() && count == 0)
    {
        return FALSE;
    }
    return call->GetUpgradeState() != UpgradeState10;
}

HRESULT Controller::UpdateIncomingCalls(ICallInfoItem *first, ICallInfoItem *second, ICallInfoItem *current,
                                        BOOL countChanged)
{
    ScopedLock lock(m_lock);
    if (m_ringtoneManager != nullptr)
    {
        m_ringtoneManager->SetCurrentCall(current);
    }

    //
    // The second one only counts if no other call is going on
    //
    if (current != nullptr && current->GetState() != CallStateEnded)
    {
        second = nullptr;
    }

    if (m_firstIncoming.Get() != first || m_secondIncoming.Get() != second)
    {
        HRESULT hr = SetIncomingCalls(first, second, current);
        if (FAILED(hr))
        {
            if (m_firstIncoming != nullptr)
            {
                m_firstIncoming->RemoveListener(this);
            }
            if (m_secondIncoming != nullptr)
            {
                m_secondIncoming->RemoveListener(this);
            }
            return hr;
        }
    }

    if (countChanged && m_incoming->IsShown())
    {
        RefreshIncoming();
    }
    return S_OK;
}

HRESULT Controller::SetIncomingCalls(ICallInfoItem *first, ICallInfoItem *second, ICallInfoItem *current)
{
    // The ringtone callback may arrive after the next page interaction.
    RetirePickers();
    if (m_firstIncoming != nullptr)
    {
        m_firstIncoming->RemoveListener(this);
        m_firstIncoming.Reset();
    }
    if (m_secondIncoming != nullptr)
    {
        m_secondIncoming->RemoveListener(this);
        m_secondIncoming.Reset();
    }

    HRESULT hr;
    if (first != nullptr)
    {
        m_firstIncoming = first;
        hr = m_firstIncoming->AddListener(this);
        if (FAILED(hr))
        {
            return hr;
        }
        if (second != nullptr)
        {
            m_secondIncoming = second;
            hr = m_secondIncoming->AddListener(this);
            if (FAILED(hr))
            {
                return hr;
            }
        }
    }
    else if (second != nullptr)
    {
        m_firstIncoming = second;
        hr = m_firstIncoming->AddListener(this);
        if (FAILED(hr))
        {
            return hr;
        }
    }

    if (m_firstIncoming != nullptr)
    {
        return StartRinging(m_firstIncoming.Get(), current);
    }
    HideIncoming();
    return S_OK;
}

HRESULT Controller::SetCurrentCall(ICallInfoItem *call)
{
    ScopedLock lock(m_lock);
    if (m_current.Get() == call)
    {
        return S_OK;
    }
    if (m_current != nullptr)
    {
        m_current->RemoveListener(this);
    }
    m_current = call;
    if (m_current != nullptr)
    {
        HRESULT hr = m_current->AddListener(this);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

HRESULT Controller::OnCallInfoChanged(ICallInfoItem *call, CallInfoChange change)
{
    ComPtr<Controller> self = this;
    CallPointer changedCall = call;
    PostCall(m_dispatcher.Get(),
             [self, changedCall, change] { self->HandleCallInfoChanged(changedCall.Get(), change); });
    return S_OK;
}

HRESULT Controller::HandleCallInfoChanged(ICallInfoItem *call, CallInfoChange change)
{
    ScopedLock lock(m_lock);

    //
    // One call can be in several places
    //
    ICallInfoItem *current = m_current.Get();
    ICallInfoItem *minimized = m_minimizedCall.Get();
    if (call != m_shownIncoming.Get() && call != current && call != minimized)
    {
        return E_INVALIDARG;
    }
    if (call == m_shownIncoming.Get())
    {
        HandleIncomingChange(change);
    }
    if (call == current)
    {
        HandleCurrentChange(change);
    }
    if (call == minimized)
    {
        HandleMinimizedChange(change);
    }
    return S_OK;
}

HRESULT Controller::HandleIncomingChange(CallInfoChange change)
{
    ScopedLock lock(m_lock);
    CallPointer shown = m_shownIncoming;
    if (!shown) return S_FALSE;
    if ((m_callForTextReply || m_callForReminder) &&
        (!InRoster(shown.Get()) || !m_replyTarget.Matches(shown.Get(), m_callForTextReply != nullptr)))
    {
        RetirePickers();
        if (shown != m_shownIncoming) return S_FALSE;
    }
    if (m_shownIncoming->GetState() != CallStateIncoming)
    {
        return S_OK;
    }

    switch (static_cast<int>(change))
    {
    case CallChangedDisplayName:
    case CallChangedNumber:
    case CallChangedLine:
    case 5:
    case CallChangedNumberLabel:
    case CallChangedNumberType:
    case CallChangedPicture:
    case CallChangedBrandingText:
    case CallChangedBrandingLogo:
    case CallChangedForwarded:
    case CallChangedForwardedFrom:
    case CallChangedNameFromNumber:
    case CallChangedKind:
    case CallChangedKindAgain:
    case CallChangedNumberLocation:
    case CallChangedText416:
    case CallChangedOriginLocation:
    case CallChangedOriginDescription:
    case CallChangedAnswerAndEnd:
    case CallChangedText3844:
        RefreshIncoming();
        break;

    case CallChangedSpeaker:
    case CallChangedBluetooth:
    case CallChangedWiredHeadset:
        Notify(ControllerEvent::StateChanged);
        break;
    }
    return S_OK;
}

HRESULT Controller::HandleCurrentChange(CallInfoChange change)
{
    ScopedLock lock(m_lock);
    HRESULT hr;

    //
    // The app that blocked a call shows it, so there is no call for the full window then
    //
    CallPointer call;
    if (!m_current->IsBlocked())
    {
        call = m_current;
    }

    switch (change)
    {
    case CallChangedTime3004:
        if (call != nullptr)
        {
            LaunchCallProgress(call.Get(), FALSE, 0);
        }
        break;

    case CallChangedKind:
    case CallChangedSpeaker:
    case CallChangedBluetooth:
    case CallChangedWiredHeadset:
        UpdateProximity();
        Notify(ControllerEvent::StateChanged);
        break;

    case CallChangedLine:
    case CallChangedKindAgain:
        hr = UpdateForegroundLine();
        if (FAILED(hr))
        {
            return hr;
        }
        break;

    //
    // Like the original these two fall over a blocked call
    //
    case CallChangedVideoQuality:
    {
        DWORD quality = 0;
        hr = call->GetVideoQuality(&quality);
        if (FAILED(hr))
        {
            return hr;
        }
        if (quality != 0 && call->IsUnblockedVideoCall())
        {
            LaunchCallProgress(call.Get(), FALSE, 0);
        }
        break;
    }

    case CallChangedVideoRequest:
        m_isVideoRequestShown = call->GetVideoRequest() == VideoRequestFromOtherSide;
        CheckCamera(call.Get());
        LaunchCallProgress(call.Get(), FALSE, 0);
        break;

    case CallChangedRecordingState:
        hr = UpdateOtherVideoCall();
        if (FAILED(hr))
        {
            return hr;
        }
        break;

    case CallChangedReceivedText:
        if (m_progress != nullptr)
        {
            m_monitor->AppendReceivedText();
        }
        break;

    case CallChangedLocalText:
        if (m_progress != nullptr)
        {
            HSTRING typed = nullptr;
            m_progress->GetLocalText(&typed);
            Text text;
            bool copied = text.Assign(WindowsGetStringRawBuffer(typed, nullptr));
            WindowsDeleteString(typed);
            if (!copied)
            {
                return E_OUTOFMEMORY;
            }
            m_monitor->AppendLocalText(&text);
        }
        break;
    }

    UpdateSecondaryMinimized();
    return S_OK;
}

HRESULT Controller::HandleMinimizedChange(CallInfoChange change)
{
    ScopedLock lock(m_lock);
    HRESULT hr = S_OK;
    switch (change)
    {
    case CallChangedDisplayName:
    case CallChangedState:
    case CallChangedStartTime:
    case CallChangedMerge:
    case CallChangedBrandingText:
    case CallChangedSwap:
    case CallChangedRemoteHold:
        hr = UpdateMinimized();
        if (SUCCEEDED(hr))
        {
            hr = UpdateSecondaryMinimized();
        }
        break;

    case CallChangedLine:
        hr = UpdateForegroundLine();
        break;

    case CallChangedUpgradeState:
        hr = UpdateUpgradeNotice();
        break;

    case CallChangedRecordingState:
        hr = UpdateOtherVideoCall();
        break;
    }
    return FAILED(hr) ? hr : S_OK;
}

//
// The buttons of the incoming call depend on what the other call does with its video
//
HRESULT Controller::UpdateOtherVideoCall()
{
    if (m_shownIncoming != nullptr && m_incoming->IsShown() &&
        HasOtherVideoCall(m_shownIncoming.Get()) != m_hasOtherVideoCall)
    {
        return RefreshIncoming();
    }
    return S_OK;
}
