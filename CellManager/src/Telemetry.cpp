/*++

Module Name:

    Telemetry.cpp

Abstract:

    The TraceLogging provider of CellManager.

--*/

#include "pch.h"
#include "Telemetry.h"

//
// {5A454DB4-0839-4EE5-8157-1E54F6EEF842}, in the group of Microsoft telemetry.
//
TRACELOGGING_DEFINE_PROVIDER(
    g_hCellTelemetryProvider,
    "Microsoft.Windows.CellCore.MobileBroadband.Service",
    (0x5a454db4, 0x0839, 0x4ee5, 0x81, 0x57, 0x1e, 0x54, 0xf6, 0xee, 0xf8, 0x42),
    TraceLoggingOptionGroup(0x4f50731a, 0x89cf, 0x4782, 0xb3, 0xe0, 0xdc, 0xe8, 0xc9, 0x04, 0x76, 0xba));

volatile LONG64 g_TelemetrySequenceNumber;
