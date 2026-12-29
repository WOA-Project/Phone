/*++

Module Name:

    PhoneClassesSetup.cpp

Abstract:

    Registers PhoneClasses.dll for the class Windows.ApplicationModel.Calls.PhoneLine, and undoes it.

    The key belongs to TrustedInstaller, its permissions stay as they are. The INF runs this. See PackageSetup.h and
    ClassRedirect.h.

Environment:

    User mode, ARM64. SYSTEM or administrator

--*/

#include "ClassRedirect.h"

namespace
{
const ClassRedirect Redirect = {
    L"SOFTWARE\\Microsoft\\WindowsRuntime\\ActivatableClassId\\Windows.ApplicationModel.Calls.PhoneLine",
    L"DllPath", L"SOFTWARE\\CellManager\\PhoneClasses", L"PhoneClasses.dll"};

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
    const PackageSetup setup = {L"PhoneClassesSetup", L"SWC\\VID_MSHW&PID_0001&SID_0018", 25346, Install, Remove, Forget, nullptr};
    return RunPackageSetup(setup, count, arguments);
}
