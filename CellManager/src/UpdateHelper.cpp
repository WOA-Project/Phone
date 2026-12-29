/*++

Module Name:

    UpdateHelper.cpp

Abstract:

    Moves settings of older versions to where this one expects them.

--*/

#include "pch.h"
#include <winhttp.h>
#include "WinHttpConnection.h"
#include "UpdateHelper.h"

#pragma comment(lib, "winhttp.lib")

namespace
{
WCHAR ToHexDigit(BYTE nibble)
{
    return (WCHAR)(nibble + ((nibble < 10) ? L'0' : (L'A' - 10)));
}

//
// If a string is empty or has only spaces and tabs.
//
bool IsBlank(PCWSTR string)
{
    for (; *string != L'\0'; ++string)
    {
        if ((*string != L' ') && (*string != L'\t'))
        {
            return false;
        }
    }
    return true;
}

HRESULT SetConnectionProxy(const WWAN_PROFILE& profile, CellularInternetApnSettings *settings)
{
    WCHAR empty[] = L"";
    WINHTTP_CONNECTION_PROXY_INFO proxyInfo = {};

    proxyInfo.Version = WINHTTP_CONNECTION_PROXY_INFO_CURRENT_VERSION;
    proxyInfo.pwszFriendlyName = empty;
    proxyInfo.Flags = 0;
    proxyInfo.Switch = WINHTTP_CONNECTION_PROXY_INFO_SWITCH_CONFIG;
    proxyInfo.Config.pwszServer = settings->proxyServer;
    proxyInfo.Config.pwszUsername = empty;
    proxyInfo.Config.pwszPassword = empty;
    proxyInfo.Config.pwszException = empty;
    proxyInfo.Config.pwszExtraInfo = empty;
    proxyInfo.Config.Port = (WORD)_wtoi(settings->proxyPort);
    return HRESULT_FROM_WIN32(
        WinHttpConnectionSetProxyInfo(profile.name, WINHTTP_CONNECTION_PROXY_TYPE_HTTP, &proxyInfo));
}
}

//
// UpdateHelper
//

HRESULT UpdateHelper::Initialize()
{
    std::unique_ptr<ICellCoreUpdatePlugin> plugin(
        new (std::nothrow) CManualAPNSettingsBlueToThresholdPlugin(m_apnSettingsStore));

    if (plugin == nullptr)
    {
        EventWriteCellCoreUpdate_InvalidHR(33, (ULONG)E_OUTOFMEMORY);
        return E_OUTOFMEMORY;
    }
    m_plugins.push_back(std::move(plugin));
    return S_OK;
}

//
// CManualAPNSettingsBlueToThresholdPlugin
//

HRESULT CManualAPNSettingsBlueToThresholdPlugin::CheckUpdate()
{
    UICCDATASTOREINFO info = {};
    CellularInternetApnSettings internetSettings;
    CellularMmsApnSettings mmsSettings;

    HRESULT hr = m_apnSettingsStore->GetUiccDataStoreInfo(&info);
    if (hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND))
    {
        //
        // There never was a data store.
        //
        return S_OK;
    }
    if (FAILED(hr))
    {
        return hr;
    }

    for (ULONG i = 0; i < info.count; ++i)
    {
        const UICCDATASTOREENTRY& entry = info.entries[i];
        WCHAR iccId[2 * ARRAYSIZE(entry.iccId) + 1] = {};

        for (ULONG j = 0; j < ARRAYSIZE(entry.iccId); ++j)
        {
            //
            // The first digit is in the low nibble.
            //
            iccId[2 * j] = ToHexDigit(entry.iccId[j] & 0xF);
            iccId[2 * j + 1] = ToHexDigit(entry.iccId[j] >> 4);
        }
        iccId[ARRAYSIZE(iccId) - 1] = L'\0';

        //
        // Settings that cannot be moved stay in the data store and do not keep
        // the others from being moved.
        //
        if (SUCCEEDED(m_apnSettingsStore->LoadInternetApnSettingsFromCellularDataStore(
                entry.iccId, entry.iccIdLength, &internetSettings)) &&
            SUCCEEDED(AddInternetProfileFromCellularInternetApnSettings(&internetSettings, iccId)))
        {
            m_apnSettingsStore->InvalidateInternetApnSettingsInCellularDataStore(entry.iccId, entry.iccIdLength);
        }
        if (SUCCEEDED(m_apnSettingsStore->LoadMmsApnSettingsFromCellularDataStore(
                entry.iccId, entry.iccIdLength, &mmsSettings)) &&
            SUCCEEDED(AddMmsProfileFromCellularInternetApnSettings(&mmsSettings, iccId)))
        {
            m_apnSettingsStore->InvalidateMmsApnSettingsInCellularDataStore(entry.iccId, entry.iccIdLength);
        }
    }
    return S_OK;
}

