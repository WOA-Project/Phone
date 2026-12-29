/*++

Module Name:

    Diagnostics.cpp

Abstract:

    Fatal errors and ignored assertions.

--*/

#include "pch.h"
#include <evntprov.h>
#include <intrin.h>

namespace
{
//
// Microsoft-WindowsPhone-Net-Debug
//
const GUID NetDebugProvider =
    {0x3bbab918, 0x1710, 0x4768, {0x82, 0xb6, 0xa2, 0xdc, 0x58, 0xd3, 0xd1, 0xea}};

const EVENT_DESCRIPTOR NetFatalError = {100, 0, 0, 2, 0, 1, 1};

//
// KUSER_SHARED_DATA.KdDebuggerEnabled
//
const volatile UCHAR& KdDebuggerEnabled = *reinterpret_cast<const volatile UCHAR *>(0x7FFE02D4);
}

void __FatalError(const char *file, ULONG line, const char *function, ULONG error)
{
    REGHANDLE provider;
    if (EventRegister(&NetDebugProvider, nullptr, nullptr, &provider) == ERROR_SUCCESS)
    {
        //
        // The original counts two bytes for each character of both strings.
        //
        EVENT_DATA_DESCRIPTOR data[4];
        EventDataDescCreate(&data[0], file ? file : "NULL", file ? 2 * (ULONG)(strlen(file) + 1) : 5);
        EventDataDescCreate(&data[1], &line, sizeof(line));
        EventDataDescCreate(&data[2], function ? function : "NULL", function ? 2 * (ULONG)(strlen(function) + 1) : 5);
        EventDataDescCreate(&data[3], &error, sizeof(error));
        EventWrite(provider, &NetFatalError, ARRAYSIZE(data), data);
        EventUnregister(provider);
    }

    if (!IsDebuggerPresent() && ((KdDebuggerEnabled & 3) != 3))
    {
        __fastfail(FAST_FAIL_FATAL_APP_EXIT);
    }
    DebugBreak();
}

void MicrosoftTelemetryAssertTriggeredNoArgs()
{
}
