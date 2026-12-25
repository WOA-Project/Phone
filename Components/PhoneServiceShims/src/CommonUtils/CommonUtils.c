/*++

Module Name:

    CommonUtils.c

Abstract:

    Looks up the web address of the phone's Family Room service.

    MessagingDataModel uses it to recognise Family Room addresses. There is no endpoint
    directory on desktop, so the lookup fails and the caller reports the error.

Environment:

    User mode, ARM and ARM64. Built without the C runtime

--*/

#include <windows.h>

HRESULT WINAPI
NexusQueryServiceEndpointUrl(const WCHAR *PrimaryName,
                             const WCHAR *SecondaryName,
                             BOOL Refresh,
                             void *PrimaryUrl,
                             void *SecondaryUrl)
{
    UNREFERENCED_PARAMETER(PrimaryName);
    UNREFERENCED_PARAMETER(SecondaryName);
    UNREFERENCED_PARAMETER(Refresh);
    UNREFERENCED_PARAMETER(PrimaryUrl);
    UNREFERENCED_PARAMETER(SecondaryUrl);
    return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
}