HRESULT CManualAPNSettingsBlueToThresholdPlugin::AddInternetProfileFromCellularInternetApnSettings(
    CellularInternetApnSettings *settings, WCHAR (&iccId)[21])
{
    WWAN_PROFILE profile;

    //
    // Unlike the MMS profile this one does not get the values of
    // WwanProfileInit that are not 0.
    //
    ZeroMemory(&profile, sizeof(profile));

    if (FAILED(StringCchCopyW(profile.name, ARRAYSIZE(profile.name), L"Migrated_Internet_profile_for_")) ||
        FAILED(StringCchCatW(profile.name, ARRAYSIZE(profile.name), iccId)))
    {
        return E_INVALIDARG;
    }

    HRESULT hr = CellularInternetApnSettingsToWwanProfile(&profile, settings, iccId, TRUE);
    if (FAILED(hr))
    {
        return hr;
    }

    hr = SetWwanProfile(&profile);
    if (SUCCEEDED(hr) && !IsBlank(settings->proxyServer))
    {
        hr = SetConnectionProxy(profile, settings);
    }
    WwanProfileCleanup(&profile);
    return hr;
}

HRESULT CManualAPNSettingsBlueToThresholdPlugin::AddMmsProfileFromCellularInternetApnSettings(
    CellularMmsApnSettings *settings, WCHAR (&iccId)[21])
{
    WWAN_PROFILE profile;

    ZeroMemory(&profile, sizeof(profile));
    WwanProfileInit(&profile);

    if (FAILED(StringCchCopyW(profile.name, ARRAYSIZE(profile.name), L"Migrated_MMS_profile_for_")) ||
        FAILED(StringCchCatW(profile.name, ARRAYSIZE(profile.name), iccId)))
    {
        return E_INVALIDARG;
    }

    HRESULT hr = CellularMmsApnSettingsToWwanProfile(&profile, settings, iccId);
    if (FAILED(hr))
    {
        return hr;
    }

    hr = SetWwanProfile(&profile);
    if (SUCCEEDED(hr) && !IsBlank(settings->proxyServer))
    {
        //
        // Without its proxy the profile is kept all the same.
        //
        SetConnectionProxy(profile, settings);

        //
        // Lets the connection exist next to the one for the Internet.
        //
        std::unique_ptr<WCM_CONNECTION_ENTRY> entry(new (std::nothrow) WCM_CONNECTION_ENTRY());
        if (entry != nullptr)
        {
            entry->useRequiresMappingsPolicy = true;
            hr = HRESULT_FROM_WIN32(AddWcmMultiplexingTableConnectionEntry(profile.name, profile.name, entry.get()));
        }
        else
        {
            hr = E_OUTOFMEMORY;
        }
    }
    WwanProfileCleanup(&profile);
    return hr;
}

