/*++

Module Name:

    CallInfoItem.cpp

Abstract:

    What a call item knows: creation, listeners and the reading of the call record. See
    CallInfoItemUpdate.cpp for how the record gets in and CallInfoItemCommands.cpp for what can be
    done with the call.

Environment:

    User mode, ARM64

--*/

#include "CallInfoItemClass.h"
#include "CallInfoFields.h"
#include "ResourceText.h"

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;

namespace
{
const CLSID PhoneAppsClass = { 0xb9e511fc, 0xe364, 0x497a, { 0xa1, 0x21, 0xb7, 0xb3, 0x61, 0x2c, 0xed, 0xce } };
const DWORD PhoneAppsContext = CLSCTX_INPROC_SERVER | CLSCTX_INPROC_HANDLER | CLSCTX_LOCAL_SERVER | CLSCTX_REMOTE_SERVER;

class ScopedBstr
{
public:
    ScopedBstr() = default;
    explicit ScopedBstr(PCWSTR text) : m_text(SysAllocString(text)) {}
    ~ScopedBstr() { SysFreeString(m_text); }
    ScopedBstr(const ScopedBstr&) = delete;
    ScopedBstr& operator=(const ScopedBstr&) = delete;

    BSTR Get() const { return m_text; }
    BSTR *Receive() { return &m_text; }

private:
    BSTR m_text = nullptr;
};

HRESULT AssignText(PCWSTR source, Text *text)
{
    return text->Assign(source != nullptr ? source : L"") ? S_OK : E_OUTOFMEMORY;
}

//
// "{...}": the product id of an app from the store. Everything else is an app id.
//
HRESULT ParseProductId(PCWSTR text, GUID *product)
{
    WCHAR copy[39];
    if (text == nullptr)
    {
        return E_INVALIDARG;
    }
    if (text[0] != L'{' || wcscpy_s(copy, text) != 0 || FAILED(CLSIDFromString(copy, product)))
    {
        return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    }
    return S_OK;
}
}

bool NumberList::Append(DWORD number)
{
    if (m_count == m_capacity)
    {
        size_t capacity = m_capacity / 4 * 7 + 8;
        DWORD *numbers = static_cast<DWORD*>(realloc(m_numbers, capacity * sizeof(DWORD)));
        if (numbers == nullptr)
        {
            return false;
        }
        m_numbers = numbers;
        m_capacity = capacity;
    }
    m_numbers[m_count++] = number;
    return true;
}

HRESULT TypedText::Append(const Text &text)
{
    const WCHAR backspace = 8;
    try
    {
        if (!m_characters.empty())
        {
            m_characters.pop_back();
        }

        for (size_t index = 0; index < text.Length(); index++)
        {
            //
            // With nothing to delete the original keeps the backspace as a character
            //
            WCHAR character = text.Get()[index];
            if (character == backspace && !m_characters.empty())
            {
                m_characters.pop_back();
                continue;
            }
            if (m_characters.size() >= MaximumLength)
            {
                m_characters.erase(m_characters.begin());
            }
            m_characters.push_back(character);
        }

        if (!m_characters.empty())
        {
            m_characters.push_back(L'\0');
        }
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }
    return S_OK;
}

HRESULT CreateCallInfoItem(ICallInfoItem **item)
{
    *item = nullptr;
    ComPtr<CallInfoItem> made = Make<CallInfoItem>();
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = made->Initialize();
    if (FAILED(hr))
    {
        return hr;
    }
    *item = made.Detach();
    return S_OK;
}

HRESULT CreateCallInfoItem(const PhoneCallInfo *info, ICallInfoItem **item)
{
    HRESULT hr = info->Conference != 0 ? CreateConferenceInfoItem(info, item) : CreateCallInfoItem(item);
    if (FAILED(hr))
    {
        return hr;
    }

    //
    // What fails here stays empty until the next change of the call
    //
    (*item)->Update(info);
    (*item)->UpdateLineInfo();
    (*item)->UpdateServiceInfo();
    (*item)->UpdateActions();
    return S_OK;
}

CallInfoItem::~CallInfoItem()
{
    if (m_phoneApiReady)
    {
        PhoneAPIUninitialize();
    }
}

