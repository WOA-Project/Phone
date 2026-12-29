/*++

Module Name:

    Telemetry.h

Abstract:

    The TraceLogging provider of CellManager. Every event begins with a number
    that counts the events of the process.

--*/

#pragma once

#include <winmeta.h>
#include <TraceLoggingProvider.h>

#ifndef MICROSOFT_KEYWORD_MEASURES
#define MICROSOFT_KEYWORD_MEASURES 0x0000400000000000
#endif

//
// Microsoft.Windows.CellCore.MobileBroadband.Service
//
TRACELOGGING_DECLARE_PROVIDER(g_hCellTelemetryProvider);

extern volatile LONG64 g_TelemetrySequenceNumber;

//
// The number is used up even if nobody listens.
//
inline ULONG64 NextTelemetrySequenceNumber()
{
    return (ULONG64)InterlockedIncrement64(&g_TelemetrySequenceNumber);
}
