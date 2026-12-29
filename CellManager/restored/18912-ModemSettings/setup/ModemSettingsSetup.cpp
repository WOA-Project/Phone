/*++

Module Name:

    ModemSettingsSetup.cpp

Abstract:

    Has the settings of Windows use ModemSettings.dll for the modem, and undoes it.

    The class of the settings is registered in a key that only TrustedInstaller may write. The permissions of the key stay as
    they are, and what was in it is kept to put it back. The DLLs are copied out of the driver store, so that the settings work
    until this is undone.

    The INF runs this. See PackageSetup.h.

Environment:

    User mode, ARM64. SYSTEM or administrator

--*/

#include "ClassRedirect.h"
#include "PackageSetup.h"
#include <shlobj.h>
#include <vector>

namespace
{
const WCHAR ServerKey[] = L"SOFTWARE\\Classes\\CLSID\\{9D079FE7-A102-4F3F-AD2E-A2C88C851CEE}\\InprocServer32";
const WCHAR SavedKey[] = L"SOFTWARE\\CellManager\\ModemSettings"; // Server: what Windows had
const WCHAR *const Files[] = {L"ModemSettings.dll", L"MbaeApi.dll"};

//
// CCellularExternalEventHelper of MbaeApi.dll. The settings page has nothing for a SIM without it. Windows still registers the
// class, but its code went with the rest in 22518.
//
const ULONG FirstBuildWithoutHelper = 22518;
const ClassRedirect EventHelper = {
    L"SOFTWARE\\Classes\\CLSID\\{002eb8c6-3d34-4848-9a6d-58e388d55908}\\InProcServer32",
    nullptr, L"SOFTWARE\\CellManager\\CellularEventHelper", L"MbaeApi.dll"};

bool HasEventHelper()
{
    const std::wstring build = ReadText(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"CurrentBuildNumber");
    return wcstoul(build.c_str(), nullptr, 10) < FirstBuildWithoutHelper;
}

struct Value
{
    DWORD Type = REG_NONE;
    std::vector<BYTE> Data;
};

DWORD ReadValue(PCWSTR path, PCWSTR name, Value& value)
{
    HKEY key;
    DWORD error = RegOpenKeyExW(HKEY_LOCAL_MACHINE, path, 0, KEY_QUERY_VALUE, &key);
    if (error != ERROR_SUCCESS)
    {
        return error;
    }
    DWORD size = 0;
    error = RegQueryValueExW(key, name, nullptr, &value.Type, nullptr, &size);
    if (error == ERROR_SUCCESS)
    {
        value.Data.resize(size);
        error = RegQueryValueExW(key, name, nullptr, &value.Type, value.Data.data(), &size);
        value.Data.resize(size);
    }
    RegCloseKey(key);
    return error;
}

DWORD WriteValue(PCWSTR path, PCWSTR name, const Value& value)
{
    const PrivilegedKey key(path);
    if (key.Get() == nullptr)
    {
        return key.Error();
    }
    return key.Set(name, value.Type, value.Data.data(), value.Data.size()) ? ERROR_SUCCESS : ERROR_ACCESS_DENIED;
}

Value TextValue(const std::wstring& text)
{
    const BYTE *const data = reinterpret_cast<const BYTE *>(text.c_str());
    return {REG_SZ, std::vector<BYTE>(data, data + (text.size() + 1) * sizeof(WCHAR))};
}

bool IsSame(const Value& a, const Value& b)
{
    return (a.Type == b.Type) && (a.Data == b.Data);
}

DWORD Install(const std::wstring& source, const std::wstring& target)
{
    const Value ours = TextValue(target + Files[0]);
    Value current;
    DWORD error = Report(ReadValue(ServerKey, nullptr, current), ServerKey);
    if (error != ERROR_SUCCESS)
    {
        return error;
    }

    const int created = SHCreateDirectoryExW(nullptr, target.c_str(), nullptr);
    if ((created != ERROR_SUCCESS) && (created != ERROR_ALREADY_EXISTS))
    {
        return Report(created, target);
    }
    for (PCWSTR file : Files)
    {
        error = ReplaceFileInUse(source + file, target + file);
        if (error != ERROR_SUCCESS)
        {
            return error;
        }
    }

    //
    // An update of Windows writes its own value again. Then that is the one to keep.
    //
    if (!IsSame(current, ours))
    {
        error = WriteValue(SavedKey, L"Server", current);
        if (error == ERROR_SUCCESS)
        {
            error = WriteValue(ServerKey, nullptr, ours);
        }
    }
    return ((error == ERROR_SUCCESS) && !HasEventHelper()) ? InstallRedirect(EventHelper, target) : error;
}

DWORD Remove(const std::wstring& target)
{
    DWORD error = RemoveRedirect(EventHelper);
    if (error != ERROR_SUCCESS)
    {
        return error;
    }
    Value current;
    error = Report(ReadValue(ServerKey, nullptr, current), ServerKey);
    if (error != ERROR_SUCCESS)
    {
        return error;
    }
    if (IsSame(current, TextValue(target + Files[0])))
    {
        Value saved;
        error = Report(ReadValue(SavedKey, L"Server", saved), SavedKey);
        if (error == ERROR_SUCCESS)
        {
            error = WriteValue(ServerKey, nullptr, saved);
        }
        if (error != ERROR_SUCCESS)
        {
            return error;
        }
    }
    if (KeyExists(SavedKey))
    {
        DeleteKeyTree(SavedKey);
    }

    //
    // The settings app may still have them open.
    //
    for (PCWSTR file : Files)
    {
        DeleteFileInUse(target + file);
    }
    return ERROR_SUCCESS;
}
}

int wmain(int count, wchar_t **arguments)
{
    const PackageSetup setup = {L"ModemSettingsSetup", L"SWC\\VID_MSHW&PID_0001&SID_0015", 18912, Install, Remove, nullptr, nullptr};
    return RunPackageSetup(setup, count, arguments);
}
