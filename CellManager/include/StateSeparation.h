/*++

Module Name:

    StateSeparation.h

Abstract:

    Values below one of the persistent registry paths of MobileNetworking.dll.

--*/

#pragma once

//
// The first argument of GetPersistentRegPath. The names are not public; these
// ones say what CellManager keeps there.
//
enum _REG_ROOT_PATH : ULONG
{
    REG_ROOT_PATH_CELLULAR_SETTINGS = 1,            // DeviceSpecific, IMSISpecific\<IMSI or Default>
    REG_ROOT_PATH_CELLMANAGER_STATE = 17,           // what CellManager remembers over a restart
    REG_ROOT_PATH_SIDMCC_EXCEPTIONS_MICROSOFT = 20, // Conflict0, Conflict1, ...
    REG_ROOT_PATH_SIDMCC_EXCEPTIONS_OEM = 21        // Conflict0, Conflict1, ...
};

//
// All functions return a Windows error code, not an HRESULT.
//
class StateSeparation
{
public:
    explicit StateSeparation(_REG_ROOT_PATH rootPath);

    LSTATUS GetDWORD(PCWSTR subKey, PCWSTR valueName, ULONG *data) const;
    LSTATUS GetString(PCWSTR subKey, PCWSTR valueName, std::wstring& data) const;
    LSTATUS SetDWORD(PCWSTR subKey, PCWSTR valueName, ULONG data) const;

private:
    std::wstring GetPath(PCWSTR subKey) const;

    std::wstring m_rootPath;            // 0x00
};
