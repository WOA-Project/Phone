/*++

Module Name:

    ConnectivityRedundancySetup.cpp

Abstract:

    Has the Windows connection manager keep mobile data connected next to Wi-Fi, as phones do. The values are those of the
    component Microsoft-Windows-WCM-ConnectivityRedundancy, which only phone builds have (16299 to 19041).

    wcmsvc.dll of desktop reads them too, in 18362 as well as in current builds:

    fDisableMinimizePolicy      1: ApplyMinimizeDestinationsPolicyFilter keeps every connection
    fMinimizeConnections        0: more than one connection at a time is allowed
    fDisablePowerManagement     1: connections stay in standby

    The group policy key comes before the local one, so an administrator can still decide otherwise.

    On phones this component also gives everybody full access to both keys. Nothing here needs that, so the permissions stay
    those of Windows.

    The INF runs this. See PackageSetup.h.

Environment:

    User mode, ARM64. SYSTEM or administrator

--*/

#include "RegistryValues.h"

namespace
{
const WCHAR Root[] = L"SOFTWARE\\Microsoft\\WcmSvc";
const WCHAR LocalPolicy[] = L"SOFTWARE\\Policies\\Microsoft\\Windows\\WcmSvc\\Local";
const WCHAR SavedKey[] = L"SOFTWARE\\CellManager\\ConnectivityRedundancy";

const RegistryNumber Numbers[] = {
    {Root, L"fDisableMinimizePolicy", 1},
    {LocalPolicy, L"fMinimizeConnections", 0},
    {LocalPolicy, L"fDisablePowerManagement", 1},
};

DWORD Install(const std::wstring&, const std::wstring&)
{
    return InstallNumbers(Numbers, ARRAYSIZE(Numbers), SavedKey);
}

DWORD Remove(const std::wstring&)
{
    return RemoveNumbers(Numbers, ARRAYSIZE(Numbers), SavedKey);
}

void Forget()
{
}
}

int wmain(int count, wchar_t **arguments)
{
    const PackageSetup setup = {L"ConnectivityRedundancySetup", L"SWC\\VID_MSHW&PID_0001&SID_0024", 18362, Install, Remove, Forget, nullptr};
    return RunPackageSetup(setup, count, arguments);
}