HRESULT CManualAPNSettingsBlueToThresholdPlugin::CellularInternetApnSettingsToWwanProfile(
    WWAN_PROFILE *profile, const CellularInternetApnSettings *settings, WCHAR (&iccId)[21], BOOL internet)
{
    profile->isDefault = internet;
    profile->profileCreationType = 0;
    profile->isAdditionalPdpContextProfile = !internet;
    if (FAILED(StringCchCopyW(profile->simIccId, ARRAYSIZE(profile->simIccId), iccId)))
    {
        return E_INVALIDARG;
    }
    profile->unknownC7C = internet;
    profile->connectionMode = internet ? WwanConnectionModeAuto : WwanConnectionModeManual;

    switch (settings->authType)
    {
    case CellularApnAuthTypePap:
        profile->authProtocol = WwanAuthProtocolPap;
        break;

    case CellularApnAuthTypeChap:
        profile->authProtocol = WwanAuthProtocolChap;
        break;

    case CellularApnAuthTypeNone:
        profile->authProtocol = WwanAuthProtocolNone;
        break;

    default:
        profile->authProtocol = WwanAuthProtocolInvalid;
        break;
    }

    switch (settings->ipType)
    {
    case CellularApnIpTypeIPv4:
        profile->ipType = WwanIpTypeIPv4;
        break;

    case CellularApnIpTypeIPv6:
        profile->ipType = WwanIpTypeIPv6;
        break;

    case CellularApnIpTypeIPv4v6:
        profile->ipType = WwanIpTypeIPv4v6;
        break;

    default:
        profile->ipType = WwanIpTypeDefault;
        break;
    }
    profile->contextFlags |= WWAN_CONTEXT_HAS_IP_TYPE;

    if (IsBlank(settings->accessPoint))
    {
        profile->contextFlags &= ~WWAN_CONTEXT_HAS_ACCESS_STRING;
    }
    else
    {
        profile->contextFlags |= WWAN_CONTEXT_HAS_ACCESS_STRING;
        if (FAILED(StringCchCopyW(
                profile->accessString, ARRAYSIZE(profile->accessString), settings->accessPoint)))
        {
            return E_INVALIDARG;
        }
    }

    if (IsBlank(settings->userName))
    {
        profile->contextFlags &= ~WWAN_CONTEXT_HAS_USER_NAME;
    }
    else
    {
        profile->contextFlags |= WWAN_CONTEXT_HAS_USER_NAME;
        if (FAILED(StringCchCopyW(profile->userName, 256, settings->userName)))
        {
            return E_INVALIDARG;
        }
    }

    if (IsBlank(settings->password))
    {
        profile->ignorePassword = TRUE;
        profile->contextFlags &= ~WWAN_CONTEXT_HAS_PASSWORD;
    }
    else
    {
        profile->contextFlags |= WWAN_CONTEXT_HAS_PASSWORD;
        if (FAILED(StringCchCopyW(profile->password, ARRAYSIZE(profile->password), settings->password)))
        {
            return E_INVALIDARG;
        }
    }

    profile->isExtendedProfile = TRUE;
    profile->purposeGroupCount = 1;
    profile->purposeGroups[0] = WWAN_PROFILE_SET_GUID_INTERNET_AO;
    return S_OK;
}

HRESULT CManualAPNSettingsBlueToThresholdPlugin::CellularMmsApnSettingsToWwanProfile(
    WWAN_PROFILE *profile, const CellularMmsApnSettings *settings, WCHAR (&iccId)[21])
{
    HRESULT hr = CellularInternetApnSettingsToWwanProfile(profile, settings, iccId, FALSE);
    if (FAILED(hr))
    {
        return hr;
    }

    if (FAILED(StringCchCopyW(profile->mmscUrl, ARRAYSIZE(profile->mmscUrl), settings->mmscUrl)))
    {
        return E_INVALIDARG;
    }
    profile->mmscPort = IsBlank(settings->mmscPort) ? 0 : _wtoi(settings->mmscPort);
    profile->mmsMaximumMessageSize = _wtoi(settings->maximumMessageSize);
    profile->purposeGroupCount = 1;
    profile->purposeGroups[0] = WWAN_PROFILE_SET_GUID_MMS_OD;
    return S_OK;
}

HRESULT CManualAPNSettingsBlueToThresholdPlugin::SetWwanProfile(WWAN_PROFILE *profile)
{
    PWSTR xml = nullptr;

    ULONG error = WwanProfileGenerateXml(profile, 2, &xml, FALSE);
    if (error == ERROR_SUCCESS)
    {
        WWAN_PROFILE_INFO profileInfo = {};
        GUID interfaceId = {};
        WWAN_PROFILE_INVALID_REASON invalidReason = (WWAN_PROFILE_INVALID_REASON)0;
        bool found = false;

        CWwanManager *manager = CWwanManager::GetInstance();
        if (manager != nullptr)
        {
            error = manager->SearchProfileHandler(&interfaceId, xml, &profileInfo);
            found = (error == ERROR_SUCCESS);
        }
        else
        {
            WwanLog::Warning("SearchProfile", nullptr, L"Singleton CWwanManager is not instantiated");
        }

        //
        // A profile that was moved already is not written again.
        //
        if (!found)
        {
            manager = CWwanManager::GetInstance();
            if (manager != nullptr)
            {
                error = manager->SetProfileHandler(&GUID_NULL, 0, xml, FALSE, nullptr, nullptr, &invalidReason);
            }
            else
            {
                WwanLog::Warning("SetProfile", nullptr, L"Singleton CWwanManager is not instantiated");
                error = ERROR_NOT_FOUND;
            }
        }
    }
    if (xml != nullptr)
    {
        WwanMemFree(xml);
    }
    return HRESULT_FROM_WIN32(error);
}
