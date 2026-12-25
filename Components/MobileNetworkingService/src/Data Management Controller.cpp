/*++

Module Name:

    Data Management Controller.cpp

Abstract:

    TODO: abstract

Environment:

    User mode, ARM64

--*/

#include "Data Management Controller.h"
#include "pch.h"

GUID WWAN_PROFILE_SET_ALL = {
    0x31A32D76, 0xE07F, 0x499D, {0x8F, 0xA3, 0xDD, 0xA7, 0x3B, 0xA7, 0x70, 0x57}};

HRESULT
DataManagementController::Initialize(HANDLE g_ServiceStopEvent)
{
    HANDLE hClient = NULL;

    DWORD dwMaxClient = 1;
    DWORD dwCurVersion = 0;
    DWORD dwResult = ERROR_SUCCESS;

    int iterationMax = 5;
    int iteration = 0;

    WCHAR GuidString[40] = {};

    PWWAN_INTERFACE_INFO_LIST pIfList = NULL;

    dwResult = WwanOpenHandle(dwMaxClient, NULL, &dwCurVersion, &hClient);

    if (dwResult != ERROR_SUCCESS)
    {
        return HRESULT_FROM_WIN32(dwResult);
    }

    while (TRUE)
    {
        if (g_ServiceStopEvent != NULL)
        {
            if (WaitForSingleObject(g_ServiceStopEvent, 0) == WAIT_OBJECT_0)
            {
                break;
            }
        }

        if (pIfList != NULL)
        {
            WwanFreeMemory(pIfList);
            pIfList = NULL;
        }

        dwResult = WwanEnumerateInterfaces(hClient, NULL, &pIfList);

        if (dwResult != ERROR_SUCCESS)
        {
            break;
        }

        ++iteration;

        if (iteration > iterationMax)
        {
            break;
        }

        BOOL HasActivated = FALSE;

        for (DWORD i = 0; i < pIfList->dwNumberOfItems; ++i)
        {
            const WWAN_INTERFACE_INFO &pIfInfo = pIfList->InterfaceInfo[i];

            if (!StringFromGUID2(pIfInfo.InterfaceGuid, GuidString, ARRAYSIZE(GuidString)))
            {
                continue;
            }

            if (pIfInfo.InterfaceStatus.InterfaceState != WwanInterfaceStateAttached)
            {
                continue;
            }

            WWAN_DATA_ENABLEMENT de = {WWAN_PROFILE_SET_ALL, 1};

            dwResult =
                WwanSetInterface(hClient, &pIfInfo.InterfaceGuid, WwanIntfOpcodeDataEnablement,
                                 sizeof(WWAN_DATA_ENABLEMENT), &de, NULL, NULL, NULL);

            if (dwResult == ERROR_SUCCESS)
            {
                HasActivated = TRUE;
                break;
            }
        }

        if (HasActivated)
        {
            break;
        }

        if (g_ServiceStopEvent != NULL)
        {
            if (WaitForSingleObject(g_ServiceStopEvent, 5000) == WAIT_OBJECT_0)
            {
                break;
            }
        }
        else
        {
            Sleep(5000);
        }
    }

    if (pIfList != NULL)
    {
        WwanFreeMemory(pIfList);
        pIfList = NULL;
    }

    if (hClient != NULL)
    {
        WwanCloseHandle(hClient, NULL);

        hClient = NULL;
    }

    return ERROR_SUCCESS;
}
