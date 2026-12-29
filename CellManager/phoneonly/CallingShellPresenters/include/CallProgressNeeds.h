/*++

Module Name:

    CallProgressNeeds.h

Abstract:

    What the call progress presenter uses from phone DLLs that no other header has

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>
#include <hstring.h>
#include "EventSinks.h"

//
// PhoneUtil.dll
//
struct __declspec(novtable) IAudioHardwareHelper : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE StartKeypadMode() = 0;                                //  3
    virtual HRESULT STDMETHODCALLTYPE StopKeypadMode() = 0;                                 //  4
    virtual HRESULT STDMETHODCALLTYPE Shutdown() = 0;                                       //  5
};

//
// What PhoneGetCellularApiComponentInfo fills. Only two fields are known.
//
struct SimComponentInfo
{
    DWORD Flags;                    // 0       bit 5: SettingsName is there
    BYTE Unknown4[104];             // 4
    WCHAR SettingsName[10];         // 108     the key of the SIM below PerSIMSettings
};
static_assert(sizeof(SimComponentInfo) == 128, "SimComponentInfo");
const DWORD SimComponentHasSettingsName = 0x20;

extern "C"
{
HRESULT STDAPICALLTYPE CreateAudioHardwareHelper(IAudioHardwareHelper **helper);
BOOL STDAPICALLTYPE IsTTYEnabled();

//
// The text is freed with LocalFree
//
HRESULT STDAPICALLTYPE PhoneLineIdToUrlEscapedString(const GUID *line, PWSTR *text);

//
// ext-ms-onecore-orientation-l1-1-0.dll: which way the phone is held. Desktop Windows does not have it.
//
typedef void (*DeviceOrientationCallback)(void *context, DWORD orientation);
HRESULT STDAPICALLTYPE DeviceOrientationInit(DeviceOrientationCallback callback, void *context, HANDLE *handle);
HRESULT STDAPICALLTYPE DeviceOrientationStart(HANDLE handle);
HRESULT STDAPICALLTYPE DeviceOrientationStop(HANDLE handle);
HRESULT STDAPICALLTYPE DeviceOrientationDeinit(HANDLE handle);
}
