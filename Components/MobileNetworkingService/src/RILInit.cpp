/*++

Module Name:

    RILInit.cpp

Abstract:

    TODO: abstract

Environment:

    User mode, ARM64

--*/

#include "RILInit.h"
#include "CellManager.h"
#include "CellManagerServer.h"
#include <iostream>
#include <Windows.h>
#include "pch.h"

static CellManager cellManager;

void
PrintBanner()
{
    std::cout << std::endl;
    std::cout << " 888888ba  dP dP                                          " << std::endl;
    std::cout << " 88    `8b 88 88                                          " << std::endl;
    std::cout << "a88aaaa8P' 88 88                                          " << std::endl;
    std::cout << " 88   `8b. 88 88                                          " << std::endl;
    std::cout << " 88     88 88 88                                          " << std::endl;
    std::cout << " dP     dP dP 88888888P                                   " << std::endl;
    std::cout << "                                                          " << std::endl;
    std::cout << "                                                          " << std::endl;
    std::cout << ".d88888b                             oo                   " << std::endl;
    std::cout << "88.    \"'                                                 " << std::endl;
    std::cout << "`Y88888b. .d8888b. 88d888b. dP   .dP dP .d8888b. .d8888b. " << std::endl;
    std::cout << "      `8b 88ooood8 88'  `88 88   d8' 88 88'  `\"\" 88ooood8 " << std::endl;
    std::cout << "d8'   .8P 88.  ... 88       88 .88'  88 88.  ... 88.  ... " << std::endl;
    std::cout << " Y88888P  `88888P' dP       8888P'   dP `88888P' `88888P' " << std::endl;
    std::cout << "                                                          " << std::endl;
    std::cout << "                                                          " << std::endl;
    std::cout << "dP          oo   dP                                       " << std::endl;
    std::cout << "88               88                                       " << std::endl;
    std::cout << "88 88d888b. dP d8888P                                     " << std::endl;
    std::cout << "88 88'  `88 88   88                                       " << std::endl;
    std::cout << "88 88    88 88   88                                       " << std::endl;
    std::cout << "dP dP    dP dP   dP                                       " << std::endl;
    std::cout << std::endl;
    std::cout << "Version 0.2 - LumiaWOA (c) 2018-2020" << std::endl;
    std::cout << std::endl;
}

bool
IsBuild18912OrGreater()
{
    typedef NTSTATUS(WINAPI * FRtlGetVersion)(LPOSVERSIONINFOEXW);

    HMODULE hNtdll = GetModuleHandle(L"ntdll.dll");
    FRtlGetVersion RtlGetVersion = (FRtlGetVersion)GetProcAddress(hNtdll, "RtlGetVersion");

    OSVERSIONINFOEXW v = {0};
    v.dwOSVersionInfoSize = sizeof(OSVERSIONINFOEXW);
    RtlGetVersion(&v);

    return v.dwBuildNumber >= 18912;
}

GUID WWAN_PROFILE_SET_ALL_2 = {
    0x31A32D76, 0xE07F, 0x499D, {0x8F, 0xA3, 0xDD, 0xA7, 0x3B, 0xA7, 0x70, 0x57}};

/*++

Routine Description:

    Not longer than 30 seconds, this service has to be able to stop

--*/

static BOOL
WaitForServiceState(SC_HANDLE Service,
                    DWORD State)
{
    SERVICE_STATUS Status;

    for (int i = 0; i < 300 && QueryServiceStatus(Service, &Status); i++)
    {
        if (Status.dwCurrentState == State)
        {
            return TRUE;
        }

        Sleep(100);
    }

    return FALSE;
}

