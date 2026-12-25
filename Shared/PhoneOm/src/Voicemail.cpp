/*++

Module Name:

    Voicemail.cpp

Abstract:

    Call forwarding, caller ID, the voicemail number and visual voicemail.

Environment:

    User mode, ARM64

--*/

#include "PhoneOmInternal.h"

namespace
{
HRESULT
GetVoicemailSetup(const GUID *line,
                  int *complete,
                  int *supported)
{
    ChannelReply reply;
    if (!line || (!complete && !supported))
    {
        return E_POINTER;
    }
    HRESULT hr = SendCommand(ChannelGetVoicemailSetup, line, 0, 0, nullptr, reply);
    if (complete)
    {
        *complete = SUCCEEDED(hr) && reply.A;
    }
    if (supported)
    {
        *supported = SUCCEEDED(hr) && reply.B;
    }
    return hr;
}

} // namespace

extern "C"
{
HRESULT STDAPICALLTYPE
PhoneRefreshCallForwardingState(const GUID *line)
{
    TRY_INBOX(PhoneRefreshCallForwardingState, line);
    return SendCommand(ChannelRefreshCallForwarding, line);
}

HRESULT STDAPICALLTYPE
PhoneModifyCallForwarding(const GUID *line,
                          int on,
                          const WCHAR *number,
                          int kind)
{
    TRY_INBOX(PhoneModifyCallForwarding, line, on, number, kind);
    return line ? SendChange(ChannelSetCallForwarding, line, on != 0,
                             kind == 1 || kind == 2 ? kind : 0, number)
                : E_POINTER;
}

HRESULT STDAPICALLTYPE
PhoneInitiateRetrievalOfCIDRestrictionSupport(const GUID *line)
{
    //
    // Only asks the network for a fresh answer; the answer itself is a flag in the service
    // info, which is still there. CallsSettings.dll gives up on every setting of the SIM if
    // this fails.
    //
    TRY_INBOX(PhoneInitiateRetrievalOfCIDRestrictionSupport, line);
    SendCommand(ChannelQueryCallerIdSupport, line);
    return S_OK;
}

/*++

Routine Description:

    The number of the network comes first, then the one of the user.

--*/

HRESULT STDAPICALLTYPE
PhoneGetVoicemailNumberAndOverrideInfo(const WCHAR *line,
                                       WCHAR *number,
                                       UINT numberSize,
                                       WCHAR *own,
                                       UINT ownSize,
                                       int *overridden)
{
    TRY_INBOX(PhoneGetVoicemailNumberAndOverrideInfo, line, number, numberSize, own, ownSize,
              overridden);
    ChannelReply reply;
    if (!line || !number || !own || !overridden)
    {
        return E_POINTER;
    }
    HRESULT hr = SendCommand(ChannelGetVoicemailNumbers, nullptr, 0, 0, line, reply);
    if (FAILED(hr))
    {
        return hr;
    }
    if (wcslen(reply.Text) >= numberSize || wcslen(reply.Text2) >= ownSize)
    {
        return ErrorTooSmall;
    }
    wcscpy_s(number, numberSize, reply.Text);
    wcscpy_s(own, ownSize, reply.Text2);
    *overridden = reply.A != 0;
    return S_OK;
}

HRESULT STDAPICALLTYPE
PhoneModifyVoicemailAddress(const GUID *line,
                            int overridden,
                            const WCHAR *number)
{
    TRY_INBOX(PhoneModifyVoicemailAddress, line, overridden, number);
    return line ? SendChange(ChannelSetVoicemailNumber, line, overridden != 0, 0, number)
                : E_POINTER;
}

HRESULT STDAPICALLTYPE
PhoneCallVoicemail(const GUID *line)
{
    TRY_INBOX(PhoneCallVoicemail, line);
    ChannelReply state;
    if (!line)
    {
        return E_POINTER;
    }
    HRESULT hr = SendCommand(ChannelGetLineState, line, 0, 0, nullptr, state);
    if (FAILED(hr))
    {
        return hr;
    }
    if (!*state.Text2)
    {
        ChannelReply shown;
        SendCommand(ChannelShowNoVoicemail, line, 0, 0, nullptr, shown);
        return ErrorNotFound;
    }

    struct
    {
        DWORD Flags[2];
        const WCHAR *Number;
        const WCHAR *Name;
        UINT64 Zero[3];
        GUID Line;
        UINT64 Rest[3];
    } dial = {};

    static_assert(sizeof(dial) == 88 && offsetof(decltype(dial), Line) == 48, "dial parameters");
    DWORD call = 0;
    dial.Number = state.Text2;
    dial.Line = *line;
    return ForwardToInbox("PhoneDial", static_cast<const void *>(&dial), &call);
}

HRESULT STDAPICALLTYPE
PhoneSupportsLocalVvmConfig(const GUID *line,
                            int *supported)
{
    TRY_INBOX(PhoneSupportsLocalVvmConfig, line, supported);
    return GetVoicemailSetup(line, nullptr, supported);
}

HRESULT STDAPICALLTYPE
PhoneIsVvmSetupComplete(const GUID *line,
                        int *complete)
{
    TRY_INBOX(PhoneIsVvmSetupComplete, line, complete);
    return GetVoicemailSetup(line, complete, nullptr);
}

HRESULT STDAPICALLTYPE
PhoneMarkVvmSetupComplete(const GUID *line,
                          int complete)
{
    TRY_INBOX(PhoneMarkVvmSetupComplete, line, complete);
    return SendCommand(ChannelSetVoicemailSetup, line, complete != 0);
}

HRESULT STDAPICALLTYPE
PhoneActivateVisualVoicemail(const GUID *line)
{
    TRY_INBOX(PhoneActivateVisualVoicemail, line);
    return SendCommand(ChannelActivateVoicemail, line, 1);
}

HRESULT STDAPICALLTYPE
PhoneDeactivateVisualVoicemail(const GUID *line)
{
    TRY_INBOX(PhoneDeactivateVisualVoicemail, line);
    return SendCommand(ChannelActivateVoicemail, line, 0);
}

HRESULT STDAPICALLTYPE
PhoneGetVisualVoicemailBranding(const GUID *line,
                                WCHAR *text,
                                UINT size)
{
    TRY_INBOX(PhoneGetVisualVoicemailBranding, line, text, size);
    return line ? ReadText(ChannelGetVoicemailBranding, line, text, size) : E_POINTER;
}

HRESULT STDAPICALLTYPE
PhoneStartVisualVoicemailSync(const GUID *line,
                              ULONG reason)
{
    TRY_INBOX(PhoneStartVisualVoicemailSync, line, reason);
    return SendCommand(ChannelSyncVoicemail, line, reason);
}

HRESULT STDAPICALLTYPE
PhoneMarkDataAffinityNotificationSeen(const GUID *line)
{
    TRY_INBOX(PhoneMarkDataAffinityNotificationSeen, line);
    return SendCommand(ChannelMarkDataAffinitySeen, line);
}

HRESULT STDAPICALLTYPE
PhoneSaveVvmPassword(const GUID *line,
                     const WCHAR *password)
{
    TRY_INBOX(PhoneSaveVvmPassword, line, password);
    ChannelReply reply;
    return line && password ? SendCommand(ChannelSetVoicemailPassword, line, 0, 0, password, reply)
                            : E_POINTER;
}

/*++

Routine Description:

    Only a line that is set up for visual voicemail has a connection. 4: none

--*/

HRESULT STDAPICALLTYPE
PhoneGetProviderLineVvmConnectivityState(const GUID *line,
                                         int *state)
{
    TRY_INBOX(PhoneGetProviderLineVvmConnectivityState, line, state);
    ChannelReply reply;
    if (!line || !state)
    {
        return E_POINTER;
    }
    *state = 4;
    HRESULT hr = SendCommand(ChannelGetLineState, line, 0, 0, nullptr, reply);
    const DWORD provisioning = reply.D >> 8 & 0xFF;
    if (SUCCEEDED(hr) && (provisioning == 3 || provisioning == 4))
    {
        *state = reply.D >> 16 & 0xFF;
    }
    return hr;
}

/*++

Routine Description:

    The line names an object that gives access to the messages.

--*/

HRESULT STDAPICALLTYPE
PhoneGetVisualVoicemailAccessor(const GUID *line,
                                IUnknown **accessor)
{
    TRY_INBOX(PhoneGetVisualVoicemailAccessor, line, accessor);
    static const GUID accessorId = {
        0x7b5c5900, 0x132c, 0x4446, {0x8b, 0xbb, 0xf5, 0xbb, 0x39, 0x33, 0x3c, 0xc5}};

    struct Accessor : IUnknown
    {
        virtual void STDMETHODCALLTYPE
        Slot3() = 0;
        virtual void STDMETHODCALLTYPE
        Slot4() = 0;
        virtual HRESULT STDMETHODCALLTYPE
        Open(LPCWSTR path) = 0;
    };

    ChannelReply reply;
    GUID id;
    Accessor *object = nullptr;
    if (!line || !accessor)
    {
        return E_POINTER;
    }
    *accessor = nullptr;
    HRESULT hr = SendCommand(ChannelGetVoicemailAccessor, line, 0, 0, nullptr, reply);
    if (SUCCEEDED(hr))
    {
        hr = CLSIDFromString(reply.Text2, &id);
    }
    if (SUCCEEDED(hr))
    {
        hr = CoCreateInstance(id, nullptr, CLSCTX_INPROC_SERVER, accessorId,
                              reinterpret_cast<void **>(&object));
    }
    if (SUCCEEDED(hr))
    {
        hr = object->Open(reply.Text);
    }
    if (SUCCEEDED(hr))
    {
        *accessor = object;
    }
    else if (object)
    {
        object->Release();
    }
    return hr;
}
} // extern "C"
