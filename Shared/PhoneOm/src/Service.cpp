/*++

Module Name:

    Service.cpp

Abstract:

    Service messages of the network, emergency callback mode, the capabilities of a line and
    what the user answered to a notification.

Environment:

    User mode, ARM64

--*/

#include "PhoneOmInternal.h"

HRESULT
ReadText(DWORD command,
         const GUID *line,
         WCHAR *text,
         UINT size)
{
    ChannelReply reply;
    if (!text || !size)
    {
        return E_POINTER;
    }
    *text = 0;
    HRESULT hr = SendCommand(command, line, 0, 0, nullptr, reply);
    return FAILED(hr) ? hr : CopyText(text, size, reply.Text);
}

extern "C"
{
HRESULT STDAPICALLTYPE
PhoneGetNetworkAlert(WCHAR *text,
                     UINT size)
{
    TRY_INBOX(PhoneGetNetworkAlert, text, size);
    return ReadText(ChannelGetNetworkAlert, nullptr, text, size);
}

HRESULT STDAPICALLTYPE
PhoneExitEmergencyMode(const GUID *line)
{
    TRY_INBOX(PhoneExitEmergencyMode, line);
    return line ? SendChange(ChannelExitEmergencyMode, line, 0, 0, nullptr) : E_POINTER;
}

HRESULT STDAPICALLTYPE
PhoneRefreshEcbmState()
{
    if (InboxHas("PhoneRefreshEcbmState"))
    {
        return ForwardToInbox("PhoneRefreshEcbmState");
    }
    ChannelReply reply;
    return SendCommand(ChannelRefreshEmergencyMode, nullptr, 0, 0, nullptr, reply);
}

HRESULT STDAPICALLTYPE
PhoneLineAddCapabilities(int capabilities,
                         const GUID *line)
{
    TRY_INBOX(PhoneLineAddCapabilities, capabilities, line);
    ChannelReply reply;
    return line ? SendCommand(ChannelSetLineCapabilities, line, capabilities, 1, nullptr, reply)
                : E_POINTER;
}

HRESULT STDAPICALLTYPE
PhoneLineRemoveCapabilities(int capabilities,
                            const GUID *line)
{
    TRY_INBOX(PhoneLineRemoveCapabilities, capabilities, line);
    ChannelReply reply;
    return line ? SendCommand(ChannelSetLineCapabilities, line, capabilities, 0, nullptr, reply)
                : E_POINTER;
}

/*++

Routine Description:

    What the user typed or pressed in a notification of the phone service is kept until the
    program asks for it. The notifications and the answers are the business of the adapter. The
    caller frees everything with CoTaskMemFree.

--*/

HRESULT STDAPICALLTYPE
RetrieveSystemNotificationCallbackPayload(const WCHAR *id,
                                          LPWSTR *arguments,
                                          void **input,
                                          ULONG *count)
{
    TRY_INBOX(RetrieveSystemNotificationCallbackPayload, id, arguments, input, count);
    if (!id || !arguments || !input || !count)
    {
        return E_POINTER;
    }
    *arguments = nullptr;
    *input = nullptr;
    *count = 0;
    if (!g_initialized)
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_READY);
    }
    ChannelReply reply;
    HRESULT hr = SendCommand(ChannelTakeNotification, nullptr, 0, 0, id, reply);
    if (FAILED(hr))
    {
        return hr;
    }
    auto copy = [](const std::wstring &text)
    {
        LPWSTR result = static_cast<LPWSTR>(CoTaskMemAlloc((text.size() + 1) * sizeof(WCHAR)));
        if (result)
        {
            memcpy(result, text.c_str(), (text.size() + 1) * sizeof(WCHAR));
        }
        return result;
    };

    struct Input
    {
        LPWSTR Key, Value;
    };

    Input *inputs =
        reply.A ? static_cast<Input *>(CoTaskMemAlloc(reply.A * sizeof(Input))) : nullptr;
    std::vector<std::wstring> parts(1);
    for (const WCHAR *c = reply.Text2; *c; c++)
    {
        if (*c == channelSeparator)
        {
            parts.emplace_back();
        }
        else
        {
            parts.back() += *c;
        }
    }
    parts.resize(reply.A * 2);
    *arguments = copy(reply.Text);
    bool good = *arguments && (inputs || !reply.A);
    for (DWORD i = 0; inputs && i < reply.A; i++)
    {
        inputs[i] = {copy(parts[i * 2]), copy(parts[i * 2 + 1])};
        good = good && inputs[i].Key && inputs[i].Value;
    }
    *input = inputs;
    *count = inputs ? reply.A : 0;
    if (good)
    {
        return S_OK;
    }
    for (DWORD i = 0; i < *count; i++)
    {
        CoTaskMemFree(inputs[i].Key);
        CoTaskMemFree(inputs[i].Value);
    }
    CoTaskMemFree(inputs);
    CoTaskMemFree(*arguments);
    *arguments = nullptr;
    *input = nullptr;
    *count = 0;
    return E_OUTOFMEMORY;
}
} // extern "C"
