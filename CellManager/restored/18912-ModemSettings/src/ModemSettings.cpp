/*++

Module Name:

    ModemSettings.cpp

Abstract:

    Lets the settings of Windows talk to a phone modem again, through CellularAPI.dll.

    MbaeApi.dll has two ways to change the settings of a modem: through the WWAN service, and for
    phone modems through CellularAPI.dll. Only the second one can choose the network technology,
    the preferred network, calls over LTE and Wi-Fi, and the name of the SIM. It takes the second
    way if the WWAN service says which CAN of the modem an adapter belongs to.

    - Since 18912 the WWAN service does not say it any more, the part that did was removed. The
      Cell Manager service knows it, and this module adds it to the answer.
    - Since 22518 MbaeApi.dll does not have the second way any more. Then the one of 22499 beside
      this module is used, only for this one class. Its interfaces did not change until 29712.

    Without a phone modem everything goes to the MbaeApi.dll of Windows.

Environment:

    User mode, ARM64. Runs inside the settings app

--*/

#include "PhoneInterface.h"
#include <windows.h>
#include <objbase.h>
#include <exception>
#include <string>

namespace
{
const ULONG FirstBuild = 18912;
const ULONG FirstBuildWithoutCode = 22518;

// {9D079FE7-A102-4F3F-AD2E-A2C88C851CEE}, CellularSettingPublisherInternal
const CLSID CellularSettingsPublisher =
    {0x9d079fe7, 0xa102, 0x4f3f, {0xad, 0x2e, 0xa2, 0xc8, 0x8c, 0x85, 0x1c, 0xee}};

HMODULE g_module;
SRWLOCK g_lock = SRWLOCK_INIT;
WwanQueryInterface g_queryInterface;
LPFNGETCLASSOBJECT g_windowsClasses;
LPFNGETCLASSOBJECT g_phoneClasses;

HRESULT LastError()
{
    const DWORD error = GetLastError();
    return HRESULT_FROM_WIN32((error != ERROR_SUCCESS) ? error : ERROR_GEN_FAILURE);
}

ULONG GetBuildNumber()
{
    const auto rtlGetVersion = reinterpret_cast<LONG(WINAPI *)(OSVERSIONINFOW *)>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    OSVERSIONINFOW version = {sizeof(version)};
    return ((rtlGetVersion != nullptr) && (rtlGetVersion(&version) == 0)) ? version.dwBuildNumber : 0;
}

bool HasPhoneModem()
{
    HKEY key;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, PhoneAdaptersKey, 0, KEY_READ, &key) != ERROR_SUCCESS)
    {
        return false;
    }
    DWORD count = 0;
    RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, &count, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                     nullptr);
    RegCloseKey(key);

    return (count != 0) && HasCellularApi();
}

DWORD WINAPI QueryInterfaceWithCan(HANDLE client,
                                   const GUID *interfaceId,
                                   int opcode,
                                   void *reserved,
                                   DWORD *size,
                                   void **data,
                                   int *type,
                                   void *reserved2)
{
    const DWORD error = g_queryInterface(client, interfaceId, opcode, reserved, size, data, type, reserved2);
    if (error == ERROR_SUCCESS)
    {
        AddCan(interfaceId, opcode, size, data);
    }
    return error;
}

//
// Modules. Nothing is unloaded again.
//

std::wstring DirectoryOf(HMODULE module)
{
    WCHAR path[MAX_PATH];
    if (module == nullptr)
    {
        const UINT length = GetSystemDirectoryW(path, ARRAYSIZE(path));
        return ((length != 0) && (length < ARRAYSIZE(path))) ? std::wstring(path) + L"\\" : std::wstring();
    }
    const DWORD length = GetModuleFileNameW(module, path, ARRAYSIZE(path));
    WCHAR *const name = ((length != 0) && (length < ARRAYSIZE(path))) ? wcsrchr(path, L'\\') : nullptr;
    return (name != nullptr) ? std::wstring(path, name + 1) : std::wstring();
}

HRESULT Load(const std::wstring& directory, PCWSTR name, HMODULE *module, LPFNGETCLASSOBJECT *classes)
{
    *module = directory.empty() ? nullptr
                                : LoadLibraryExW((directory + name).c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (*module == nullptr)
    {
        return LastError();
    }
    if (classes != nullptr)
    {
        *classes = reinterpret_cast<LPFNGETCLASSOBJECT>(GetProcAddress(*module, "DllGetClassObject"));
        return (*classes != nullptr) ? S_OK : LastError();
    }
    return S_OK;
}

HRESULT LoadPhoneClasses()
{
    const ULONG build = GetBuildNumber();
    if (build < FirstBuild)
    {
        return HRESULT_FROM_WIN32(ERROR_OLD_WIN_VERSION);
    }

    HMODULE wwan;
    HRESULT hr = Load(DirectoryOf(nullptr), L"wwapi.dll", &wwan, nullptr);
    if (FAILED(hr))
    {
        return hr;
    }
    g_queryInterface = reinterpret_cast<WwanQueryInterface>(GetProcAddress(wwan, "WwanQueryInterface"));
    if (g_queryInterface == nullptr)
    {
        return LastError();
    }

    HMODULE settings;
    LPFNGETCLASSOBJECT classes;
    hr = Load(DirectoryOf((build < FirstBuildWithoutCode) ? nullptr : g_module), L"MbaeApi.dll", &settings, &classes);
    if (SUCCEEDED(hr))
    {
        hr = ReplaceWwanImport(settings, "WwanQueryInterface", QueryInterfaceWithCan);
    }
    if (SUCCEEDED(hr))
    {
        g_phoneClasses = classes;
    }
    return hr;
}

HRESULT GetClasses(LPFNGETCLASSOBJECT *classes)
{
    HRESULT hr = S_OK;
    AcquireSRWLockExclusive(&g_lock);
    if (HasPhoneModem() && ((g_phoneClasses != nullptr) || SUCCEEDED(LoadPhoneClasses())))
    {
        *classes = g_phoneClasses;
    }
    else
    {
        if (g_windowsClasses == nullptr)
        {
            HMODULE settings;
            hr = Load(DirectoryOf(nullptr), L"MbaeApi.dll", &settings, &g_windowsClasses);
        }
        *classes = g_windowsClasses;
    }
    ReleaseSRWLockExclusive(&g_lock);
    return hr;
}
}

STDAPI DllGetClassObject(REFCLSID classId, REFIID iid, void **object)
{
    if (object == nullptr)
    {
        return E_POINTER;
    }
    *object = nullptr;
    if (classId != CellularSettingsPublisher)
    {
        return CLASS_E_CLASSNOTAVAILABLE;
    }
    try
    {
        LPFNGETCLASSOBJECT classes = nullptr;
        const HRESULT hr = GetClasses(&classes);
        return SUCCEEDED(hr) ? classes(classId, iid, object) : hr;
    }
    catch (const std::exception&)
    {
        return E_OUTOFMEMORY;
    }
}

STDAPI DllCanUnloadNow()
{
    return S_FALSE;
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, void *)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        g_module = module;
        DisableThreadLibraryCalls(module);
    }
    return TRUE;
}
