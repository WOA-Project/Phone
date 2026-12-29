/*++

Module Name:

    WcmTable.cpp

Abstract:

    The table of connections that the Windows Connection Manager may use at the
    same time. It is in the registry, a key for each connection.

--*/

#include "pch.h"
#include "WwanTypes.h"

namespace
{
const ULONG WcmRootPath = 0xD;
const WCHAR WwanConnectionsKey[] = L"Connections\\WWAN";
}

ULONG AddWcmMultiplexingTableConnectionEntry(
    PCWSTR connectionName, PCWSTR entryName, const WCM_CONNECTION_ENTRY *entry)
{
    if ((connectionName == nullptr) || (entryName == nullptr) || (entry == nullptr))
    {
        return ERROR_INVALID_PARAMETER;
    }

    std::wstring path;
    ULONG error = GetPersistentRegPathWstring(WcmRootPath, WwanConnectionsKey, path);
    if (error != ERROR_SUCCESS)
    {
        return error;
    }
    path.append(L"\\").append(connectionName).append(L"\\").append(entryName);

    HKEY key = nullptr;
    error = RegCreateKeyExW(
        HKEY_LOCAL_MACHINE, path.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr);
    if ((error == ERROR_SUCCESS) && (entry->description[0] != L'\0'))
    {
        error = RegSetValueExW(
            key, L"Desc", 0, REG_SZ, reinterpret_cast<const BYTE *>(entry->description),
            (DWORD)(wcslen(entry->description) + 1) * sizeof(WCHAR));
    }
    if (error == ERROR_SUCCESS)
    {
        DWORD useRequiresMappingsPolicy = entry->useRequiresMappingsPolicy;
        error = RegSetValueExW(
            key, L"UseRequiresMappingsPolicy", 0, REG_DWORD,
            reinterpret_cast<const BYTE *>(&useRequiresMappingsPolicy), sizeof(useRequiresMappingsPolicy));
    }
    if (error == ERROR_SUCCESS)
    {
        error = RegSetValueExW(
            key, L"IdleDisconnectTimeout", 0, REG_DWORD,
            reinterpret_cast<const BYTE *>(&entry->idleDisconnectTimeout), sizeof(entry->idleDisconnectTimeout));
    }

    //
    // Only some editions let the service write here, so that is no failure.
    //
    if (error == ERROR_ACCESS_DENIED)
    {
        error = ERROR_SUCCESS;
    }
    else if (error != ERROR_SUCCESS)
    {
        RemoveWcmMultiplexingTableConnectionEntry(connectionName);
    }

    if (key != nullptr)
    {
        RegCloseKey(key);
    }
    return error;
}

ULONG RemoveWcmMultiplexingTableConnectionEntry(PCWSTR connectionName)
{
    if (connectionName == nullptr)
    {
        return ERROR_INVALID_PARAMETER;
    }

    std::wstring path;
    ULONG error = GetPersistentRegPathWstring(WcmRootPath, WwanConnectionsKey, path);
    if (error != ERROR_SUCCESS)
    {
        return error;
    }

    HKEY key = nullptr;
    error = RegOpenKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), 0, KEY_ALL_ACCESS, &key);
    if (error == ERROR_ACCESS_DENIED)
    {
        return ERROR_SUCCESS;
    }
    if (error == ERROR_SUCCESS)
    {
        error = RegDeleteTreeW(key, connectionName);
        RegCloseKey(key);
    }
    return error;
}
