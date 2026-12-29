/*++

Module Name:

    CallNoticeSetup.cpp

Abstract:

    Registers CallNotice.dll for the class of the notice for incoming calls, and undoes it.

    The key belongs to TrustedInstaller, its permissions stay as they are. The INF runs this. See PackageSetup.h and
    ClassRedirect.h.

Environment:

    User mode, ARM64. SYSTEM or administrator

--*/

#include "ClassRedirect.h"

namespace
{
const ClassRedirect Redirect = {
    L"SOFTWARE\\Classes\\CLSID\\{990F07C7-78DC-4BD2-B145-5F791410BDDE}\\InprocServer32",
    nullptr, L"SOFTWARE\\CellManager\\CallNotice", L"CallNotice.dll"};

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
    const PackageSetup setup = {L"CallNoticeSetup", L"SWC\\VID_MSHW&PID_0001&SID_0019", 26100, Install, Remove, Forget, nullptr};
    return RunPackageSetup(setup, count, arguments);
}
