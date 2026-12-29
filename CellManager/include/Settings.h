/*++

Module Name:

    Settings.h

Abstract:

    Settings CellManager keeps in the registry.

--*/

#pragma once

#include "StateSeparation.h"

namespace CellManager
{
class CSettings
{
public:
    virtual ~CSettings() = default;

    //
    // State of the executors, slots and SIM cards that outlives a restart.
    //
    void SetCanStateFlags(ULONG canIndex, ULONG flags);
    ULONG GetCanStateFlags(ULONG canIndex);
    void SetCachedPreferredSystemTypes(ULONG canIndex, ULONG systemTypes);
    ULONG GetCachedPreferredSystemTypes(ULONG canIndex);
    void SetCanPowerState(ULONG canIndex, bool powerOn);
    bool GetCanPowerState(ULONG canIndex);
    void SetCdmaProvisioningInProgress(bool inProgress);
    void SetLastRoamingPLMN(ULONG canIndex, ULONG plmn);

    //
    // Settings of the device.
    //
    std::unique_ptr<WCHAR[]> GetPreferredDataProviderList();
    ULONG GetDisabledSystemTypes(ULONG slotIndex);

    //
    // Settings of the operator. Without an IMSI, or if there is nothing for it,
    // those of the IMSI "Default".
    //
    static ULONG _GetRegistryMVSettingDWORD(PCWSTR imsi, PCWSTR valueName, ULONG *data);
    static HRESULT _GetRegistryCellUxMVSettingDWORD(PCWSTR imsi, PCWSTR valueName, ULONG *data);
    static HRESULT _GetMVRegistryDWORDwithSubkeyPath(PCWSTR imsi, PCWSTR subKey, PCWSTR valueName, ULONG& data);
    static std::unique_ptr<WCHAR[]> GetSimPersoListWithImsi(PCWSTR imsi, PCWSTR valueName);
    std::unique_ptr<WCHAR[]> GetMultivariantProvisionedSPN(PCWSTR imsi);

    //
    // Returns the size of the string in bytes, 0 if there is none. The caller
    // frees the string with delete[].
    //
    static ULONG _GetRegistryString(_REG_ROOT_PATH rootPath, PCWSTR subKey, PCWSTR valueName, PWSTR *data);

    //
    // The name of a value for a slot: as it is for the first one, with "Slot2"
    // before it for the second.
    //
    static std::wstring GetSlotSpecificValue(PCWSTR valueName, ULONG slotIndex);
};
}