HRESULT CallInfoItem::Initialize()
{
    if (!m_phoneApiReady)
    {
        HRESULT hr = PhoneAPIInitialize();
        if (FAILED(hr))
        {
            return hr;
        }
        m_phoneApiReady = true;
    }

    m_info = {};
    m_info.State = CallStateEnded;
    m_watchedFields = DefaultWatchedFields;

    HRESULT hr = CreateBrandingInfo(&m_branding);
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP CallInfoItem::AddListener(ICallInfoItemListener *listener)
{
    ScopedLock lock(m_lock);
    return m_listeners.Add(listener);
}

IFACEMETHODIMP CallInfoItem::RemoveListener(ICallInfoItemListener *listener)
{
    ScopedLock lock(m_lock);
    return m_listeners.Remove(listener);
}

//
// The listeners are called without the lock. The original reports an error if the thread still has it.
//
HRESULT CallInfoItem::Notify(CallInfoChange change)
{
    EventSinks<ICallInfoItemListener>::List listeners;
    {
        ScopedLock lock(m_lock);
        HRESULT hr = m_listeners.Copy(&listeners);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    for (const ComPtr<ICallInfoItemListener> &listener : listeners)
    {
        ComPtr<ICallInfoItem> item(this);
        listener->OnCallInfoChanged(item.Get(), change);
    }
    return S_OK;
}

HRESULT CallInfoItem::ClearText(Text *text)
{
    text->Clear();
    return S_OK;
}

HRESULT CallInfoItem::ReadText(PCWSTR field, Text *text)
{
    ScopedLock lock(m_lock);
    return AssignText(field, text);
}

HRESULT CallInfoItem::ReadTime(const FILETIME &field, FILETIME *time)
{
    ScopedLock lock(m_lock);
    *time = field;
    return S_OK;
}

IFACEMETHODIMP_(PhoneCallId) CallInfoItem::GetCallId()
{
    return Read(m_info.Id);
}

//
// The original reports an error here if the record says that the call is a conference
//
IFACEMETHODIMP_(PhoneCallId) CallInfoItem::GetConferenceId()
{
    return 0;
}

IFACEMETHODIMP CallInfoItem::GetDisplayName(Text *name)
{
    ScopedLock lock(m_lock);
    if (m_info.IsConferenceParticipant != 0)
    {
        return LoadResourceText(L"IDS_CONFERENCE_CALLNAME", name);
    }
    return name->Assign(m_displayName) ? S_OK : E_OUTOFMEMORY;
}

IFACEMETHODIMP CallInfoItem::GetNumber(Text *number)
{
    ScopedLock lock(m_lock);
    if (IsNetworkConference())
    {
        return LoadResourceText(L"IDS_CONFERENCE_CALLNAME", number);
    }
    if (m_info.IsConferenceParticipant != 0)
    {
        return number->Assign(m_displayName) ? S_OK : E_OUTOFMEMORY;
    }
    return m_info.CallerId == CallerIdAvailable ? AssignText(m_info.Number, number) : ClearText(number);
}

IFACEMETHODIMP CallInfoItem::GetHiddenCallerText(Text *text)
{
    ScopedLock lock(m_lock);
    if (m_info.CallerId > CallerIdState1)
    {
        return ClearText(text);
    }

    WCHAR hidden[64] = {};
    GetDisplayNameFromCallInformation(nullptr, nullptr, CallerIdFlags(m_info.CallerId), hidden, ARRAYSIZE(hidden));
    return AssignText(hidden, text);
}

IFACEMETHODIMP CallInfoItem::GetNumberLabel(Text *label)
{
    ScopedLock lock(m_lock);
    return m_info.CallerId == CallerIdAvailable ? AssignText(m_info.NumberLabel, label) : ClearText(label);
}

IFACEMETHODIMP_(int) CallInfoItem::GetNumberType()
{
    ScopedLock lock(m_lock);
    if (m_info.NumberLabel[0] == L'\0' || m_info.CallerId != CallerIdAvailable)
    {
        return UnknownNumberType;
    }
    return m_info.NumberType;
}

IFACEMETHODIMP_(BOOL) CallInfoItem::IsCallerIdAvailable()
{
    ScopedLock lock(m_lock);
    return m_info.CallerId == CallerIdAvailable;
}

IFACEMETHODIMP CallInfoItem::GetContactId(PhoneContactId *contact)
{
    ScopedLock lock(m_lock);
    *contact = m_info.CallerId == CallerIdAvailable ? m_info.Contact : PhoneContactId();
    return S_OK;
}

IFACEMETHODIMP_(PhoneCallState) CallInfoItem::GetState()
{
    return Read(m_info.State);
}

IFACEMETHODIMP_(PhoneCallEndReason) CallInfoItem::GetEndReason()
{
    return Read(m_info.EndReason);
}

IFACEMETHODIMP_(DWORD) CallInfoItem::GetValue6588()
{
    return Read(m_info.Value6588);
}

IFACEMETHODIMP_(DWORD) CallInfoItem::GetRealTimeTextState()
{
    return Read(m_info.RealTimeTextState);
}

IFACEMETHODIMP_(PhoneUpgradeState) CallInfoItem::GetUpgradeState()
{
    return Read(m_info.Upgrade);
}

IFACEMETHODIMP_(PhoneCallKind) CallInfoItem::GetKind()
{
    return m_info.Kind;
}

IFACEMETHODIMP CallInfoItem::GetPicturePath(Text *path)
{
    ScopedLock lock(m_lock);
    return m_info.CallerId == CallerIdAvailable ? AssignText(m_info.PicturePath, path) : ClearText(path);
}

IFACEMETHODIMP CallInfoItem::GetRingtonePath(Text *path)
{
    return ReadText(m_info.RingtonePath, path);
}

IFACEMETHODIMP CallInfoItem::GetStartTime(FILETIME *time)
{
    return ReadTime(m_info.StartTime, time);
}

IFACEMETHODIMP CallInfoItem::GetEndTime(FILETIME *time)
{
    return ReadTime(m_info.EndTime, time);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::HasSystemType6Or8()
{
    return Read(m_systemType6Or8);
}

IFACEMETHODIMP CallInfoItem::GetText1912(Text *text)
{
    return ReadText(m_info.Text1912, text);
}

IFACEMETHODIMP_(DWORD) CallInfoItem::GetValue3032()
{
    return Read(m_info.Value3032);
}

IFACEMETHODIMP_(GUID) CallInfoItem::GetLine()
{
    return Read(m_info.Line);
}

IFACEMETHODIMP_(int) CallInfoItem::GetTechnology()
{
    return Read(m_service.Technology);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::IsConference()
{
    return FALSE;
}

IFACEMETHODIMP CallInfoItem::GetParticipants(TextList *, NumberList *, NumberList *)
{
    return S_OK;
}

IFACEMETHODIMP CallInfoItem::GetBrandingText(Text *text)
{
    ScopedLock lock(m_lock);
    return text->Assign(m_brandingText) ? S_OK : E_OUTOFMEMORY;
}

IFACEMETHODIMP CallInfoItem::GetBrandingLogo(Text *path)
{
    ScopedLock lock(m_lock);
    return AssignText(m_branding->GetLogo(), path);
}

IFACEMETHODIMP_(DWORD) CallInfoItem::GetVideoPreconditions()
{
    return Read(m_info.VideoPreconditions);
}

IFACEMETHODIMP CallInfoItem::GetAudioCodec(DWORD *codec)
{
    *codec = Read(m_info.AudioCodec);
    return S_OK;
}

IFACEMETHODIMP CallInfoItem::GetVideoQuality(DWORD *quality)
{
    *quality = Read(m_info.VideoQuality);
    return S_OK;
}

IFACEMETHODIMP_(DWORD) CallInfoItem::GetVideoCapabilities()
{
    return Read(m_info.VideoCapabilities);
}

IFACEMETHODIMP_(DWORD) CallInfoItem::GetVideoRequest()
{
    return Read(m_info.VideoRequest);
}

IFACEMETHODIMP_(DWORD) CallInfoItem::GetVideoRequestResult()
{
    return Read(m_info.VideoRequestResult);
}

IFACEMETHODIMP_(DWORD) CallInfoItem::GetValue3800()
{
    return Read(m_info.Value3800);
}

IFACEMETHODIMP CallInfoItem::GetValue3804(DWORD *result)
{
    *result = Read(m_info.Value3804);
    return S_OK;
}

IFACEMETHODIMP_(DWORD) CallInfoItem::GetValue3808()
{
    return Read(m_info.Value3808);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::HasFlagBit5()
{
    ScopedLock lock(m_lock);
    return (m_info.Flags & CallFlagBit5) != 0;
}

IFACEMETHODIMP CallInfoItem::SetMark1()
{
    ScopedLock lock(m_lock);
    m_mark1 = TRUE;
    return S_OK;
}

IFACEMETHODIMP_(BOOL) CallInfoItem::HasMark1()
{
    return Read(m_mark1);
}

IFACEMETHODIMP_(void) CallInfoItem::SetMark2()
{
    ScopedLock lock(m_lock);
    m_mark2 = TRUE;
}

IFACEMETHODIMP_(BOOL) CallInfoItem::HasMark2()
{
    return Read(m_mark2);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::IsForwarded()
{
    ScopedLock lock(m_lock);
    return (m_info.Flags & CallFlagForwarded) != 0;
}

IFACEMETHODIMP_(BOOL) CallInfoItem::HasFlagBit7()
{
    ScopedLock lock(m_lock);
    return (m_info.Flags & CallFlagBit7) != 0;
}

IFACEMETHODIMP_(BOOL) CallInfoItem::IsWaitingCall()
{
    return Read(m_waiting);
}

IFACEMETHODIMP CallInfoItem::GetTime3004(FILETIME *time)
{
    return ReadTime(m_info.Time3004, time);
}

IFACEMETHODIMP CallInfoItem::GetForwardedFrom(Text *number)
{
    ScopedLock lock(m_lock);
    return m_info.CallerId == CallerIdState3 ? ClearText(number) : AssignText(m_info.ForwardedFrom, number);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::IsNameFromNumber()
{
    return Read(m_nameFromNumber);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::IsVideoCall()
{
    ScopedLock lock(m_lock);
    return m_info.Kind == CallKindVideo;
}

IFACEMETHODIMP_(BOOL) CallInfoItem::IsRealTimeTextCall()
{
    ScopedLock lock(m_lock);
    return m_info.Kind == CallKindRealTimeText;
}

IFACEMETHODIMP CallInfoItem::GetNumberLocation(Text *text)
{
    return ReadText(m_info.NumberLocation, text);
}

IFACEMETHODIMP CallInfoItem::GetText416(Text *text)
{
    return ReadText(m_info.Text416, text);
}

IFACEMETHODIMP CallInfoItem::GetOriginLocation(Text *text)
{
    return ReadText(m_info.OriginLocation, text);
}

IFACEMETHODIMP CallInfoItem::GetOriginDescription(Text *text)
{
    return ReadText(m_info.OriginDescription, text);
}

IFACEMETHODIMP_(DWORD) CallInfoItem::GetBlockState()
{
    return Read(m_info.BlockState);
}

IFACEMETHODIMP CallInfoItem::GetBlockingAppId(Text *id)
{
    ScopedLock lock(m_lock);
    if (!IsBlocked())
    {
        id->Clear();
        return E_UNEXPECTED;
    }
    return AssignText(m_info.BlockText, id);
}

IFACEMETHODIMP CallInfoItem::GetBlockReason(Text *reason)
{
    return ReadText(m_info.Text3518, reason);
}

//
// The reason is given from the first '#' on, which is the way to name a resource of the app. Without
// one it is empty.
//
IFACEMETHODIMP CallInfoItem::GetBlockingAppTexts(Text *name, Text *reason)
{
    ScopedLock lock(m_lock);

    ComPtr<IPhoneApp> app;
    HRESULT hr = FindBlockingApp(&app);
    if (FAILED(hr))
    {
        return hr;
    }

    ScopedBstr appName;
    ScopedBstr unused;
    hr = app->GetTexts(appName.Receive(), unused.Receive());
    if (FAILED(hr))
    {
        return hr;
    }

    Text foundName;
    hr = AssignText(appName.Get(), &foundName);
    if (FAILED(hr))
    {
        return hr;
    }

    Text blockReason;
    hr = GetBlockReason(&blockReason);
    if (FAILED(hr))
    {
        return hr;
    }

    PCWSTR mark = wcschr(blockReason.Get(), L'#');
    Text foundReason;
    hr = AssignText(mark, &foundReason);
    if (FAILED(hr))
    {
        return hr;
    }

    name->Swap(foundName);
    reason->Swap(foundReason);
    return S_OK;
}

HRESULT CallInfoItem::CreateAppsById(IPhoneAppsById **apps)
{
    return CoCreateInstance(PhoneAppsClass, nullptr, PhoneAppsContext, IID_PPV_ARGS(apps));
}

HRESULT CallInfoItem::CreateAppsByProduct(IPhoneAppsByProduct **apps)
{
    return CoCreateInstance(PhoneAppsClass, nullptr, PhoneAppsContext, IID_PPV_ARGS(apps));
}

HRESULT CallInfoItem::FindBlockingApp(IPhoneApp **app)
{
    Text id;
    HRESULT hr = GetBlockingAppId(&id);
    if (FAILED(hr))
    {
        return hr;
    }

    GUID product = GUID_NULL;
    if (SUCCEEDED(ParseProductId(id.Get(), &product)))
    {
        ComPtr<IPhoneAppsByProduct> apps;
        hr = CreateAppsByProduct(&apps);
        if (FAILED(hr))
        {
            return hr;
        }
        ComPtr<IUnknown> found;
        hr = apps->GetApp(product, &found);
        if (FAILED(hr))
        {
            return hr;
        }
        ComPtr<IPhoneApp> foundApp;
        if (found != nullptr)
        {
            found->QueryInterface(IID_PPV_ARGS(&foundApp));
        }
        if (foundApp == nullptr)
        {
            return E_NOINTERFACE;
        }
        *app = foundApp.Detach();
        return S_OK;
    }

    ComPtr<IPhoneAppsById> apps;
    hr = CreateAppsById(&apps);
    if (FAILED(hr))
    {
        return hr;
    }
    ScopedBstr appId(id.Get());
    if (appId.Get() == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    ComPtr<IPhoneApp> found;
    hr = apps->GetApp(appId.Get(), &found);
    if (FAILED(hr))
    {
        return hr;
    }
    *app = found.Detach();
    return S_OK;
}

IFACEMETHODIMP CallInfoItem::GetText3844(Text *text)
{
    return ReadText(m_info.Text3844, text);
}

IFACEMETHODIMP CallInfoItem::GetText4100(Text *text)
{
    return ReadText(m_info.Text4100, text);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::IsOutgoing()
{
    ScopedLock lock(m_lock);
    return m_info.Direction == 2;
}

IFACEMETHODIMP_(BOOL) CallInfoItem::IsBlocked()
{
    ScopedLock lock(m_lock);
    return m_info.BlockState != 0;
}

IFACEMETHODIMP_(BOOL) CallInfoItem::IsBlockedWithValue5244()
{
    ScopedLock lock(m_lock);
    return IsBlocked() && m_info.Value5244 != 0;
}

IFACEMETHODIMP_(BOOL) CallInfoItem::IsUnblockedVideoCall()
{
    ScopedLock lock(m_lock);
    return m_info.Kind == CallKindVideo && !IsBlocked();
}

IFACEMETHODIMP_(BOOL) CallInfoItem::IsVideoRequested()
{
    ScopedLock lock(m_lock);
    return m_info.VideoRequest == 1 || m_info.VideoRequest == 2;
}

IFACEMETHODIMP_(DWORD) CallInfoItem::HasSeveralSims()
{
    ScopedLock lock(m_lock);
    return m_service.Capabilities & LineCapabilitySeveralSims;
}

IFACEMETHODIMP_(BOOL) CallInfoItem::IsEmergencyCall()
{
    ScopedLock lock(m_lock);
    return PhoneIsEmergencyNumber(m_info.Number);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::HasFlagBit2()
{
    ScopedLock lock(m_lock);
    return (m_info.Flags & CallFlagBit2) != 0;
}

IFACEMETHODIMP_(BOOL) CallInfoItem::HasFlagBit14()
{
    ScopedLock lock(m_lock);
    return (m_info.Flags & CallFlagBit14) != 0;
}

IFACEMETHODIMP_(BOOL) CallInfoItem::IsUpgradePreparing()
{
    ScopedLock lock(m_lock);
    return m_info.Upgrade == UpgradeStatePreparing;
}

IFACEMETHODIMP_(BOOL) CallInfoItem::IsUpgradeConfirmationNeeded()
{
    ScopedLock lock(m_lock);
    return m_info.Upgrade == UpgradeStateConfirm && !m_upgradeCancelled;
}

IFACEMETHODIMP_(BOOL) CallInfoItem::SupportsHold()
{
    return Read(m_supportsHold);
}

IFACEMETHODIMP_(int) CallInfoItem::GetSimSlot()
{
    return Read(m_line.SimSlot);
}

IFACEMETHODIMP_(int) CallInfoItem::GetLineValue1752()
{
    return Read(m_line.Value1752);
}

IFACEMETHODIMP_(DWORD) CallInfoItem::GetValue6584()
{
    return Read(m_info.Value6584);
}

IFACEMETHODIMP_(DWORD) CallInfoItem::GetRecordingState()
{
    return Read(m_info.RecordingState);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::IsNetworkConference()
{
    return m_info.IsNetworkConference;
}

IFACEMETHODIMP_(PhoneCallTransferState) CallInfoItem::GetTransferState()
{
    return m_info.Transfer;
}

IFACEMETHODIMP CallInfoItem::GetText5252(Text *text)
{
    return ReadText(m_info.Text5252, text);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::IsRemotelyHeld()
{
    return m_info.IsRemotelyHeld;
}

IFACEMETHODIMP CallInfoItem::GetReceivedText(Text *text)
{
    return ReadText(m_info.ReceivedText, text);
}

IFACEMETHODIMP CallInfoItem::GetRemoteText(Text *text)
{
    return ReadText(m_remoteText.Get(), text);
}

IFACEMETHODIMP CallInfoItem::GetLocalText(Text *text)
{
    return ReadText(m_localText.Get(), text);
}

IFACEMETHODIMP CallInfoItem::AppendLocalText(const Text &text)
{
    ScopedLock lock(m_lock);
    m_localText.Append(text);
    return S_OK;
}

IFACEMETHODIMP CallInfoItem::AppendReceivedText()
{
    ScopedLock lock(m_lock);
    Text received;
    if (!received.Assign(m_info.ReceivedText))
    {
        return E_OUTOFMEMORY;
    }
    m_remoteText.Append(received);
    return S_OK;
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanDial()
{
    return Read(m_actions[PhoneActionDial]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanAnswer()
{
    return Read(m_actions[PhoneActionAnswer]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanReject()
{
    return Read(m_actions[PhoneActionReject]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanAnswerAndEnd()
{
    return Read(m_actions[PhoneActionAnswerAndEnd]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanEnd()
{
    return Read(m_actions[PhoneActionEnd]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanTurnSpeakerOn()
{
    return Read(m_actions[PhoneActionSpeakerOn]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanTurnSpeakerOff()
{
    return Read(m_actions[PhoneActionSpeakerOff]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanMute()
{
    return Read(m_actions[PhoneActionMute]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanUpgradeToRealTimeText()
{
    return Read(m_actions[PhoneActionUpgradeToRealTimeText]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanDowngradeFromRealTimeText()
{
    return Read(m_actions[PhoneActionDowngradeFromRealTimeText]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanUnmute()
{
    return Read(m_actions[PhoneActionUnmute]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanHold()
{
    return Read(m_actions[PhoneActionHold]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanResume()
{
    return Read(m_actions[PhoneActionResume]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanConference()
{
    return Read(m_actions[PhoneActionConference]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanFlash()
{
    return Read(m_actions[PhoneActionFlash]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanSwap()
{
    return Read(m_actions[PhoneActionSwap]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanTurnBluetoothOn()
{
    return Read(m_actions[PhoneActionBluetoothOn]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanTurnBluetoothOff()
{
    return Read(m_actions[PhoneActionBluetoothOff]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanTalkPrivately()
{
    return Read(m_actions[PhoneActionPrivate]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::IsDtmfWaitPending()
{
    ScopedLock lock(m_lock);
    return m_info.State != CallStateEnded && m_dtmfWaitPending;
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanDropFromConference()
{
    return Read(m_actions[PhoneActionDropFromConference]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanTurnLocalVideoOff()
{
    return Read(m_actions[PhoneActionLocalVideoOff]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanTurnLocalVideoOn()
{
    return Read(m_actions[PhoneActionLocalVideoOn]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanAddVideo()
{
    return Read(m_actions[PhoneActionAddVideo]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanDropVideo()
{
    return Read(m_actions[PhoneActionDropVideo]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanAcceptVideo()
{
    return Read(m_actions[PhoneActionAcceptVideo]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanRejectVideo()
{
    return Read(m_actions[PhoneActionRejectVideo]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanPauseVideo()
{
    return Read(m_actions[PhoneActionPauseVideo]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanStartRecording()
{
    return Read(m_actions[PhoneActionStartRecording]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanPauseRecording()
{
    return Read(m_actions[PhoneActionPauseRecording]);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::CanTransfer()
{
    return Read(m_actions[PhoneActionTransfer]);
}

IFACEMETHODIMP_(int) CallInfoItem::GetWiredHeadsetState()
{
    return Read(m_wiredHeadset);
}

IFACEMETHODIMP_(BOOL) CallInfoItem::IsValue4972Set()
{
    ScopedLock lock(m_lock);
    return m_info.Value4972 == 1 || m_info.Value4972 == 2;
}

IFACEMETHODIMP_(BOOL) CallInfoItem::IsEndRequested()
{
    return Read(m_endRequested);
}
