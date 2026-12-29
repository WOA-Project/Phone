/*++

Module Name:

    CallMonitor.cpp

Abstract:

    Follows the calls of the phone: which ones ring, which one is in front and which one behind it

Environment:

    User mode, ARM64

--*/

#include <stdlib.h>
#include <time.h>
#include "CallDropToast.h"
#include "CallMonitorObject.h"
#include "ListenerIds.h"
#include "PresenterSupport.h"

using Microsoft::WRL::ComPtr;

namespace
{
//
// Events of the phone
//
const DWORD EventStateChanged = 1;
const DWORD EventActionsChanged = 2;
const DWORD EventServiceInfoChanged = 7;
const DWORD EventLineInfoChanged = 8;
const DWORD EventWifiCallDropped = 27;

//
// The array of PhoneGetState
//
class PhoneCalls
{
public:
    PhoneCalls() = default;
    PhoneCalls(const PhoneCalls&) = delete;
    PhoneCalls& operator=(const PhoneCalls&) = delete;

    ~PhoneCalls()
    {
        if (Calls != nullptr)
        {
            PhoneFreeCallInfo(Calls, Count);
        }
    }

    PhoneCallInfo *Calls = nullptr;
    UINT Count = 0;
};

//
// The order of the states. The first call that does not ring is shown in front.
//
int OrderOfCall(const PhoneCallInfo *call)
{
    static const int order[] = {
        4, // none
        7, // incoming
        1, // dialing
        2, // active
        5, // held
        6, // ended
    };

    //
    // The user has to see that a call did not work
    //
    if (call->State == CallStateEnded &&
        (call->EndReason == EndReasonDropped || call->EndReason == EndReasonBusy ||
         call->EndReason == EndReasonBusyRemote))
    {
        return 0;
    }
    return order[call->State];
}

ULONGLONG ToNumber(const FILETIME &time)
{
    return (static_cast<ULONGLONG>(time.dwHighDateTime) << 32) | time.dwLowDateTime;
}

int __cdecl CompareCalls(const void *first, const void *second)
{
    const PhoneCallInfo *call = static_cast<const PhoneCallInfo*>(first);
    const PhoneCallInfo *other = static_cast<const PhoneCallInfo*>(second);

    int difference = OrderOfCall(call) - OrderOfCall(other);
    if (difference != 0)
    {
        return difference;
    }
    if (call->State == CallStateEnded)
    {
        //
        // The one that ended last
        //
        return ToNumber(other->EndTime) > ToNumber(call->EndTime) ? 1 : -1;
    }
    if (call->State == CallStateIncoming)
    {
        //
        // The one that came first
        //
        return other->Id < call->Id ? 1 : -1;
    }
    return 0;
}

//
// A call of a conference belongs to the item of the conference
//
bool IsSameCall(const PhoneCallInfo *info, ICallInfoItem *call)
{
    if (call == nullptr)
    {
        return false;
    }
    if (call->IsConference())
    {
        return call->GetConferenceId() == info->Conference;
    }
    return call->GetCallId() == info->Id && info->Conference == 0;
}

//
// The user hears of lost calls three times at most, not more often than every 40 seconds. After half
// an hour without one the counting starts again.
//
bool IsCallDropToastDue(time_t now)
{
    static time_t lastTime;
    static DWORD shown;

    if (shown != 0)
    {
        double seconds = difftime(now, lastTime);
        if (seconds <= 1800.0)
        {
            if (shown >= 3 || seconds < 40.0)
            {
                return false;
            }
            shown++;
            lastTime = now;
            return true;
        }
    }
    shown = 1;
    lastTime = now;
    return true;
}
}

HRESULT CreateCallMonitor(IPresenterDispatcher *dispatcher, ICallMonitor **monitor)
{
    *monitor = nullptr;
    ComPtr<CallMonitor> made;
    made.Attach(new (std::nothrow) CallMonitor);
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = made->Initialize(dispatcher);
    if (FAILED(hr))
    {
        return hr;
    }
    *monitor = made.Detach();
    return S_OK;
}

CallMonitor::~CallMonitor()
{
    Expect(m_isShutDown);
}

