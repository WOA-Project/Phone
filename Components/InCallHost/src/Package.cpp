/*++

Module Name:

    Package.cpp

Abstract:

    Finds the packages of the other phone apps, and starts them.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <shobjidl.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Management.Deployment.h>
#include "Package.h"
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")

using namespace winrt;

std::wstring
FindApp(const wchar_t *package)
{
    try
    {
        for (auto const &found :
             Windows::Management::Deployment::PackageManager().FindPackagesForUser(L""))
        {
            if (found.Id().Name() == package)
            {
                return std::wstring(found.Id().FamilyName()) + L"!App";
            }
        }
    }
    catch (hresult_error const &)
    {
    }
    return {};
}

bool
OpenApp(const std::wstring &app,
        const wchar_t *arguments,
        const wchar_t *address)
{
    com_ptr<IApplicationActivationManager> manager;
    if (FAILED(CoCreateInstance(CLSID_ApplicationActivationManager, nullptr, CLSCTX_LOCAL_SERVER,
                                IID_PPV_ARGS(manager.put()))))
    {
        return false;
    }
    CoAllowSetForegroundWindow(manager.get(), nullptr);
    DWORD process;
    if (!address)
    {
        return SUCCEEDED(manager->ActivateApplication(app.c_str(), arguments, AO_NONE, &process));
    }
    com_ptr<IShellItem> item;
    com_ptr<IShellItemArray> items;
    return SUCCEEDED(SHCreateItemFromParsingName(address, nullptr, IID_PPV_ARGS(item.put()))) &&
           SUCCEEDED(SHCreateShellItemArrayFromShellItem(item.get(), IID_PPV_ARGS(items.put()))) &&
           SUCCEEDED(manager->ActivateForProtocol(app.c_str(), items.get(), &process));
}
