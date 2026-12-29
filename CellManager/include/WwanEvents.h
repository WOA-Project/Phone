/*++

Module Name:

    WwanEvents.h

Abstract:

    Events of the provider Microsoft-Windows-WWAN-SVC-EVENTS that the executor
    and its requests write. Their messages are in the resources of the WWAN
    service.

--*/

#pragma once

#include <evntprov.h>

//
// The WWAN service registers the provider when it starts.
//
ULONG WwanEventsRegister();
void WwanEventsUnregister();

bool WwanEventEnabled(const EVENT_DESCRIPTOR& descriptor);
void WwanEventWrite(const EVENT_DESCRIPTOR& descriptor, EVENT_DATA_DESCRIPTOR *data, ULONG count);

//
// Id, version, channel, level, opcode, task, keyword.
//
__declspec(selectany) extern const EVENT_DESCRIPTOR WwanUICCOperation =
    {0x300C, 0, 0x10, 4, 0, 0, 0x8000400000002020};
__declspec(selectany) extern const EVENT_DESCRIPTOR WwanUICCOperationError =
    {0x300D, 0, 0x10, 2, 0, 0, 0x8000400000002020};
__declspec(selectany) extern const EVENT_DESCRIPTOR WwanUICCAsyncCallback =
    {0x300E, 0, 0x10, 4, 0, 0, 0x8000400000002020};
__declspec(selectany) extern const EVENT_DESCRIPTOR WwanUICCAsyncCallbackError =
    {0x300F, 0, 0x10, 2, 0, 0, 0x8000400000002020};
__declspec(selectany) extern const EVENT_DESCRIPTOR NoNotiAsyncCellularCmdCallbackFailed =
    {0x3070, 0, 0x10, 2, 0, 0, 0x8000400000000000};
__declspec(selectany) extern const EVENT_DESCRIPTOR AuthChallengeRequest =
    {0x2FC7, 0, 0x10, 4, 0, 0x13, 0x8000400000000000};
