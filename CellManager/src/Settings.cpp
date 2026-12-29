/*++

Module Name:

    Settings.cpp

Abstract:

    Settings CellManager keeps in the registry.

--*/

#include "pch.h"
#include "Settings.h"

namespace CellManager
{
namespace
{
//
// Writes a value to the key with the state of CellManager.
//
void SetStateDWORD(PCWSTR valueName, ULONG data)
{
    HKEY key = nullptr;

    if ((PersistentRegPathCreateKey(
             REG_ROOT_PATH_CELLMANAGER_STATE, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key, nullptr) != ERROR_SUCCESS) ||
        (RegSetValueExW(key, valueName, 0, REG_DWORD, (const BYTE *)&data, sizeof(data)) != ERROR_SUCCESS))
    {
        MicrosoftTelemetryAssertTriggeredNoArgs();
    }
    if (key != nullptr)
    {
        RegCloseKey(key);
    }
}

ULONG GetStateDWORD(PCWSTR valueName, ULONG defaultData)
{
    ULONG data = defaultData;

    if (PersistentRegPathGetDWORD(REG_ROOT_PATH_CELLMANAGER_STATE, nullptr, valueName, &data) != ERROR_SUCCESS)
    {
        return defaultData;
    }
    return data;
}

//
// The state of each executor has its index as last character of the name.
//
std::wstring GetCanValueName(PCWSTR valueName, ULONG canIndex)
{
    std::wstring name(valueName);

    name.push_back((WCHAR)(L'0' + canIndex));
    return name;
}
}

void CSettings::SetCanStateFlags(ULONG canIndex, ULONG flags)
{
    SetStateDWORD(GetCanValueName(L"CanInternalStates", canIndex).c_str(), flags);
}

ULONG CSettings::GetCanStateFlags(ULONG canIndex)
{
    return GetStateDWORD(GetCanValueName(L"CanInternalStates", canIndex).c_str(), 0);
}

void CSettings::SetCachedPreferredSystemTypes(ULONG canIndex, ULONG systemTypes)
{
    SetStateDWORD(GetCanValueName(L"CachedPreferredSystemTypes", canIndex).c_str(), systemTypes);
}

ULONG CSettings::GetCachedPreferredSystemTypes(ULONG canIndex)
{
    return GetStateDWORD(GetCanValueName(L"CachedPreferredSystemTypes", canIndex).c_str(), 0);
}

void CSettings::SetCanPowerState(ULONG canIndex, bool powerOn)
{
    SetStateDWORD(GetCanValueName(L"CanPowerState", canIndex).c_str(), powerOn);
}

bool CSettings::GetCanPowerState(ULONG canIndex)
{
    return GetStateDWORD(GetCanValueName(L"CanPowerState", canIndex).c_str(), TRUE) != 0;
}

std::unique_ptr<WCHAR[]> CSettings::GetPreferredDataProviderList()
{
    PWSTR list = nullptr;

    if (_GetRegistryString(
            REG_ROOT_PATH_CELLULAR_SETTINGS, L"DeviceSpecific", L"PreferredDataProviderList", &list) == 0)
    {
        list = nullptr;
    }
    return std::unique_ptr<WCHAR[]>(list);
}

ULONG CSettings::_GetRegistryMVSettingDWORD(PCWSTR imsi, PCWSTR valueName, ULONG *data)
{
    if (imsi != nullptr)
    {
        std::wstring subKey;

        subKey.append(L"IMSISpecific\\");
        subKey.append(imsi);
        subKey.append(L"\\General");
        if (PersistentRegPathGetDWORD(REG_ROOT_PATH_CELLULAR_SETTINGS, subKey.c_str(), valueName, data) ==
            ERROR_SUCCESS)
        {
            return ERROR_SUCCESS;
        }
    }
    return PersistentRegPathGetDWORD(
        REG_ROOT_PATH_CELLULAR_SETTINGS, L"IMSISpecific\\Default\\General", valueName, data);
}

//
// Returns a Windows error code in spite of its type.
//
HRESULT CSettings::_GetRegistryCellUxMVSettingDWORD(PCWSTR imsi, PCWSTR valueName, ULONG *data)
{
    if (imsi != nullptr)
    {
        std::wstring subKey;

        subKey.append(L"IMSISpecific\\");
        subKey.append(imsi);
        subKey.append(L"\\CellUX");
        if (PersistentRegPathGetDWORD(REG_ROOT_PATH_CELLULAR_SETTINGS, subKey.c_str(), valueName, data) ==
            ERROR_SUCCESS)
        {
            return ERROR_SUCCESS;
        }
    }
    return PersistentRegPathGetDWORD(
        REG_ROOT_PATH_CELLULAR_SETTINGS, L"IMSISpecific\\Default\\CellUX", valueName, data);
}

ULONG CSettings::_GetRegistryString(_REG_ROOT_PATH rootPath, PCWSTR subKey, PCWSTR valueName, PWSTR *data)
{
    ULONG size = 0;

    CELL_ASSERT(data != nullptr);
    *data = nullptr;

    if (PersistentRegPathGetValue(rootPath, subKey, valueName, RRF_RT_REG_SZ, nullptr, nullptr, &size) ==
        ERROR_SUCCESS)
    {
        //
        // The size is in bytes, so the buffer is twice as large as needed.
        //
        *data = new WCHAR[size + 1];
        if (PersistentRegPathGetValue(rootPath, subKey, valueName, RRF_RT_REG_SZ, nullptr, *data, &size) !=
            ERROR_SUCCESS)
        {
            //
            // The pointer and the size stay as they are. Callers cannot tell.
            //
            delete[] *data;
        }
    }
    return size;
}

std::unique_ptr<WCHAR[]> CSettings::GetSimPersoListWithImsi(PCWSTR imsi, PCWSTR valueName)
{
    std::unique_ptr<WCHAR[]> list;
    PWSTR data = nullptr;
    ULONG size = 0;

    if (imsi != nullptr)
    {
        std::wstring subKey;

        subKey.append(L"IMSISpecific\\");
        subKey.append(imsi);
        subKey.append(L"\\General");
        size = _GetRegistryString(REG_ROOT_PATH_CELLULAR_SETTINGS, subKey.c_str(), valueName, &data);
        list.reset((size != 0) ? data : nullptr);
    }
    if ((size == 0) &&
        (_GetRegistryString(
             REG_ROOT_PATH_CELLULAR_SETTINGS, L"IMSISpecific\\Default\\General", valueName, &data) != 0))
    {
        list.reset(data);
    }
    return list;
}

void CSettings::SetCdmaProvisioningInProgress(bool inProgress)
{
    SetStateDWORD(L"ProvisioningActive0", inProgress);
}

std::unique_ptr<WCHAR[]> CSettings::GetMultivariantProvisionedSPN(PCWSTR imsi)
{
    std::unique_ptr<WCHAR[]> name;

    if (imsi != nullptr)
    {
        std::wstring subKey;
        PWSTR data = nullptr;

        subKey.append(L"IMSISpecific\\");
        subKey.append(imsi);
        subKey.append(L"\\General");
        if (_GetRegistryString(
                REG_ROOT_PATH_CELLULAR_SETTINGS, subKey.c_str(), L"MultivariantProvisionedSPN", &data) != 0)
        {
            name.reset(data);
        }
    }
    return name;
}

HRESULT CSettings::_GetMVRegistryDWORDwithSubkeyPath(PCWSTR imsi, PCWSTR subKey, PCWSTR valueName, ULONG& data)
{
    std::wstring imsiPath;
    std::wstring defaultPath;

    if ((imsi != nullptr) && (*imsi != L'\0'))
    {
        imsiPath = L"IMSISpecific\\";
        imsiPath.append(imsi);
        imsiPath.append(subKey);
        if (PersistentRegPathGetDWORD(REG_ROOT_PATH_CELLULAR_SETTINGS, imsiPath.c_str(), valueName, &data) ==
            ERROR_SUCCESS)
        {
            return S_OK;
        }
    }

    defaultPath = L"IMSISpecific\\";
    defaultPath.append(L"Default");
    defaultPath.append(subKey);
    return HRESULT_FROM_WIN32(
        PersistentRegPathGetDWORD(REG_ROOT_PATH_CELLULAR_SETTINGS, defaultPath.c_str(), valueName, &data));
}

ULONG CSettings::GetDisabledSystemTypes(ULONG slotIndex)
{
    std::wstring valueName = GetSlotSpecificValue(L"ExcludedSystemTypes", slotIndex);
    ULONG systemTypes = 0;

    if (PersistentRegPathGetDWORD(
            REG_ROOT_PATH_CELLULAR_SETTINGS, L"DeviceSpecific", valueName.c_str(), &systemTypes) != ERROR_SUCCESS)
    {
        return 0;
    }
    return systemTypes;
}

void CSettings::SetLastRoamingPLMN(ULONG canIndex, ULONG plmn)
{
    HKEY key = nullptr;
    bool succeeded = false;

    if (PersistentRegPathCreateKey(
            REG_ROOT_PATH_CELLMANAGER_STATE, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key, nullptr) == ERROR_SUCCESS)
    {
        std::wstring valueName;
        WCHAR number[2] = {};

        valueName.append(L"LastRoamingPlmn");
        if (_itow_s(canIndex + 1, number, ARRAYSIZE(number), 10) == 0)
        {
            valueName.append(L"Can");
            valueName.append(number);
        }
        succeeded =
            (RegSetValueExW(key, valueName.c_str(), 0, REG_DWORD, (const BYTE *)&plmn, sizeof(plmn)) == ERROR_SUCCESS);
    }
    CELL_ASSERT(succeeded);
    if (key != nullptr)
    {
        RegCloseKey(key);
    }
}

std::wstring CSettings::GetSlotSpecificValue(PCWSTR valueName, ULONG slotIndex)
{
    std::wstring name;

    if (slotIndex != 0)
    {
        WCHAR number[2] = {};

        if (_itow_s(slotIndex + 1, number, ARRAYSIZE(number), 10) == 0)
        {
            name.append(L"Slot");
            name.append(number);
        }
    }
    name.append(valueName);
    return name;
}
}
