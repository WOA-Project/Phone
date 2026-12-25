/*++

Module Name:

    CallErrors.cpp

Abstract:

    Says why a call did not get through, as CallProgress of the 19564 service did, and offers to
    change the setting that is in the way.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "ChannelInternal.h"
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace
{
const DWORD chinaGeoId = 45;

//
// Of CellularAPI.dll
//
MIDL_INTERFACE("d484ee3b-3cef-47bf-b5b5-2f1d6bb77750")
AirplaneMode : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    SetAirplaneModeState(int on) = 0;
};

const GUID CLSID_AirplaneMode = {
    0x677561f9, 0x50fc, 0x4b24, {0x92, 0x1d, 0xea, 0xcb, 0x89, 0x70, 0x60, 0x59}};

void
TurnOffAirplaneMode(const GUID &)
{
    const HRESULT apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    {
        ComPtr<AirplaneMode> mode;
        HRESULT hr =
            CoCreateInstance(CLSID_AirplaneMode, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&mode));
        if (SUCCEEDED(hr))
        {
            hr = mode->SetAirplaneModeState(FALSE);
        }
        if (FAILED(hr))
        {
            Log("airplane mode stays on: %08lx", hr);
        }
    }
    if (SUCCEEDED(apartment))
    {
        CoUninitialize();
    }
}

void
TurnOnVideoCalling(const GUID &id)
{
    IUnknown *line;
    LineState *state;
    if (FAILED(FindLine(id, &line, &state)))
    {
        return;
    }
    OldCellularLine *cellular = nullptr;
    HRESULT hr = line->QueryInterface(IID_CellularLine, reinterpret_cast<void **>(&cellular));
    if (SUCCEEDED(hr))
    {
        hr = cellular->SetVideoCallingSetting(TRUE, TRUE,
                                              operationMark | NewOperation(ChangeVideoSet, id));
    }
    if (FAILED(hr))
    {
        Log("video calling stays off: %08lx", hr);
    }
    SafeRelease(cellular);
    line->Release();
    state->Release();
}

bool
HasSeveralLines()
{
    Guard guard;
    int count = 0;
    for (const LineEntry &e : g_lines)
    {
        count += e.Line != nullptr;
    }
    return count > 1;
}
} // namespace

/*++

Routine Description:

    The error for the reason a call ended with. CallErrorNone: it ended as calls do.

--*/

CallError
ErrorOfEndReason(DWORD reason,
                 bool serviceOn)
{
    static const struct
    {
        BYTE Reason, Error;
        bool NeedsService; // without service that is the real cause
    } errors[] = {
        {3, CallErrorUnreachable, true},
        {5, CallErrorSimLocked, true},
        {6, CallErrorNoNetwork, true},
        {7, CallErrorEmergencyOnly, true},
        {8, CallErrorRejected, true},
        {12, CallErrorFixedDialing, true},
        {16, CallErrorServiceOff, false},
        {18, CallErrorFailed, false},
        {21, CallErrorSimBlocked, false},
        {24, CallErrorRoaming, false},
        {26, CallErrorVideoOff, false},
        {28, CallErrorWifiOff, false},
    };

    for (const auto &e : errors)
    {
        if (e.Reason == reason)
        {
            return e.NeedsService && !serviceOn ? CallErrorServiceOff
                                                : static_cast<CallError>(e.Error);
        }
    }
    return CallErrorNone;
}

/*++

Routine Description:

    The error for a call that could not even be started.

--*/

CallError
ErrorOfDialResult(HRESULT result,
                  bool serviceOn)
{
    if (!serviceOn)
    {
        return CallErrorServiceOff;
    }
    switch (static_cast<DWORD>(result))
    {
    case 0x83A20001:
        return ErrorOfEndReason(3, true);
    case 0x83A20004:
        return ErrorOfEndReason(12, true);
    case 0x83A20005:
        return ErrorOfEndReason(18, true);
    case 0x83A20006:
        return ErrorOfEndReason(6, true);
    case 0x83A20007:
        return ErrorOfEndReason(7, true);
    case 0x83A20008:
        return ErrorOfEndReason(21, true);
    case 0x83A20009:
        return ErrorOfEndReason(5, true);
    case 0x83A2000A:
        return ErrorOfEndReason(16, true);
    case 0x83A2000B:
        return ErrorOfEndReason(28, true);
    case 0x83A2000C:
        return CallErrorPriorityCall;
    }
    return CallErrorFailed;
}

/*++

Routine Description:

    Returns false for an error that has no dialog.

--*/

bool
CallErrorDialog(CallError error,
                const GUID &line,
                PhoneDialog &dialog)
{
    UINT title = 10073, text = 0; // "Can't connect"
    dialog = PhoneDialog();
    dialog.Line = line;
    dialog.Buttons = {PhoneText(10091)}; // OK
    switch (error)
    {
    case CallErrorFailed:
    case CallErrorUnreachable:
        text = 10074;
        break;
    case CallErrorNoNetwork:
        text = 10081;
        break;
    case CallErrorEmergencyOnly:
        text = 10082;
        break;
    case CallErrorRejected:
        text = 10078;
        break;
    case CallErrorTooManyCalls:
        text = 10072;
        break;
    case CallErrorTransfer:
        text = 10084;
        break;
    case CallErrorFixedDialing:
        text = 10069;
        break;
    case CallErrorPriorityCall:
        text = 50200;
        break;
    case CallErrorServiceOff:
        title = 10108;
        text = 10109;
        dialog.Buttons = {PhoneText(10110), PhoneText(10111)};
        dialog.Chosen = TurnOffAirplaneMode;
        break;
    case CallErrorRoaming:
        title = 50008;
        text = HasSeveralLines() ? 50024 : 50009;
        dialog.Buttons = {PhoneText(50010), PhoneText(10092)};
        dialog.Link = L"ms-settings:network-cellular";
        break;
    case CallErrorVideoOff:
        title = 50030;
        text = 50031;
        dialog.Buttons = {PhoneText(50032), PhoneText(50033)};
        dialog.Chosen = TurnOnVideoCalling;
        break;
    case CallErrorWifiOff:
    {
        const bool china = GetUserGeoID(GEOCLASS_NATION) == chinaGeoId; // there it is WLAN
        title = china ? TextWlanTitle : TextWifiTitle;
        text = china ? TextWlan : TextWifi;
        break;
    }
    default:
        return false;
    }
    dialog.Title = PhoneText(title);
    dialog.Text = PhoneText(text);
    return true;
}

void
ShowCallError(CallError error,
              const GUID &line)
{
    PhoneDialog dialog;
    if (error == CallErrorNone)
    {
        return;
    }
    if (!CallErrorDialog(error, line, dialog))
    {
        Log("no dialog for call error %u", error); // the original asked for the PIN of the SIM
        return;
    }
    ShowPhoneDialog(dialog);
}