HRESULT CallMonitor::Initialize(IPresenterDispatcher *dispatcher)
{
    m_dispatcher = dispatcher;
    HRESULT hr = m_phoneApi.Initialize();
    if (FAILED(hr))
    {
        return hr;
    }
    hr = PhoneNotificationHelper_CreateInstance(this, &m_notifications);
    if (FAILED(hr))
    {
        return hr;
    }

    static const DWORD events[] = {
        EventStateChanged, EventLineInfoChanged, EventServiceInfoChanged, EventActionsChanged, EventWifiCallDropped,
    };
    for (DWORD event : events)
    {
        hr = m_notifications->Advise(static_cast<int>(event));
        if (FAILED(hr))
        {
            m_notifications->Shutdown();
            return hr;
        }
    }

    //
    // The first look at the calls that are there already
    //
    PhoneNotifyData data = {};
    for (DWORD event : { EventStateChanged, EventLineInfoChanged, EventServiceInfoChanged, EventActionsChanged })
    {
        data.Event = event;
        OnPhoneChange(&data);
    }

    hr = CreateWorkQueue(&m_workQueue);
    if (FAILED(hr))
    {
        m_notifications->Shutdown();
        return hr;
    }
    m_isShutDown = FALSE;
    return S_OK;
}

IFACEMETHODIMP CallMonitor::QueryInterface(REFIID iid, void **object)
{
    if (object != nullptr && iid == IID_PhoneNotificationSink)
    {
        *object = static_cast<IPhoneNotificationSink*>(this);
        AddRef();
        return S_OK;
    }
    return PresenterObject::QueryInterface(iid, object);
}

IFACEMETHODIMP CallMonitor::Shutdown()
{
    ScopedLock lock(m_lock);
    m_notifications->Shutdown();
    m_dispatcher->Shutdown();
    Expect(m_sinks.IsEmpty());
    if (m_workQueue != nullptr)
    {
        m_workQueue->Shutdown();
    }
    m_isShutDown = TRUE;
    return S_OK;
}

IFACEMETHODIMP CallMonitor::Advise(ICallMonitorEvents *events)
{
    ScopedLock lock(m_lock);
    return m_sinks.Add(events);
}

IFACEMETHODIMP CallMonitor::Unadvise(ICallMonitorEvents *events)
{
    ScopedLock lock(m_lock);
    return m_sinks.Remove(events);
}

HRESULT CallMonitor::NotifyListeners()
{
    return SendToAll(m_lock, m_sinks, [](ICallMonitorEvents *events) { events->OnCallsChanged(); });
}

IFACEMETHODIMP CallMonitor::GetCalls(ICallInfoItem **firstIncoming, ICallInfoItem **secondIncoming,
                                     ICallInfoItem **current, ICallInfoItem **other, DWORD *count)
{
    ScopedLock lock(m_lock);
    if (firstIncoming != nullptr)
    {
        m_firstIncoming.CopyTo(firstIncoming);
    }
    if (secondIncoming != nullptr)
    {
        m_secondIncoming.CopyTo(secondIncoming);
    }
    if (current != nullptr)
    {
        m_current.CopyTo(current);
    }
    if (other != nullptr)
    {
        m_other.CopyTo(other);
    }
    if (count != nullptr)
    {
        *count = m_count;
    }
    return S_OK;
}

//
// No check for a missing current call, like the original
//
IFACEMETHODIMP CallMonitor::AppendLocalText(const Text *text)
{
    ScopedLock lock(m_lock);
    m_current->AppendLocalText(*text);
    return S_OK;
}

IFACEMETHODIMP CallMonitor::AppendReceivedText()
{
    ScopedLock lock(m_lock);
    m_current->AppendReceivedText();
    return S_OK;
}

//
// The phone calls on a thread of its own
//
IFACEMETHODIMP CallMonitor::OnPhoneChange(const PhoneNotifyData *data)
{
    ComPtr<CallMonitor> self = this;
    DWORD event = data->Event;
    PostCall(m_dispatcher.Get(), [self, event] { self->HandlePhoneChange(event); });
    return S_OK;
}

void CallMonitor::HandlePhoneChange(DWORD event)
{
    ScopedLock lock(m_lock);
    switch (event)
    {
    case EventStateChanged:
        OnStateChanged();
        break;
    case EventActionsChanged:
        OnActionsChanged();
        break;
    case EventServiceInfoChanged:
        OnServiceInfoChanged();
        break;
    case EventLineInfoChanged:
        OnLineInfoChanged();
        break;
    case EventWifiCallDropped:
        OnWifiCallDropped();
        break;
    default:
        Expect(false);
        break;
    }
}

