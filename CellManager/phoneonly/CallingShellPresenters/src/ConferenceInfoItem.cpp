/*++

Module Name:

    ConferenceInfoItem.cpp

Abstract:

    The item of a conference. It asks the phone service for the calls in it whenever something about
    them is wanted, and has no number or picture of its own.

Environment:

    User mode, ARM64

--*/

#include "CallInfoItemClass.h"
#include "ResourceText.h"

namespace
{
//
// The calls of a conference as PhoneOm gives them
//
class ConferenceCalls
{
public:
    ConferenceCalls() = default;
    ConferenceCalls(const ConferenceCalls&) = delete;
    ConferenceCalls& operator=(const ConferenceCalls&) = delete;

    ~ConferenceCalls()
    {
        if (m_calls != nullptr)
        {
            PhoneFreeCallInfo(m_calls, m_count);
        }
    }

    HRESULT Get(PhoneCallId conference)
    {
        return PhoneGetCallsInConference(&conference, &m_calls, &m_count);
    }

    const PhoneCallInfo *begin() const { return m_calls; }
    const PhoneCallInfo *end() const { return m_calls + m_count; }

private:
    PhoneCallInfo *m_calls = nullptr;
    UINT m_count = 0;
};
}

HRESULT ConferenceInfoItem::Initialize(const PhoneCallInfo &info)
{
    HRESULT hr = CallInfoItem::Initialize();
    if (FAILED(hr))
    {
        return hr;
    }
    m_connectTime = info.ConnectTime;
    m_hasConnectTime = info.HasConnectTime;
    return S_OK;
}

//
// Not ICallInfoItem, though the slots are the same
//
IFACEMETHODIMP ConferenceInfoItem::QueryInterface(REFIID iid, void **object)
{
    if (object == nullptr)
    {
        return E_POINTER;
    }
    *object = nullptr;
    if (iid != __uuidof(IUnknown) && iid != __uuidof(IConferenceInfoItem))
    {
        return E_NOINTERFACE;
    }
    AddRef();
    *object = static_cast<ICallInfoItem*>(this);
    return S_OK;
}

IFACEMETHODIMP ConferenceInfoItem::Update(const PhoneCallInfo *info)
{
    CallInfoItem::Update(info);

    BOOL connectTimeChanged;
    {
        ScopedLock lock(m_lock);
        connectTimeChanged = UpdateConnectTime();
        m_info.StartTime = m_connectTime;
    }

    HRESULT hr = Notify(CallChangedParticipants);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = Notify(CallChangedConferenceUpdated);
    if (FAILED(hr))
    {
        return hr;
    }
    return connectTimeChanged ? Notify(CallChangedStartTime) : S_OK;
}

//
// The conference lasts since the first of its calls was answered. That is looked up once.
//
BOOL ConferenceInfoItem::UpdateConnectTime()
{
    ScopedLock lock(m_lock);
    if (m_hasConnectTime)
    {
        return FALSE;
    }

    ConferenceCalls calls;
    calls.Get(m_info.Conference);

    BOOL found = FALSE;
    FILETIME earliest = { MAXDWORD, MAXDWORD };
    for (const PhoneCallInfo &call : calls)
    {
        if (call.HasConnectTime != 0)
        {
            found = TRUE;
            if (CompareFileTime(&call.ConnectTime, &earliest) == -1)
            {
                earliest = call.ConnectTime;
            }
        }
    }
    if (found)
    {
        m_connectTime = earliest;
        m_hasConnectTime = TRUE;
    }
    return found;
}

IFACEMETHODIMP_(PhoneCallId) ConferenceInfoItem::GetCallId()
{
    return GetConferenceId();
}

IFACEMETHODIMP_(PhoneCallId) ConferenceInfoItem::GetConferenceId()
{
    return Read(m_info.Conference);
}

//
// The original loads the text into a text of its own and drops it, so name stays as it was
//
IFACEMETHODIMP ConferenceInfoItem::GetDisplayName(Text *)
{
    Text text;
    return LoadResourceText(L"IDS_CONFERENCE_CALLNAME", &text);
}

IFACEMETHODIMP ConferenceInfoItem::GetNumber(Text *number)
{
    return ClearText(number);
}

IFACEMETHODIMP ConferenceInfoItem::GetHiddenCallerText(Text *text)
{
    return ClearText(text);
}

IFACEMETHODIMP ConferenceInfoItem::GetNumberLabel(Text *label)
{
    return ClearText(label);
}

