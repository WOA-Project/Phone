/*++

Module Name:

    UpdateHelper.h

Abstract:

    Moves settings of older versions to where this one expects them.

--*/

#pragma once

#include "ApnSettingsStore.h"
#include "WwanTypes.h"

class ICellCoreUpdatePlugin
{
public:
    virtual HRESULT CheckUpdate() = 0;
    virtual ~ICellCoreUpdatePlugin() = default;
};

//
// Windows Phone 8.1 ("Blue") kept the access points in the data store of
// CellularAPI.dll. Windows 10 ("Threshold") has profiles of the WWAN service.
//
class CManualAPNSettingsBlueToThresholdPlugin : public ICellCoreUpdatePlugin
{
public:
    explicit CManualAPNSettingsBlueToThresholdPlugin(std::shared_ptr<CApnSettingsStore> apnSettingsStore)
    {
        m_apnSettingsStore = apnSettingsStore;
    }

    HRESULT CheckUpdate() override;

private:
    HRESULT AddInternetProfileFromCellularInternetApnSettings(
        CellularInternetApnSettings *settings, WCHAR (&iccId)[21]);

    HRESULT AddMmsProfileFromCellularInternetApnSettings(CellularMmsApnSettings *settings, WCHAR (&iccId)[21]);

    HRESULT CellularInternetApnSettingsToWwanProfile(
        WWAN_PROFILE *profile, const CellularInternetApnSettings *settings, WCHAR (&iccId)[21], BOOL internet);

    HRESULT CellularMmsApnSettingsToWwanProfile(
        WWAN_PROFILE *profile, const CellularMmsApnSettings *settings, WCHAR (&iccId)[21]);

    HRESULT SetWwanProfile(WWAN_PROFILE *profile);

    std::shared_ptr<CApnSettingsStore> m_apnSettingsStore;      // 0x08
};

class UpdateHelper
{
public:
    explicit UpdateHelper(std::shared_ptr<CApnSettingsStore> apnSettingsStore)
    {
        m_apnSettingsStore = apnSettingsStore;
    }

    HRESULT Initialize();

    //
    // The plug-ins in the order they have to run.
    //
    const std::vector<std::unique_ptr<ICellCoreUpdatePlugin>>& GetPlugins() const { return m_plugins; }

private:
    std::vector<std::unique_ptr<ICellCoreUpdatePlugin>> m_plugins;  // 0x00
    std::shared_ptr<CApnSettingsStore> m_apnSettingsStore;          // 0x18
};