HRESULT CallMonitor::OnStateChanged()
{
    ScopedLock lock(m_lock);
    PhoneCalls phone;
    HRESULT hr = PhoneGetState(&phone.Calls, &phone.Count, nullptr);
    if (FAILED(hr))
    {
        return hr;
    }
    if (phone.Count != 0)
    {
        qsort(phone.Calls, phone.Count, sizeof(PhoneCallInfo), CompareCalls);
    }

    ComPtr<ICallInfoItem> firstIncoming = m_firstIncoming;
    ComPtr<ICallInfoItem> secondIncoming = m_secondIncoming;
    ComPtr<ICallInfoItem> current = m_current;
    ComPtr<ICallInfoItem> other = m_other;
    DWORD count = m_count;

    hr = UpdateCalls(phone.Calls, phone.Count);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = UpdateVideoCalls(phone.Calls, phone.Count);
    if (FAILED(hr))
    {
        return hr;
    }

    if (m_firstIncoming != firstIncoming || m_secondIncoming != secondIncoming || m_current != current ||
        m_other != other || m_count != count)
    {
        hr = NotifyListeners();
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

//
// If a call cannot be updated the ones after it count as gone
//
HRESULT CallMonitor::UpdateCalls(const PhoneCallInfo *calls, UINT count)
{
    Found found = {};
    HRESULT hr = PlaceCalls(calls, count, &found);
    ReleaseUnused(found);
    return hr;
}

HRESULT CallMonitor::PlaceCalls(const PhoneCallInfo *calls, UINT count, Found *found)
{
    BOOL isCurrentGoingOn = FALSE;
    BOOL isOtherGoingOn = FALSE;
    PhoneCallId currentConference = 0;
    m_count = 0;

    for (UINT i = 0; i < count; i++)
    {
        const PhoneCallInfo *info = &calls[i];
        if (info->State == CallStateIncoming)
        {
            found->Incoming++;
            HRESULT hr = UpdateIncoming(found->Incoming, info);
            if (FAILED(hr))
            {
                return hr;
            }
        }
        else if (i == 0)
        {
            Expect(!found->Current);
            currentConference = info->Conference;
            HRESULT hr = UpdateCurrent(info, &isCurrentGoingOn);
            if (FAILED(hr))
            {
                return hr;
            }
            found->Current = true;
        }
        else if (!found->Other && info->State != CallStateEnded &&
                 (info->Conference == 0 || info->Conference != currentConference))
        {
            HRESULT hr = UpdateOther(info, &isOtherGoingOn);
            if (FAILED(hr))
            {
                return hr;
            }
            found->Other = true;
        }
    }

    m_count = (isCurrentGoingOn ? 1 : 0) + (isOtherGoingOn ? 1 : 0);
    return S_OK;
}

//
// There is no room for a third ringing call
//
HRESULT CallMonitor::UpdateIncoming(DWORD number, const PhoneCallInfo *info)
{
    ScopedLock lock(m_lock);
    Expect(number == 1 || number == 2);
    ComPtr<ICallInfoItem> &call = number == 1 ? m_firstIncoming : m_secondIncoming;

    HRESULT hr;
    if (IsSameCall(info, call.Get()))
    {
        hr = call->Update(info);
    }
    else
    {
        hr = CreateCall(info, call.ReleaseAndGetAddressOf());
    }
    return FAILED(hr) ? hr : S_OK;
}

void CallMonitor::KeepRealTimeTextCall()
{
    if (m_current != nullptr && m_current->IsRealTimeTextCall())
    {
        m_previousCurrent.Attach(m_current.Detach());
    }
}

HRESULT CallMonitor::UpdateCurrent(const PhoneCallInfo *info, BOOL *isGoingOn)
{
    ScopedLock lock(m_lock);
    *isGoingOn = FALSE;

    ComPtr<ICallInfoItem> call = FindCall(info);
    if (call != nullptr)
    {
        if (m_current != call)
        {
            KeepRealTimeTextCall();
        }
        m_current = call;
        m_current->Update(info);
    }
    else
    {
        KeepRealTimeTextCall();
        HRESULT hr = CreateCall(info, m_current.ReleaseAndGetAddressOf());
        if (FAILED(hr))
        {
            return hr;
        }
    }
    *isGoingOn = info->State != CallStateEnded;
    return S_OK;
}

HRESULT CallMonitor::UpdateOther(const PhoneCallInfo *info, BOOL *isGoingOn)
{
    ScopedLock lock(m_lock);
    *isGoingOn = FALSE;

    ComPtr<ICallInfoItem> call = FindCall(info);
    if (call != nullptr)
    {
        m_other = call;
        m_other->Update(info);
    }
    else if (info->Kind == CallKindRealTimeText && m_previousCurrent != nullptr &&
             m_previousCurrent->GetCallId() == info->Id)
    {
        m_other.Attach(m_previousCurrent.Detach());
        m_other->Update(info);
    }
    else
    {
        HRESULT hr = CreateCall(info, m_other.ReleaseAndGetAddressOf());
        if (FAILED(hr))
        {
            return hr;
        }
    }
    m_previousCurrent.Reset();
    *isGoingOn = info->State != CallStateEnded;
    return S_OK;
}

void CallMonitor::ReleaseUnused(const Found &found)
{
    Expect(found.Incoming <= 2);
    if (found.Incoming < 1)
    {
        m_firstIncoming.Reset();
    }
    if (found.Incoming < 2)
    {
        m_secondIncoming.Reset();
    }
    if (!found.Current)
    {
        m_current.Reset();
    }
    if (!found.Other)
    {
        m_other.Reset();
    }
    m_previousCurrent.Reset();
}

ICallInfoItem *CallMonitor::FindCall(const PhoneCallInfo *info) const
{
    for (ICallInfoItem *call : { m_firstIncoming.Get(), m_secondIncoming.Get(), m_current.Get(), m_other.Get() })
    {
        if (IsSameCall(info, call))
        {
            return call;
        }
    }
    return nullptr;
}

HRESULT CallMonitor::CreateCall(const PhoneCallInfo *info, ICallInfoItem **call)
{
    ScopedLock lock(m_lock);
    return CreateCallInfoItem(info, call);
}

//
// These three leave out the second ringing call
//
HRESULT CallMonitor::OnLineInfoChanged()
{
    ScopedLock lock(m_lock);
    for (ICallInfoItem *call : { m_firstIncoming.Get(), m_current.Get(), m_other.Get() })
    {
        HRESULT hr = UpdateLineInfo(call);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

HRESULT CallMonitor::UpdateLineInfo(ICallInfoItem *call)
{
    ScopedLock lock(m_lock);
    ComPtr<ICallInfoItem> reference = call;
    HRESULT hr = call != nullptr ? call->UpdateLineInfo() : S_OK;
    return FAILED(hr) ? hr : S_OK;
}

HRESULT CallMonitor::OnServiceInfoChanged()
{
    ScopedLock lock(m_lock);
    for (ICallInfoItem *call : { m_firstIncoming.Get(), m_current.Get(), m_other.Get() })
    {
        HRESULT hr = UpdateServiceInfo(call);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

HRESULT CallMonitor::UpdateServiceInfo(ICallInfoItem *call)
{
    ScopedLock lock(m_lock);
    ComPtr<ICallInfoItem> reference = call;
    HRESULT hr = call != nullptr ? call->UpdateServiceInfo() : S_OK;
    return FAILED(hr) ? hr : S_OK;
}

HRESULT CallMonitor::OnActionsChanged()
{
    ScopedLock lock(m_lock);
    for (ICallInfoItem *call : { m_firstIncoming.Get(), m_current.Get(), m_other.Get() })
    {
        HRESULT hr = UpdateActions(call);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

HRESULT CallMonitor::UpdateActions(ICallInfoItem *call)
{
    ScopedLock lock(m_lock);
    HRESULT hr = call != nullptr ? call->UpdateActions() : S_OK;
    return FAILED(hr) ? hr : S_OK;
}

HRESULT CallMonitor::OnWifiCallDropped()
{
    ScopedLock lock(m_lock);
    if (m_count != 0 && IsCallDropToastDue(time(nullptr)))
    {
        HRESULT hr = ShowWifiCallDropToast();
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}
