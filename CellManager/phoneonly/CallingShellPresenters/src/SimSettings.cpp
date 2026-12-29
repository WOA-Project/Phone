/*++

Module Name:

    SimSettings.cpp

Abstract:

    The settings of one SIM

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <memory>
#include <new>
#include "CallProgressNeeds.h"
#include "Platform.h"
#include "SimSettings.h"

namespace
{
const WCHAR SettingsPath[] = L"\\Settings";
const WCHAR PhoneProviderPath[] = L"\\Service\\PhoneProvider";
const WCHAR CellularProviderPath[] = L"\\Service\\CellularProvider";

bool IsAnyNumber(const DWORD *)
{
    return true;
}

bool IsCallerIdSetting(const DWORD *value)
{
    return *value <= 4;
}

bool IsCachedVideoSetting(const DWORD *value)
{
    return *value <= 2;
}

//
// The settings without a default let only their derived classes read them
//
class TextReader : public TextSettingWithoutDefault
{
public:
    static HRESULT Read(TextSettingWithoutDefault &setting, HKEY key, Text *value, BOOL *found)
    {
        return (setting.*&TextReader::ReadFrom)(key, value, found);
    }
};

class NumberReader : public NumberSettingWithoutDefault
{
public:
    static HRESULT Read(NumberSettingWithoutDefault &setting, HKEY key, DWORD *value, BOOL *found)
    {
        return (setting.*&NumberReader::ReadFrom)(key, value, found);
    }
};
}

SettingSubKey::~SettingSubKey()
{
    if (m_key != nullptr)
    {
        RegCloseKey(m_key);
    }
}

HRESULT SettingSubKey::Create(const SettingsKey *owner, PCWSTR subPath)
{
    Text path;
    HRESULT hr = SettingsKey::JoinPath(owner->Path(), subPath, &path);
    if (FAILED(hr))
    {
        return hr;
    }

    if (m_key != nullptr)
    {
        RegCloseKey(m_key);
        m_key = nullptr;
    }
    Expect(owner->Root() != nullptr);

    const REGSAM access = KEY_QUERY_VALUE | KEY_SET_VALUE | KEY_NOTIFY;
    LSTATUS status = CreatePhoneKey(owner->Root(), path.Get(), 0, access, &m_key, nullptr);
    if (status == ERROR_CHILD_MUST_BE_VOLATILE)
    {
        status = CreatePhoneKey(owner->Root(), path.Get(), REG_OPTION_VOLATILE, access, &m_key, nullptr);
    }
    return HRESULT_FROM_WIN32(status);
}

HRESULT NumberSettingWithSubKey::Initialize(PCWSTR name, SettingsKey *owner, DWORD defaultValue, PCWSTR subPath,
                                            NumberCheck check)
{
    HRESULT hr = NumberSetting::Initialize(name, owner, defaultValue, check);
    return FAILED(hr) ? hr : m_subKey.Create(owner, subPath);
}

HRESULT TextSettingWithSubKey::Initialize(PCWSTR name, SettingsKey *owner, const Text &defaultValue)
{
    HRESULT hr = TextSetting::Initialize(name, owner, defaultValue);
    return FAILED(hr) ? hr : m_subKey.Create(owner, SettingsPath);
}

HRESULT TextListSettingWithSubKey::Initialize(PCWSTR name, SettingsKey *owner, const TextList &defaultValues)
{
    HRESULT hr = TextListSetting::Initialize(name, owner, defaultValues);
    return FAILED(hr) ? hr : m_subKey.Create(owner, SettingsPath);
}

//
// The original also copies an empty list of defaults
//
HRESULT FactoryListSettingWithSubKey::Initialize(PCWSTR name, SettingsKey *owner)
{
    HRESULT hr = FactoryListSetting::Initialize(name, owner);
    return FAILED(hr) ? hr : m_subKey.Create(owner, CellularProviderPath);
}

SimSettings::SimSettings(PCWSTR subPath)
    : SettingsKey(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Phone", subPath,
                  L"SYSTEM\\CurrentControlSet\\Control\\StateSeparation\\RedirectionMap\\Keys\\Phone", CreateIfMissing)
{
}

HRESULT SimSettings::Initialize()
{
    HRESULT hr;
    Text noText;
    if (FAILED(hr = IgnoreUssdExclusions.Initialize(
            L"IgnoreUssdExclusions", this, 1, SettingsPath, IsBooleanSetting)) ||
        FAILED(hr = UssdExclusionList.Initialize(L"UssdExclusionList", this, m_noTexts)) ||
        FAILED(hr = IgnoreCallerIdBlockingPrefix.Initialize(
            L"IgnoreCallerIdBlockingPrefix", this, 1, SettingsPath, IsBooleanSetting)) ||
        FAILED(hr = CallerIdBlockingPrefixList.Initialize(L"CallerIdBlockingPrefixList", this, m_noTexts)) ||
        FAILED(hr = IgnoreProhibitedDialingPrefix.Initialize(
            L"IgnoreProhibitedDialingPrefix", this, 1, SettingsPath, IsBooleanSetting)) ||
        FAILED(hr = ProhibitedDialingPrefixList.Initialize(L"ProhibitedDialingPrefixList", this, m_noTexts)) ||
        FAILED(hr = MOSimFallbackVoicemailNumber.Initialize(L"MOSimFallbackVoicemailNumber", this, noText)) ||
        FAILED(hr = SimOverrideVoicemailNumber.Initialize(L"SimOverrideVoicemailNumber", this, noText)) ||
        FAILED(hr = IgnoreMWINotifications.Initialize(
            L"IgnoreMWINotifications", this, 0, PhoneProviderPath, IsBooleanSetting)) ||
        FAILED(hr = RoamingNumberOverrides.Initialize(L"RoamingNumberOverrides", this)) ||
        FAILED(hr = DefaultEnableVideoCalling.Initialize(
            L"DefaultEnableVideoCalling", this, 0, SettingsPath, nullptr)) ||
        FAILED(hr = VideoCallingEnableSetOnce.Initialize(L"VideoCallingEnableSetOnce", this, 0, nullptr)) ||
        FAILED(hr = ShowVideoCallingSwitch.Initialize(
            L"ShowVideoCallingSwitch", this, 0, SettingsPath, IsBooleanSetting)) ||
        FAILED(hr = SupressVideoCallingChargesDialog.Initialize(
            L"SupressVideoCallingChargesDialog", this, 0, SettingsPath, IsBooleanSetting)) ||
        FAILED(hr = DefaultEnableVideoCapability.Initialize(
            L"DefaultEnableVideoCapability", this, 1, SettingsPath, nullptr)) ||
        FAILED(hr = ShowVideoCapabilitySwitch.Initialize(
            L"ShowVideoCapabilitySwitch", this, 0, SettingsPath, IsBooleanSetting)) ||
        FAILED(hr = VideoCapabilitySharingEnabled.Initialize(
            L"VideoCapabilitySharingEnabled", this, IsBooleanSetting)) ||
        FAILED(hr = VideoCapabilitySharingLastModified.Initialize(
            L"VideoCapabilitySharingLastModified", this, 0, SettingsPath, IsAnyNumber)) ||
        FAILED(hr = ThrottlePeriodVideoCapabilityInMs.Initialize(
            L"ThrottlePeriodVideoCapabilityInMs", this, 30000, SettingsPath, IsAnyNumber)) ||
        FAILED(hr = ShowCallerIdNetworkDefaultSetting.Initialize(
            L"ShowCallerIdNetworkDefaultSetting", this, 0, SettingsPath, IsBooleanSetting)) ||
        FAILED(hr = DefaultCallerIdSetting.Initialize(
            L"DefaultCallerIdSetting", this, 3, SettingsPath, IsCallerIdSetting)) ||
        FAILED(hr = AutoDismissUssdWaitingDialog.Initialize(
            L"AutoDismissUssdWaitingDialog", this, 1, SettingsPath, IsBooleanSetting)) ||
        FAILED(hr = AlertServerID.Initialize(L"AlertServerID", this)) ||
        FAILED(hr = AlertType.Initialize(L"AlertType", this)) ||
        FAILED(hr = AlertSource.Initialize(L"AlertSource", this)) ||
        FAILED(hr = AlertData.Initialize(L"AlertData", this)) ||
        FAILED(hr = AlertDataType.Initialize(L"AlertDataType", this, nullptr)) ||
        FAILED(hr = AllowVideoConferencing.Initialize(
            L"AllowVideoConferencing", this, 0, SettingsPath, IsBooleanSetting)) ||
        FAILED(hr = AllowMixedAudioVideoConferencing.Initialize(
            L"AllowMixedAudioVideoConferencing", this, 0, SettingsPath, IsBooleanSetting)) ||
        FAILED(hr = CachedVideoCallingEnabledSetting.Initialize(
            L"CachedVideoCallingEnabledSetting", this, 0, SettingsPath, IsCachedVideoSetting)) ||
        FAILED(hr = ResetCallForwardingSetting.Initialize(
            L"ResetCallForwardingSetting", this, 0, SettingsPath, IsBooleanSetting)) ||
        FAILED(hr = EVRCAudioQualityString.Initialize(L"EVRCAudioQualityString", this)) ||
        FAILED(hr = EVRCBAudioQualityString.Initialize(L"EVRCBAudioQualityString", this)) ||
        FAILED(hr = EVRCNWAudioQualityString.Initialize(L"EVRCNWAudioQualityString", this)) ||
        FAILED(hr = EVRCWBAudioQualityString.Initialize(L"EVRCWBAudioQualityString", this)) ||
        FAILED(hr = EVSFBAudioQualityString.Initialize(L"EVSFBAudioQualityString", this)) ||
        FAILED(hr = EVSNBAudioQualityString.Initialize(L"EVSNBAudioQualityString", this)) ||
        FAILED(hr = EVSSWBAudioQualityString.Initialize(L"EVSSWBAudioQualityString", this)) ||
        FAILED(hr = EVSWBAudioQualityString.Initialize(L"EVSWBAudioQualityString", this)) ||
        FAILED(hr = GSMEFRAudioQualityString.Initialize(L"GSMEFRAudioQualityString", this)) ||
        FAILED(hr = GSMFRAudioQualityString.Initialize(L"GSMFRAudioQualityString", this)) ||
        FAILED(hr = GSMHRAudioQualityString.Initialize(L"GSMHRAudioQualityString", this)) ||
        FAILED(hr = QCELP13KAudioQualityString.Initialize(L"QCELP13KAudioQualityString", this)) ||
        FAILED(hr = ExplicitCallTransferEnabled.Initialize(
            L"ExplicitCallTransferEnabled", this, 0, IsBooleanSetting)) ||
        FAILED(hr = WiFiCallingOperatorName.Initialize(L"WiFiCallingOperatorName", this, noText)) ||
        FAILED(hr = ShowWiFiCallingUpsellMsg.Initialize(L"ShowWiFiCallingUpsellMsg", this, 1, nullptr)) ||
        FAILED(hr = SuppressWiFiCallingUpsellMsg.Initialize(L"SuppressWiFiCallingUpsellMsg", this, 0, nullptr)) ||
        FAILED(hr = EnableSupplementaryServiceEraseToDeactivateOverride.Initialize(
            L"EnableSupplementaryServiceEraseToDeactivateOverride", this, 0, IsBooleanSetting)) ||
        FAILED(hr = MccOverrideForBusyTone.Initialize(L"MccOverrideForBusyTone", this, 1000, nullptr)) ||
        FAILED(hr = MccOverrideForCallWaitingTone.Initialize(L"MccOverrideForCallWaitingTone", this, 1000, nullptr)) ||
        FAILED(hr = MccOverrideForRingbackTone.Initialize(L"MccOverrideForRingbackTone", this, 1000, nullptr)))
    {
        return hr;
    }
    return S_OK;
}

HRESULT CreateSimSettings(PCWSTR sim, SimSettings **settings)
{
    Text path;
    if (!path.Assign(L"PerSIMSettings") || !path.Append(L"\\") || !path.Append(sim != nullptr ? sim : L""))
    {
        return E_OUTOFMEMORY;
    }

    std::unique_ptr<SimSettings> made(new (std::nothrow) SimSettings(path.Get()));
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = made->Start();
    if (FAILED(hr))
    {
        return hr;
    }
    *settings = made.release();
    return S_OK;
}

HRESULT GetTextSetting(TextSettingWithoutDefault &setting, Text *value)
{
    const SettingsKey *owner = setting.Owner();
    Expect(owner->Key() != nullptr);

    BOOL found = FALSE;
    HRESULT hr = TextReader::Read(setting, owner->Key(), value, &found);
    if (SUCCEEDED(hr) && !found && owner->FallbackKey() != nullptr)
    {
        hr = TextReader::Read(setting, owner->FallbackKey(), value, &found);
    }
    if (FAILED(hr))
    {
        return hr;
    }
    return found ? S_OK : HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
}

HRESULT GetNumberSetting(NumberSettingWithoutDefault &setting, DWORD *value)
{
    const SettingsKey *owner = setting.Owner();
    Expect(owner->Key() != nullptr);

    BOOL found = FALSE;
    HRESULT hr = NumberReader::Read(setting, owner->Key(), value, &found);
    if (SUCCEEDED(hr) && !found && owner->FallbackKey() != nullptr)
    {
        hr = NumberReader::Read(setting, owner->FallbackKey(), value, &found);
    }
    return hr;
}
