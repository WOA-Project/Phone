/*++

Module Name:

    PhoneEvents.cpp

Abstract:

    What CallProgress and PhoneWnfPublisher need of Windows: news of the phone service, its
    calls, WNF and airplane mode.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "CallProgress.h"
#include "PhoneWnfPublisher.h"
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace
{
const CLSID CLSID_RadioManagement = {
    0x677561f9, 0x50fc, 0x4b24, {0x92, 0x1d, 0xea, 0xcb, 0x89, 0x70, 0x60, 0x59}};
const IID IID_AirplaneMode = {
    0xd484ee3b, 0x3cef, 0x47bf, {0xb5, 0xb5, 0x2f, 0x1d, 0x6b, 0xb7, 0x77, 0x50}};

struct IAirplaneMode : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE SetAirplaneModeState(BOOL on) = 0;
};

//
// PH_DIAL_PARAMETERS, the same size in 23595 and 29712
//
const DWORD DialHasName = 0x20;

struct DialParameters
{
    DWORD Flags;
    PCWSTR Number;
    PCWSTR Name;
    UINT64 Unused[3];
    GUID Line;
    BYTE Rest[24];
};
static_assert(sizeof(DialParameters) == 88, "DialParameters");
static_assert(offsetof(DialParameters, Line) == 48, "DialParameters::Line");

using Dial = HRESULT(STDAPICALLTYPE *)(const DialParameters *, DWORD *callId);
using AddListener = HRESULT(STDAPICALLTYPE *)(PhoneListenerCallback, const int *, UINT, ULONG_PTR, void **);
using RemoveListener = HRESULT(STDAPICALLTYPE *)(void *);
using GetState = HRESULT(STDAPICALLTYPE *)(void **calls, UINT *count, CallCounts *counts);
using FreeCalls = void(STDAPICALLTYPE *)(void *calls, UINT count);
using ImpersonateUser = HRESULT(STDAPICALLTYPE *)(void *reserved);
using GetFirstLine = HRESULT(STDAPICALLTYPE *)(GUID *line);
using PublishWnf = LONG(NTAPI *)(UINT64 state, const GUID *type, const void *data, ULONG size, const void *scope);

template <class Function>
Function PhoneOmFunction(PCSTR name)
{
    static const HMODULE module = LoadLibraryExW(L"PhoneOm.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return (module != nullptr) ? reinterpret_cast<Function>(reinterpret_cast<void *>(GetProcAddress(module, name)))
                               : nullptr;
}
}

HRESULT AddPhoneListener(PhoneListenerCallback callback, const int *events, UINT count, ULONG_PTR context,
                         void **listener)
{
    const auto function = PhoneOmFunction<AddListener>("PhoneAddListener");
    return (function != nullptr) ? function(callback, events, count, context, listener)
                                 : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
}

HRESULT RemovePhoneListener(void *listener)
{
    const auto function = PhoneOmFunction<RemoveListener>("PhoneRemoveListener");
    return (function != nullptr) ? function(listener) : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
}

//
// The service shows the calls of an app only to its user, so this asks as the user.
//
HRESULT ReadCallCounts(CallCounts& counts)
{
    const auto getState = PhoneOmFunction<GetState>("PhoneGetState");
    const auto freeCalls = PhoneOmFunction<FreeCalls>("PhoneFreeCallInfo");
    const auto impersonate = PhoneUtilFunction<ImpersonateUser>("ImpersonateSignedInUser");
    if ((getState == nullptr) || (freeCalls == nullptr))
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }

    void *calls = nullptr;
    UINT count = 0;
    const bool impersonated = (impersonate != nullptr) && SUCCEEDED(impersonate(nullptr));
    const HRESULT hr = getState(&calls, &count, &counts);
    if (impersonated)
    {
        RevertToSelf();
    }
    if (calls != nullptr)
    {
        freeCalls(calls, count);
    }
    return hr;
}

//
// PhoneController::Dial. The service has it, but takes it only from its clients, and it is the
// user who calls.
//
HRESULT DialPhoneNumber(const GUID& line, PCWSTR number, PCWSTR name)
{
    const auto dial = PhoneOmFunction<Dial>("PhoneDial");
    const auto impersonate = PhoneUtilFunction<ImpersonateUser>("ImpersonateSignedInUser");
    if (dial == nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }

    DialParameters parameters = {};
    parameters.Flags = (name != nullptr) ? DialHasName : 0;
    parameters.Number = number;
    parameters.Name = name;
    parameters.Line = line;
    DWORD callId = 0;
    const bool impersonated = (impersonate != nullptr) && SUCCEEDED(impersonate(nullptr));
    const HRESULT hr = dial(&parameters, &callId);
    if (impersonated)
    {
        RevertToSelf();
    }
    return hr;
}

void PublishWnfState(UINT64 state, DWORD value)
{
    static const auto publish = reinterpret_cast<PublishWnf>(reinterpret_cast<void *>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlPublishWnfStateData")));
    if (publish != nullptr)
    {
        publish(state, nullptr, &value, sizeof(value), nullptr);
    }
}

bool GetFirstCellularLine(GUID& line)
{
    static const auto function = PhoneUtilFunction<GetFirstLine>("GetZerothCellularPhoneLineId");
    line = {};
    if (function != nullptr)
    {
        function(&line);
    }
    return line != GUID_NULL;
}

HRESULT TurnOffAirplaneMode()
{
    ComPtr<IAirplaneMode> mode;
    const HRESULT hr = CoCreateInstance(CLSID_RadioManagement, nullptr, CLSCTX_INPROC_SERVER, IID_AirplaneMode,
                                        reinterpret_cast<void **>(mode.GetAddressOf()));
    return SUCCEEDED(hr) ? mode->SetAirplaneModeState(FALSE) : hr;
}
