/*++

Module Name:

    CallUpgrade.cpp

Abstract:

    Moving a call to the line that can do video

Environment:

    User mode, ARM64

--*/

#include "Client.h"

namespace
{
//
// Only the lines of calling apps offered this (VoipProvider::Line of PhoneProviders.dll), never those
// of the SIM or IMS. The app lines are still those of Windows, so there is nothing to upgrade to here.
//
HRESULT NoUpgrade()
{
    return IsInitialized() ? NotPossible : NotInitialized;
}
}

HRESULT STDAPICALLTYPE PhoneGetPreferredCallUpgradeLine(GUID *line)
{
    RETURN_IF_WINDOWS_HAS(PhoneGetPreferredCallUpgradeLine, line);
    if (line == nullptr)
    {
        return E_POINTER;
    }
    *line = GUID_NULL; // there is none
    return IsInitialized() ? S_OK : NotInitialized;
}

HRESULT STDAPICALLTYPE PhoneSetPreferredCallUpgradeLine(const GUID *line)
{
    RETURN_IF_WINDOWS_HAS(PhoneSetPreferredCallUpgradeLine, line);
    return NoUpgrade();
}

HRESULT STDAPICALLTYPE PhoneInitiateCallUpgrade(const DWORD *call)
{
    RETURN_IF_WINDOWS_HAS(PhoneInitiateCallUpgrade, call);
    return NoUpgrade();
}

HRESULT STDAPICALLTYPE PhoneConfirmNonSeamlessUpgrade(const DWORD *call)
{
    RETURN_IF_WINDOWS_HAS(PhoneConfirmNonSeamlessUpgrade, call);
    return NoUpgrade();
}

HRESULT STDAPICALLTYPE PhoneCancelNonSeamlessUpgrade(const DWORD *call)
{
    RETURN_IF_WINDOWS_HAS(PhoneCancelNonSeamlessUpgrade, call);
    return NoUpgrade();
}
