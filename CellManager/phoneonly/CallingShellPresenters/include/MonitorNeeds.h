/*++

Module Name:

    MonitorNeeds.h

Abstract:

    What the ringtone manager and the reminders to call back need of PhoneOm.dll, PhoneUtil.dll and
    slice 4 and what had no header when they were written

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include "Launcher.h"             // GetLocalTimeLater

//
// PH_CELLULAR_COMPONENT_INFO, as far as it is known
//
struct PhoneCellularInfo
{
    DWORD Flags;
    BYTE Unknown4[104];
    WCHAR SimId[16];                    // 0x6c    names the settings of the SIM
};
static_assert(sizeof(PhoneCellularInfo) == 140, "PhoneCellularInfo");

const DWORD CellularInfoHasSimId = 0x20;

extern "C"
{
//
// PhoneOm.dll
//
BOOL STDAPICALLTYPE ShouldPlayCallWaitingTone(const GUID *line);

//
// PhoneUtil.dll. The tones of the network standard, by country. The text of the first one must not be freed.
//
PCWSTR STDAPICALLTYPE Get3GPPInCallToneDefault(int tone);
HRESULT STDAPICALLTYPE Get3GPPInCallToneForTypeAndMcc(int tone, DWORD mcc, PWSTR sound, UINT size);
}

const int InCallToneCallWaiting = 0;

//
// PhoneUtil.dll. Free the text with LocalFree.
//
extern "C" HRESULT STDAPICALLTYPE PhoneLineIdToString(const GUID *line, PWSTR *text);
