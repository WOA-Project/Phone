/*++

Module Name:

    Diagnostics.h

Abstract:

    How the original reports what must not happen.

--*/

#pragma once

//
// Writes NET_FATAL_ERROR (Microsoft-WindowsPhone-Net-Debug) and ends the
// process, so that the service control manager starts it again.
//
void __FatalError(const char *file, ULONG line, const char *function, ULONG error);

//
// An assertion that release builds only count (telemetry) and then ignore.
//
void MicrosoftTelemetryAssertTriggeredNoArgs();

#define CELL_ASSERT(Expression) \
    ((Expression) ? (void)0 : MicrosoftTelemetryAssertTriggeredNoArgs())

//
// RtlPublishWnfStateData and the other functions of ntdll return NTSTATUS; the
// classes around them pass it on with the facility bit of HRESULT_FROM_NT.
//
inline HRESULT HResultFromNtStatus(NTSTATUS status)
{
    return (HRESULT)(status | FACILITY_NT_BIT);
}

//
// The error of a Windows function as HRESULT.
//
inline HRESULT HResultFromLastError()
{
    return HRESULT_FROM_WIN32(GetLastError());
}
