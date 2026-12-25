/*++

Module Name:

    Data Management Controller.h

Abstract:

    TODO: abstract

Environment:

    User mode, ARM64

--*/

#pragma once
#include <Windows.h>

class DataManagementController
{
  public:
    HRESULT
    Initialize(HANDLE g_ServiceStopEvent);
};
