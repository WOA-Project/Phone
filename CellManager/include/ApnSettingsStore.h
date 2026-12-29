/*++

Module Name:

    ApnSettingsStore.h

Abstract:

    Access points the user entered in earlier versions, from the data store of
    CellularAPI.dll.

--*/

#pragma once

#include "CellularDataStore.h"

class CApnSettingsStore
{
public:
    explicit CApnSettingsStore(IUnknown *cellular) : m_dataStore(cellular)
    {
    }

    HRESULT LoadInternetApnSettingsFromCellularDataStore(
        const BYTE *iccId, ULONG iccIdLength, CellularInternetApnSettings *settings);

    HRESULT LoadMmsApnSettingsFromCellularDataStore(
        const BYTE *iccId, ULONG iccIdLength, CellularMmsApnSettings *settings);

    HRESULT InvalidateInternetApnSettingsInCellularDataStore(const BYTE *iccId, ULONG iccIdLength);
    HRESULT InvalidateMmsApnSettingsInCellularDataStore(const BYTE *iccId, ULONG iccIdLength);

    //
    // The SIM cards that have or had settings.
    //
    HRESULT GetUiccDataStoreInfo(UICCDATASTOREINFO *info)
    {
        return m_dataStore->GetUiccDataStoreInfo(info);
    }

private:
    static HRESULT DecryptApnPassword(BYTE *encrypted, ULONG encryptedSize, PWSTR password);

    ATL::CComQIPtr<ICellularDataStoreInternal> m_dataStore;     // 0x00
};