IFACEMETHODIMP_(int) ConferenceInfoItem::GetNumberType()
{
    return UnknownNumberType;
}

IFACEMETHODIMP ConferenceInfoItem::GetContactId(PhoneContactId *contact)
{
    *contact = {};
    return S_OK;
}

IFACEMETHODIMP ConferenceInfoItem::GetPicturePath(Text *path)
{
    return ClearText(path);
}

IFACEMETHODIMP ConferenceInfoItem::GetRingtonePath(Text *path)
{
    return ClearText(path);
}

IFACEMETHODIMP_(BOOL) ConferenceInfoItem::IsConference()
{
    return TRUE;
}

IFACEMETHODIMP ConferenceInfoItem::GetParticipants(TextList *names, NumberList *calls, NumberList *remotelyHeld)
{
    ScopedLock lock(m_lock);

    ConferenceCalls members;
    HRESULT hr = members.Get(m_info.Conference);
    if (FAILED(hr))
    {
        return hr;
    }

    //
    // The original does not empty the third list
    //
    if (names != nullptr)
    {
        names->Clear();
    }
    if (calls != nullptr)
    {
        calls->Clear();
    }

    for (const PhoneCallInfo &member : members)
    {
        if (names != nullptr)
        {
            Text name;
            hr = BuildDisplayName(member, &name, nullptr);
            if (FAILED(hr))
            {
                return hr;
            }
            if (!names->Append(name))
            {
                return E_OUTOFMEMORY;
            }
        }
        if (calls != nullptr && !calls->Append(member.Id))
        {
            return E_OUTOFMEMORY;
        }
        if (remotelyHeld != nullptr && !remotelyHeld->Append(member.IsRemotelyHeld))
        {
            return E_OUTOFMEMORY;
        }
    }
    return S_OK;
}

IFACEMETHODIMP_(BOOL) ConferenceInfoItem::IsForwarded()
{
    return FALSE;
}

IFACEMETHODIMP ConferenceInfoItem::GetForwardedFrom(Text *number)
{
    return ClearText(number);
}

IFACEMETHODIMP_(BOOL) ConferenceInfoItem::IsVideoCall()
{
    ScopedLock lock(m_lock);

    ConferenceCalls members;
    if (SUCCEEDED(members.Get(m_info.Conference)))
    {
        for (const PhoneCallInfo &member : members)
        {
            if (member.Kind == CallKindVideo)
            {
                return TRUE;
            }
        }
    }
    return FALSE;
}

IFACEMETHODIMP ConferenceInfoItem::GetNumberLocation(Text *text)
{
    return ClearText(text);
}

IFACEMETHODIMP ConferenceInfoItem::GetText416(Text *text)
{
    return ClearText(text);
}

IFACEMETHODIMP ConferenceInfoItem::GetOriginLocation(Text *text)
{
    return ClearText(text);
}

IFACEMETHODIMP ConferenceInfoItem::GetOriginDescription(Text *text)
{
    return ClearText(text);
}

IFACEMETHODIMP_(BOOL) ConferenceInfoItem::IsEmergencyCall()
{
    return FALSE;
}

//
// Also if it has no calls or they cannot be read
//
IFACEMETHODIMP_(BOOL) ConferenceInfoItem::IsNetworkConference()
{
    ScopedLock lock(m_lock);

    ConferenceCalls members;
    if (SUCCEEDED(members.Get(m_info.Conference)))
    {
        for (const PhoneCallInfo &member : members)
        {
            if (member.IsNetworkConference == 0)
            {
                return FALSE;
            }
        }
    }
    return TRUE;
}

IFACEMETHODIMP ConferenceInfoItem::RepeatCallerIdLookup()
{
    ScopedLock lock(m_lock);

    ConferenceCalls members;
    HRESULT hr = members.Get(m_info.Conference);
    if (FAILED(hr))
    {
        return hr;
    }
    for (const PhoneCallInfo &member : members)
    {
        hr = PhoneReinitiateCallerIdLookup(&member.Id);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

HRESULT CreateConferenceInfoItem(const PhoneCallInfo *info, ICallInfoItem **item)
{
    *item = nullptr;
    Microsoft::WRL::ComPtr<ConferenceInfoItem> made = Microsoft::WRL::Make<ConferenceInfoItem>();
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = made->Initialize(*info);
    if (FAILED(hr))
    {
        return hr;
    }
    *item = made.Detach();
    return S_OK;
}
