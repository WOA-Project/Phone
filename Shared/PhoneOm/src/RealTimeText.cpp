/*++

Module Name:

    RealTimeText.cpp

Abstract:

    Text during calls (RTT).

Environment:

    User mode, ARM64

--*/

#include "PhoneOmInternal.h"

extern "C"
{
HRESULT STDAPICALLTYPE
PhoneAcceptUpgradingRealTimeTextCall(const int *call)
{
    TRY_INBOX(PhoneAcceptUpgradingRealTimeTextCall, call);
    return SendCallCommand(ChannelRealTimeText, call, ChannelTextAccept);
}

HRESULT STDAPICALLTYPE
PhoneUpgradeToRealTimeTextCall(const int *call)
{
    TRY_INBOX(PhoneUpgradeToRealTimeTextCall, call);
    return SendCallCommand(ChannelRealTimeText, call, ChannelTextUpgrade);
}

HRESULT STDAPICALLTYPE
PhoneDowngradeFromRealTimeTextCall(const int *call)
{
    TRY_INBOX(PhoneDowngradeFromRealTimeTextCall, call);
    return SendCallCommand(ChannelRealTimeText, call, ChannelTextDowngrade);
}

HRESULT STDAPICALLTYPE
PhoneSendRealTimeTextData(const int *call,
                          const WCHAR *text)
{
    TRY_INBOX(PhoneSendRealTimeTextData, call, text);
    HRESULT hr = S_OK;
    if (!call || !text)
    {
        return E_POINTER;
    }
    while (SUCCEEDED(hr) && *text)
    {
        //
        // The provider takes nine characters at a time. A pair that makes one character stays
        // together.
        //
        WCHAR part[10] = {};
        size_t length = wcsnlen(text, 9);
        if (length == 9 && IS_HIGH_SURROGATE(text[8]))
        {
            length--;
        }
        memcpy(part, text, length * sizeof(WCHAR));
        hr = SendCallCommand(ChannelRealTimeText, call, ChannelTextSend, part);
        text += length;
    }
    return hr;
}

HRESULT STDAPICALLTYPE
PhoneGetDeviceRealTimeTextEnabled(int *enabled)
{
    TRY_INBOX(PhoneGetDeviceRealTimeTextEnabled, enabled);
    HRESULT hr = GetSetting(ChannelRealTimeTextFeature, enabled);
    if (SUCCEEDED(hr))
    {
        *enabled = *enabled == 1 || *enabled == 2;
    }
    return hr;
}

HRESULT STDAPICALLTYPE
PhoneGetDeviceRealTimeTextAutomaticEnabled(int *enabled)
{
    TRY_INBOX(PhoneGetDeviceRealTimeTextAutomaticEnabled, enabled);
    HRESULT hr = GetSetting(ChannelRealTimeTextFeature, enabled);
    if (SUCCEEDED(hr))
    {
        *enabled = *enabled == 2;
    }
    return hr;
}
} // extern "C"