void
RestartWWANSVC()
{
    //
    // Give us a bit of time to fully bring up the network before starting
    // to restart WwanSvc
    //
    // We check when WwanSvc reports that the device is fully connected and
    // then we restart the service.
    //
    HANDLE hClient = NULL;
    DWORD dwMaxClient = 1;
    DWORD dwCurVersion = 0;
    DWORD dwResult = 0;
    int iRet = 0;

    WCHAR GuidString[40] = {0};

    PWWAN_INTERFACE_INFO_LIST pIfList = NULL;

    dwResult = WwanOpenHandle(dwMaxClient, NULL, &dwCurVersion, &hClient);
    if (dwResult != ERROR_SUCCESS)
    {
        return;
    }

    DWORD counter = 0;
    while (true)
    {
        counter++;
        dwResult = WwanEnumerateInterfaces(hClient, NULL, &pIfList);
        if (dwResult != ERROR_SUCCESS)
        {
            return;
        }
        else
        {
            BOOL Activated = false;
            BOOL NoSim = true;
            for (int i = 0; i < (int)pIfList->dwNumberOfItems; i++)
            {
                WWAN_INTERFACE_INFO pIfInfo = pIfList->InterfaceInfo[i];
                if (pIfInfo.InterfaceStatus.InterfaceState ==
                    WWAN_INTERFACE_STATE::WwanInterfaceStateActivated)
                {
                    Activated = true;
                }
                else if (pIfInfo.InterfaceStatus.InterfaceState == WwanInterfaceStateAttached &&
                         StringFromGUID2(pIfInfo.InterfaceGuid, (LPOLESTR)&GuidString, 39))
                {
                    printf("Current state: %d\nEnabling data...\n",
                           pIfInfo.InterfaceStatus.InterfaceState);
                    WWAN_DATA_ENABLEMENT de = {WWAN_PROFILE_SET_ALL_2, 1};
                    dwResult = WwanSetInterface(
                        hClient, &pIfInfo.InterfaceGuid, WwanIntfOpcodeDataEnablement,
                        sizeof(WWAN_DATA_ENABLEMENT), &de, NULL, NULL, NULL);
                    Activated = true;
                }
                else
                {
                    printf("Current state: %d\n", pIfInfo.InterfaceStatus.InterfaceState);
                }

                if (pIfInfo.InterfaceStatus.InterfaceState !=
                    WWAN_INTERFACE_STATE::WwanInterfaceStateNotReady)
                {
                    NoSim = false;
                }
            }

            if (Activated || NoSim)
            {
                break;
            }
        }
        if (counter >= 120)
        {
            if (pIfList != NULL)
            {
                WwanFreeMemory(pIfList);
                pIfList = NULL;
            }

            if (hClient != NULL)
            {
                WwanCloseHandle(hClient, NULL);
            }

            return;
        }
        std::cout << "Service restart: Waiting..." << std::endl;
        Sleep(1000);
    }

    if (pIfList != NULL)
    {
        WwanFreeMemory(pIfList);
        pIfList = NULL;
    }

    if (hClient != NULL)
    {
        WwanCloseHandle(hClient, NULL);
    }

    //
    // The actual service restart portion
    //
    SERVICE_STATUS Status;

    SC_HANDLE SCManager = OpenSCManager(NULL, NULL, SC_MANAGER_ALL_ACCESS);
    SC_HANDLE SHandle = OpenService(SCManager, L"WwanSvc", SC_MANAGER_ALL_ACCESS);

    if (SHandle == NULL)
    {
        CloseServiceHandle(SCManager);
        return;
    }

    if (!ControlService(SHandle, SERVICE_CONTROL_STOP, &Status))
    {
        CloseServiceHandle(SCManager);
        CloseServiceHandle(SHandle);
        return;
    }

    if (!WaitForServiceState(SHandle, SERVICE_STOPPED))
    {
        CloseServiceHandle(SCManager);
        CloseServiceHandle(SHandle);
        return;
    }

    if (!StartService(SHandle, 0, NULL))
    {
        CloseServiceHandle(SCManager);
        CloseServiceHandle(SHandle);
        return;
    }

    if (!WaitForServiceState(SHandle, SERVICE_RUNNING))
    {
        CloseServiceHandle(SCManager);
        CloseServiceHandle(SHandle);
        return;
    }

    CloseServiceHandle(SCManager);
    CloseServiceHandle(SHandle);
}

static BOOL
IsCallRegistrationDisabled()
{
    DWORD dwData = 0;
    DWORD cbData = sizeof(dwData);

    return RegGetValue(HKEY_LOCAL_MACHINE, L"SOFTWARE\\OEM\\RILINITSVC", L"DisableCallReg",
                       RRF_RT_REG_DWORD, NULL, &dwData, &cbData) == ERROR_SUCCESS &&
           dwData == 1;
}

HRESULT
RILInit::Initialize(HANDLE g_ServiceStopEvent)
{
    //
    // WwanSvc of older versions of Windows does all of this by itself
    //
    if (!IsBuild18912OrGreater())
    {
        return ERROR_SUCCESS;
    }

    //
    // Print banner for the CLI tool
    //
    PrintBanner();

    //
    // Waits until RILAdaptation is loaded and ready, or until we get told to stop by the service
    // control
    //
    if (!cellManager.Initialize(g_ServiceStopEvent == INVALID_HANDLE_VALUE ? NULL
                                                                           : g_ServiceStopEvent,
                                !IsCallRegistrationDisabled()))
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_READY);
    }

    //
    // WwanSvc won't pick up new changes from the MBB driver
    // if we don't force it to reload, so do that
    // (otherwise the data connection won't be established)
    //
    RestartWWANSVC();

    //
    // The rest works without it
    //
    StartCellManagerServer(&cellManager);

    return ERROR_SUCCESS;
}

void
RILInit::DeInitialize()
{
    StopCellManagerServer();
    cellManager.DeInitialize();
}
