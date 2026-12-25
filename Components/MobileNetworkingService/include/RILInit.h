/*++

Module Name:

    RILInit.h

Abstract:

    TODO: abstract

Environment:

    User mode, ARM64

--*/

#pragma once
#include <Windows.h>

class RILInit
{
  public:
    HRESULT
    Initialize(HANDLE g_ServiceStopEvent);
    void
    DeInitialize();
};
