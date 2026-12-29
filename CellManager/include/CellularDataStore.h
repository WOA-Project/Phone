/*++

Module Name:

    CellularDataStore.h

Abstract:

    The data store of CellularAPI.dll: named values for each SIM card, and the
    access points Windows Phone 8.1 kept there.

--*/

#pragma once

//
// The names of the values are not public.
//
enum UICCDATASTOREACCESSMODE
{
    UiccDataStoreAccessMode_2 = 2       // the one CellManager uses
};

enum UICCDATASTORELOCATION
{
    UiccDataStoreLocation_1 = 1,        // the one CellManager uses
    UiccDataStoreLocation_2 = 2         // the one of IOemCellularDataStore
};

//
// The last SIM cards in the device.
//
struct UICCDATASTOREENTRY
{
    ULONG position;                     // 0x00
    ULONG iccIdLength;                  // 0x04, of the name of the key
    BYTE iccId[10];                     // 0x08
};

struct UICCDATASTOREINFO
{
    ULONG count;                        // 0x00
    UICCDATASTOREENTRY entries[10];     // 0x04
};
static_assert(sizeof(UICCDATASTOREINFO) == 0xCC, "UICCDATASTOREINFO");

struct __declspec(uuid("3dabd73c-fc06-40b5-b5e0-16a863ef377c")) ICellularDataStoreInternal : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE SetNamedValue(
        const BYTE *iccId,
        ULONG iccIdLength,
        PCWSTR storeName,
        PCWSTR valueName,
        const BYTE *value,
        ULONG valueSize,
        UICCDATASTOREACCESSMODE accessMode,
        UICCDATASTORELOCATION location) = 0;

    virtual HRESULT STDMETHODCALLTYPE GetNamedValue(
        const BYTE *iccId,
        ULONG iccIdLength,
        PCWSTR storeName,
        PCWSTR valueName,
        BYTE *value,
        ULONG *valueSize,
        UICCDATASTOREACCESSMODE accessMode,
        UICCDATASTORELOCATION location) = 0;

    virtual HRESULT STDMETHODCALLTYPE GetUiccDataStoreInfo(UICCDATASTOREINFO *info) = 0;
    virtual HRESULT STDMETHODCALLTYPE UiccDatastoreHousekeep() = 0;
    virtual HRESULT STDMETHODCALLTYPE AddUiccDataStoreEntry(const BYTE *iccId, ULONG iccIdLength) = 0;
};

enum CELLULARAPNAUTHTYPE : ULONG
{
    CellularApnAuthTypePap = 0,
    CellularApnAuthTypeChap = 1,
    CellularApnAuthTypeNone = 2
};

enum CELLULARAPNIPTYPE : ULONG
{
    CellularApnIpTypeIPv4 = 0,
    CellularApnIpTypeIPv6 = 1,
    CellularApnIpTypeIPv4v6 = 2
};

struct CellularInternetApnSettings
{
    WCHAR accessPoint[64];              // 0x000
    WCHAR userName[128];                // 0x080
    WCHAR password[128];                // 0x180, stored encrypted after the settings
    CELLULARAPNAUTHTYPE authType;       // 0x280
    WCHAR proxyServer[256];             // 0x284
    WCHAR proxyPort[6];                 // 0x484
    CELLULARAPNIPTYPE ipType;           // 0x490
};
static_assert(sizeof(CellularInternetApnSettings) == 0x494, "CellularInternetApnSettings");

struct CellularMmsApnSettings : public CellularInternetApnSettings
{
    WCHAR mmscUrl[256];                 // 0x494
    WCHAR mmscPort[6];                  // 0x694
    WCHAR maximumMessageSize[6];        // 0x6A0
};
static_assert(sizeof(CellularMmsApnSettings) == 0x6AC, "CellularMmsApnSettings");
