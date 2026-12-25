/*++

Module Name:

    Main.cpp

Abstract:

    TODO: abstract

Environment:

    User mode, ARM64

--*/

#include <string>
#include "Main.h"
#include "Audio Syncing Controller.h"
#include "Data Management Controller.h"
#include "RILInit.h"
#include "Utilities.h"
#include <iostream>

AudioSyncingController audioSyncingController;
DataManagementController dataManagementController;
RILInit rilInit;

/*++

Routine Description:

    Ends the console mode

--*/

static BOOL WINAPI
ConsoleHandler(DWORD)
{
    SetEvent(g_ServiceStopEvent);
    return TRUE;
}

int
_tmain(int argc,
       TCHAR *argv[])
{
    SERVICE_TABLE_ENTRY ServiceTable[] = {{SERVICE_NAME, (LPSERVICE_MAIN_FUNCTION)ServiceMain},
                                          {NULL, NULL}};

    if (StartServiceCtrlDispatcher(ServiceTable) == FALSE)
    {
        std::cout << "_tmain -> ServiceWorkerThread" << std::endl;

        g_ServiceStopEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
        SetConsoleCtrlHandler(ConsoleHandler, TRUE);

        return static_cast<int>(ServiceWorkerThread(NULL));
    }

    return 0;
}

#define BUFSIZE MAX_PATH

VOID WINAPI
ServiceMain(DWORD argc,
            LPTSTR *argv)
{
    HANDLE hThread = NULL;

    g_StatusHandle = RegisterServiceCtrlHandler(SERVICE_NAME, ServiceCtrlHandler);

    if (g_StatusHandle == NULL)
    {
        goto EXIT;
    }

    ZeroMemory(&g_ServiceStatus, sizeof(g_ServiceStatus));

    g_ServiceStatus.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    g_ServiceStatus.dwControlsAccepted = 0;
    g_ServiceStatus.dwCurrentState = SERVICE_START_PENDING;
    g_ServiceStatus.dwWin32ExitCode = 0;
    g_ServiceStatus.dwServiceSpecificExitCode = 0;
    g_ServiceStatus.dwCheckPoint = 0;

    SetServiceStatus(g_StatusHandle, &g_ServiceStatus);

    g_ServiceStopEvent = CreateEvent(NULL, TRUE, FALSE, NULL);

    if (g_ServiceStopEvent == NULL)
    {
        g_ServiceStatus.dwControlsAccepted = 0;
        g_ServiceStatus.dwCurrentState = SERVICE_STOPPED;
        g_ServiceStatus.dwWin32ExitCode = GetLastError();
        g_ServiceStatus.dwCheckPoint = 1;

        SetServiceStatus(g_StatusHandle, &g_ServiceStatus);

        goto EXIT;
    }

    g_ServiceStatus.dwControlsAccepted = SERVICE_ACCEPT_STOP;
    g_ServiceStatus.dwCurrentState = SERVICE_RUNNING;
    g_ServiceStatus.dwWin32ExitCode = 0;
    g_ServiceStatus.dwCheckPoint = 0;

    SetServiceStatus(g_StatusHandle, &g_ServiceStatus);

    hThread = CreateThread(NULL, 0, ServiceWorkerThread, NULL, 0, NULL);

    if (hThread == NULL)
    {
        g_ServiceStatus.dwControlsAccepted = 0;
        g_ServiceStatus.dwCurrentState = SERVICE_STOPPED;
        g_ServiceStatus.dwWin32ExitCode = GetLastError();
        g_ServiceStatus.dwCheckPoint = 2;

        SetServiceStatus(g_StatusHandle, &g_ServiceStatus);

        CloseHandle(g_ServiceStopEvent);
        g_ServiceStopEvent = NULL;

        goto EXIT;
    }

    WaitForSingleObject(hThread, INFINITE);

    CloseHandle(hThread);
    hThread = NULL;

    if (g_ServiceStopEvent != NULL)
    {
        CloseHandle(g_ServiceStopEvent);
        g_ServiceStopEvent = NULL;
    }

    g_ServiceStatus.dwControlsAccepted = 0;
    g_ServiceStatus.dwCurrentState = SERVICE_STOPPED;
    g_ServiceStatus.dwWin32ExitCode = 0;
    g_ServiceStatus.dwCheckPoint = 3;

    SetServiceStatus(g_StatusHandle, &g_ServiceStatus);

EXIT:
    return;
}

VOID WINAPI
ServiceCtrlHandler(DWORD CtrlCode)
{
    switch (CtrlCode)
    {
    case SERVICE_CONTROL_STOP:

        if (g_ServiceStatus.dwCurrentState != SERVICE_RUNNING)
        {
            break;
        }

        g_ServiceStatus.dwControlsAccepted = 0;
        g_ServiceStatus.dwCurrentState = SERVICE_STOP_PENDING;
        g_ServiceStatus.dwWin32ExitCode = 0;
        g_ServiceStatus.dwCheckPoint = 4;

        SetServiceStatus(g_StatusHandle, &g_ServiceStatus);

        if (g_ServiceStopEvent != NULL)
        {
            SetEvent(g_ServiceStopEvent);
        }

        break;

    default:
        break;
    }
}

DWORD WINAPI
ServiceWorkerThread(LPVOID lpParam)
{
    UNREFERENCED_PARAMETER(lpParam);

    try
    {
        std::cout << "ServiceWorkerThread -> audioSyncingController.Initialize" << std::endl;
        audioSyncingController.Initialize();

        std::cout << "ServiceWorkerThread -> rilInit.Initialize" << std::endl;
        rilInit.Initialize(g_ServiceStopEvent);

        std::cout << "ServiceWorkerThread -> dataManagementController.Initialize" << std::endl;
        dataManagementController.Initialize(g_ServiceStopEvent);

        std::cout << "ServiceWorkerThread -> prepare to wait" << std::endl;

        while (g_ServiceStopEvent != NULL && g_ServiceStopEvent != INVALID_HANDLE_VALUE &&
               WaitForSingleObject(g_ServiceStopEvent, 1000) != WAIT_OBJECT_0)
        {
        }

        rilInit.DeInitialize();
        audioSyncingController.DeInitialize();
    }
    catch (...)
    {
        try
        {
            audioSyncingController.DeInitialize();
        }
        catch (...)
        {
        }

        return ERROR_GEN_FAILURE;
    }

    return ERROR_SUCCESS;
}
