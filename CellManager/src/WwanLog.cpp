/*++

Module Name:

    WwanLog.cpp

Abstract:

    The log of the WWAN service, provider Microsoft-Windows-WWAN-SVC-EVENTS. The
    code from that service still writes to it. The messages are in wwansvc.dll.

--*/

#include "pch.h"
#include "WwanEvents.h"
#include "WwanTypes.h"

namespace
{
const GUID WwanEventsProviderId =
    {0x3CB40AAA, 0x1145, 0x4FB8, {0xB2, 0x7B, 0x7E, 0x30, 0xF0, 0x45, 0x43, 0x16}};

const UCHAR DiagnosticChannel = 0x10;
const ULONGLONG DiagnosticKeyword = 0x8000000000000000;

REGHANDLE g_wwanEvents;

void WriteMessage(USHORT id, USHORT interfaceEventId, UCHAR level, PCSTR function, const GUID *interfaceId, PCWSTR format, va_list arguments)
{
    EVENT_DESCRIPTOR descriptor = {
        (interfaceId != nullptr) ? interfaceEventId : id, 0, DiagnosticChannel, level, 0, 0, DiagnosticKeyword};

    if (!WwanEventEnabled(descriptor))
    {
        return;
    }

    WCHAR message[1024] = {};
    _vsnwprintf_s(message, _TRUNCATE, format, arguments);

    EVENT_DATA_DESCRIPTOR data[3];
    ULONG count = 0;
    EventDataDescCreate(&data[count++], function, (ULONG)strlen(function) + 1);
    if (interfaceId != nullptr)
    {
        EventDataDescCreate(&data[count++], interfaceId, sizeof(*interfaceId));
    }
    EventDataDescCreate(&data[count++], message, (ULONG)(wcslen(message) + 1) * sizeof(WCHAR));
    WwanEventWrite(descriptor, data, count);
}
}

ULONG WwanEventsRegister()
{
    return EventRegister(&WwanEventsProviderId, nullptr, nullptr, &g_wwanEvents);
}

void WwanEventsUnregister()
{
    if (g_wwanEvents != 0)
    {
        EventUnregister(g_wwanEvents);
        g_wwanEvents = 0;
    }
}

bool WwanEventEnabled(const EVENT_DESCRIPTOR& descriptor)
{
    return (g_wwanEvents != 0) && EventEnabled(g_wwanEvents, &descriptor);
}

void WwanEventWrite(const EVENT_DESCRIPTOR& descriptor, EVENT_DATA_DESCRIPTOR *data, ULONG count)
{
    if (g_wwanEvents != 0)
    {
        EventWrite(g_wwanEvents, &descriptor, count, data);
    }
}

void WwanLog::Error(PCSTR function, const GUID *interfaceId, PCWSTR format, ...)
{
    va_list arguments;

    va_start(arguments, format);
    WriteMessage(1001, 1006, TRACE_LEVEL_ERROR, function, interfaceId, format, arguments);
    va_end(arguments);
}

void WwanLog::Warning(PCSTR function, const GUID *interfaceId, PCWSTR format, ...)
{
    va_list arguments;

    va_start(arguments, format);
    WriteMessage(1002, 1007, TRACE_LEVEL_WARNING, function, interfaceId, format, arguments);
    va_end(arguments);
}

void WwanLog::Info(PCSTR function, const GUID *interfaceId, PCWSTR format, ...)
{
    va_list arguments;

    va_start(arguments, format);
    WriteMessage(1004, 1008, TRACE_LEVEL_INFORMATION, function, interfaceId, format, arguments);
    va_end(arguments);
}
