/*++

Module Name:

    MobileDiagnosticsSetup.cpp

Abstract:

    Registers the diagnostics of mobile broadband with the troubleshooters and as the scenario "MBN" of "netsh trace", and
    undoes it. The values are the ones of build 26002.

    The keys are below keys that only TrustedInstaller may write. The permissions of the keys of Windows stay as they are. One
    value is added to a key of Windows, the link from its debug traces to the diagnostics.

    The INF runs this. See PackageSetup.h.

Environment:

    User mode, ARM64. SYSTEM or administrator

--*/

#include "PackageSetup.h"
#include <stdio.h>

namespace
{
const WCHAR ClassKey[] = L"SOFTWARE\\Classes\\CLSID\\{84a3a6bf-f1d8-496e-9f05-d3de70973152}";
const WCHAR CommandsKey[] = L"SOFTWARE\\Microsoft\\NetSh";
const WCHAR CommandValue[] = L"MobileDiagnostics";
const WCHAR SavedKey[] = L"SOFTWARE\\CellManager\\MobileDiagnostics"; // exists if the keys below are ours

const WCHAR HelperKey[] = L"SYSTEM\\CurrentControlSet\\Control\\NetDiagFx\\Microsoft\\HostDLLs\\WWAN Helper Class";
const WCHAR ScenarioKey[] = L"SYSTEM\\CurrentControlSet\\Control\\NetTrace\\Scenarios\\MBN";
const WCHAR DependencyKey[] =
    L"SYSTEM\\CurrentControlSet\\Control\\NetDiagFx\\Microsoft\\HostDLLs\\WPPTrace\\HelperClasses\\wwan_dbg\\Dependencies";
const WCHAR DependencyValue[] = L"WWanHC";

const struct
{
    PCWSTR Id;
    PCWSTR Name;
} Providers[] = {
    {L"{28E25B07-C47F-473D-8B24-2E171CCA808A}", L"Microsoft-Windows-Mobile-Broadband-Experience-Parser-Task"},
    {L"{78168022-ECA5-41E8-9E17-E8C7FD77AAE1}", L"Microsoft-Windows-WWAN-UI-EVENTS"},
    {L"{7839BB2A-2EA3-4ECA-A00F-B558BA678BEC}", L"Microsoft-Windows-WWAN-MM-EVENTS"},
    {L"{96F4A050-7E31-453C-88BE-9634F4E02139}", L"Microsoft-Windows-UserPnp"},
    {L"{FA773482-F6ED-4895-8A7D-4F5850678E59}", L"Microsoft-Windows-Mobile-Broadband-Experience-SmsRouter"},
    {L"{fcbb06bb-6a2a-46e3-abaa-246cb4e508b2}", L"Microsoft-Windows-DeviceSetupManager"},
};

std::wstring ServerKey()
{
    return std::wstring(ClassKey) + L"\\InprocServer32";
}

bool AddHelper(const std::wstring& dll)
{
    const std::wstring path = std::wstring(HelperKey) + L"\\HelperClasses\\WWanHC";
    const PrivilegedKey helper(path);
    const PrivilegedKey attribute(path + L"\\Attributes\\InterfaceID");
    const PrivilegedKey match(path + L"\\MatchAttributes");
    bool done = helper.SetText(L"CLSID", L"{84a3a6bf-f1d8-496e-9f05-d3de70973152}") &&
                helper.SetNumber(L"Extensible", 0) && helper.SetText(L"Parent", L"ExtensibleMMHelperClass") &&
                helper.SetText(L"ProgressDescription", dll + L",1000", REG_EXPAND_SZ) &&
                helper.SetNumber(L"Published", 1) && helper.SetText(L"Version", L"1.0") &&
                attribute.SetNumber(L"Required", 1) && attribute.SetText(L"Type", L"AT_GUID") &&
                match.SetText(L"MediaManager", L"Windows.MBN");
    for (const auto& provider : Providers)
    {
        const PrivilegedKey key(path + L"\\Providers\\" + provider.Id);
        done = done && key.SetLongNumber(L"Keywords", 0) && key.SetNumber(L"Level", 4) &&
               key.SetText(L"Name", provider.Name);
    }
    return done;
}

bool AddScenario(const std::wstring& dll)
{
    const PrivilegedKey scenario(ScenarioKey);
    return scenario.SetText(L"Description", dll + L",701", REG_EXPAND_SZ) &&
           scenario.SetText(L"HelperClassName", L"WWanHC");
}

//
// Windows still has the key. If a version does not, there is nothing to link.
//
bool AddDependency()
{
    return !KeyExists(DependencyKey) || PrivilegedKey(DependencyKey).SetText(DependencyValue, L"");
}

DWORD DeleteValue(PCWSTR path, PCWSTR name)
{
    if (!KeyExists(path))
    {
        return ERROR_SUCCESS;
    }
    const PrivilegedKey key(path);
    if (key.Get() == nullptr)
    {
        return key.Error();
    }
    const DWORD error = RegDeleteValueW(key.Get(), name);
    return (error == ERROR_FILE_NOT_FOUND) ? ERROR_SUCCESS : Report(error, path);
}

DWORD Remove(const std::wstring&)
{
    if (!KeyExists(SavedKey))
    {
        return ERROR_SUCCESS;
    }
    DWORD error = DeleteValue(DependencyKey, DependencyValue);
    for (PCWSTR path : {ScenarioKey, HelperKey, SavedKey}) // the mark last, for another try
    {
        if ((error == ERROR_SUCCESS) && KeyExists(path))
        {
            error = DeleteKeyTree(path);
        }
    }
    return error;
}

DWORD Install(const std::wstring&, const std::wstring& target)
{
    const std::wstring dll = ReadText(ServerKey(), nullptr);
    if (dll.empty())
    {
        return Report(ERROR_NOT_FOUND, L"Install MobileDiagnostics.inf first.");
    }
    if (!KeyExists(SavedKey) && (KeyExists(HelperKey) || KeyExists(ScenarioKey)))
    {
        return Report(ERROR_ALREADY_EXISTS, L"This version of Windows has them already.");
    }

    //
    // First the mark, so that a half finished setup can be removed.
    //
    const DWORD error = PrivilegedKey(SavedKey).Error();
    if (error != ERROR_SUCCESS)
    {
        return error;
    }
    if (!AddHelper(dll) || !AddScenario(dll) || !AddDependency())
    {
        Remove(target);
        return ERROR_ACCESS_DENIED;
    }
    return ERROR_SUCCESS;
}

//
// netsh would complain about the missing file every time.
//
void Forget()
{
    const std::wstring command = ReadText(CommandsKey, CommandValue);
    if (!command.empty() && !FileExists(command))
    {
        DeleteValue(CommandsKey, CommandValue);
    }
    const std::wstring server = ReadText(ServerKey(), nullptr);
    if (!server.empty() && !FileExists(server))
    {
        DeleteKeyTree(ClassKey);
    }
}
}

int wmain(int count, wchar_t **arguments)
{
    const PackageSetup setup = {L"MobileDiagnosticsSetup", L"SWC\\VID_MSHW&PID_0001&SID_0014", 26052, Install, Remove, Forget, nullptr};
    return RunPackageSetup(setup, count, arguments);
}
