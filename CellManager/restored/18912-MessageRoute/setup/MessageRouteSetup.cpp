/*++

Module Name:

    MessageRouteSetup.cpp

Abstract:

    Has the SMS router service load MessageRoute.dll, and undoes it.

    18912 also changed the service from automatic to manual. It then only starts when a program uses it or
    waits for texts, which is after somebody signed in. Texts that arrive before find no router. So it is
    automatic again as long as the package is there.

    The INF runs this. See PackageSetup.h and ClassRedirect.h, which works for the DLL of a service just as well.

Environment:

    User mode, ARM64. SYSTEM or administrator

--*/

#include "ClassRedirect.h"

namespace
{
const ClassRedirect Redirect = {
    L"SYSTEM\\CurrentControlSet\\Services\\SmsRouter\\Parameters", L"ServiceDll", L"SOFTWARE\\CellManager\\MessageRoute",
    L"MessageRoute.dll"};
const WCHAR SavedStart[] = L"WindowsStart";

class RouterService
{
    SC_HANDLE m_manager;
    SC_HANDLE m_service = nullptr;
    DWORD m_error;

public:
    RouterService() : m_manager(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT))
    {
        if (m_manager != nullptr)
        {
            m_service = OpenServiceW(m_manager, L"SmsRouter", SERVICE_QUERY_CONFIG | SERVICE_CHANGE_CONFIG);
        }
        m_error = (m_service != nullptr) ? ERROR_SUCCESS : GetLastError();
    }

    ~RouterService()
    {
        if (m_service != nullptr)
        {
            CloseServiceHandle(m_service);
        }
        if (m_manager != nullptr)
        {
            CloseServiceHandle(m_manager);
        }
    }

    RouterService(const RouterService&) = delete;
    RouterService& operator=(const RouterService&) = delete;

    DWORD GetStart(DWORD *start) const
    {
        if (m_error != ERROR_SUCCESS)
        {
            return m_error;
        }
        alignas(QUERY_SERVICE_CONFIGW) BYTE buffer[8192]; // the most it can need
        const auto config = reinterpret_cast<QUERY_SERVICE_CONFIGW *>(buffer);
        DWORD size;
        if (!QueryServiceConfigW(m_service, config, sizeof(buffer), &size))
        {
            return GetLastError();
        }
        *start = config->dwStartType;
        return ERROR_SUCCESS;
    }

    DWORD SetStart(DWORD start) const
    {
        return ChangeServiceConfigW(m_service, SERVICE_NO_CHANGE, start, SERVICE_NO_CHANGE, nullptr, nullptr, nullptr,
                                    nullptr, nullptr, nullptr, nullptr)
                   ? ERROR_SUCCESS
                   : GetLastError();
    }
};

//
// A service that somebody switched off stays off.
//
DWORD StartWithWindows()
{
    const RouterService service;
    DWORD start;
    DWORD error = service.GetStart(&start);
    if ((error == ERROR_SUCCESS) && (start == SERVICE_DEMAND_START))
    {
        error = PrivilegedKey(Redirect.SavedKey).SetNumber(SavedStart, start) ? service.SetStart(SERVICE_AUTO_START)
                                                                              : ERROR_ACCESS_DENIED;
    }
    return (error == ERROR_SUCCESS) ? error : Report(error, L"SmsRouter");
}

DWORD RestoreStart()
{
    DWORD saved;
    DWORD size = sizeof(saved);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, Redirect.SavedKey, SavedStart, RRF_RT_REG_DWORD, nullptr, &saved, &size) !=
        ERROR_SUCCESS)
    {
        return ERROR_SUCCESS; // it was not changed
    }
    const RouterService service;
    DWORD start;
    DWORD error = service.GetStart(&start);
    if ((error == ERROR_SUCCESS) && (start == SERVICE_AUTO_START))
    {
        error = service.SetStart(saved);
    }
    return (error == ERROR_SUCCESS) ? error : Report(error, L"SmsRouter");
}

DWORD Install(const std::wstring& source, const std::wstring&)
{
    const DWORD error = InstallRedirect(Redirect, source);
    return (error == ERROR_SUCCESS) ? StartWithWindows() : error;
}

//
// The place where the old start type is kept goes with the redirection, so that is the last step.
//
DWORD Remove(const std::wstring&)
{
    const DWORD error = RestoreStart();
    return (error == ERROR_SUCCESS) ? RemoveRedirect(Redirect) : error;
}

void Forget()
{
}
}

int wmain(int count, wchar_t **arguments)
{
    const PackageSetup setup = {L"MessageRouteSetup", L"SWC\\VID_MSHW&PID_0001&SID_0021", 18912, Install, Remove, Forget, nullptr};
    return RunPackageSetup(setup, count, arguments);
}
