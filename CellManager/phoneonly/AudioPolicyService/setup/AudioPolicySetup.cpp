/*++

Module Name:

    AudioPolicySetup.cpp

Abstract:

    Has the Windows Audio service load AudioPolicy.dll, and undoes it.

    The INF runs this. See PackageSetup.h and ClassRedirect.h, which works for the DLL of a service just as well.

Environment:

    User mode, ARM64. SYSTEM or administrator

--*/

#include "ClassRedirect.h"

namespace
{
const ClassRedirect Redirect = {
    L"SYSTEM\\CurrentControlSet\\Services\\Audiosrv\\Parameters", L"ServiceDll", L"SOFTWARE\\CellManager\\AudioPolicy",
    L"AudioPolicy.dll"};

DWORD Install(const std::wstring& source, const std::wstring&)
{
    return InstallRedirect(Redirect, source);
}

DWORD Remove(const std::wstring&)
{
    return RemoveRedirect(Redirect);
}

void Forget()
{
}
}

int wmain(int count, wchar_t **arguments)
{
    const PackageSetup setup = {L"AudioPolicySetup", L"SWC\\VID_MSHW&PID_0001&SID_0023", 18362, Install, Remove, Forget, nullptr};
    return RunPackageSetup(setup, count, arguments);
}
