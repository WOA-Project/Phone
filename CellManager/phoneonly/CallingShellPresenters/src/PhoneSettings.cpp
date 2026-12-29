/*++

Module Name:

    PhoneSettings.cpp

Abstract:

    The registry values the presenters read

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <stdlib.h>
#include "EventSinks.h"
#include "PhoneSettings.h"
#include "Platform.h"

namespace
{
const WCHAR PhonePath[] = L"Software\\Microsoft\\Phone";
const WCHAR PhoneRedirection[] =
    L"SYSTEM\\CurrentControlSet\\Control\\StateSeparation\\RedirectionMap\\Keys\\Phone";

const REGSAM ReadAccess = KEY_QUERY_VALUE | KEY_NOTIFY;
const REGSAM ReadWriteAccess = KEY_QUERY_VALUE | KEY_SET_VALUE | KEY_NOTIFY;
const DWORD WatchFilter = REG_NOTIFY_CHANGE_LAST_SET | REG_NOTIFY_THREAD_AGNOSTIC;

bool IsPredefinedKey(HKEY key)
{
    return key == HKEY_CLASSES_ROOT || key == HKEY_CURRENT_USER || key == HKEY_LOCAL_MACHINE || key == HKEY_USERS;
}

HRESULT GetLastErrorResult()
{
    return HRESULT_FROM_WIN32(GetLastError());
}
}

bool IsBooleanSetting(const DWORD *value)
{
    return *value <= 1;
}

bool IsThreeWaySetting(const DWORD *value)
{
    return *value < 3;
}

SettingsKey::SettingsKey(HKEY root, PCWSTR path, PCWSTR subPath, PCWSTR redirection, OpenMode mode)
    : m_changed(nullptr), m_key(nullptr), m_fallbackKey(nullptr), m_wait(nullptr), m_root(root), m_stamp(0),
      m_path(path), m_subPath(subPath), m_redirection(redirection), m_mode(mode)
{
}

SettingsKey::~SettingsKey()
{
    //
    // Waits for a notification that is under way
    //
    if (m_wait != nullptr)
    {
        UnregisterWaitEx(m_wait, INVALID_HANDLE_VALUE);
    }
    if (m_changed != nullptr)
    {
        CloseHandle(m_changed);
    }
    if (m_key != nullptr)
    {
        RegCloseKey(m_key);
    }
    if (m_fallbackKey != nullptr)
    {
        RegCloseKey(m_fallbackKey);
    }
}

HRESULT SettingsKey::Start()
{
    Expect(IsPredefinedKey(m_root));

    HRESULT hr = OpenKeys();
    if (FAILED(hr))
    {
        return hr;
    }

    m_changed = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (m_changed == nullptr)
    {
        return GetLastErrorResult();
    }

    if (IsPredefinedKey(m_key))
    {
        return E_UNEXPECTED;
    }
    hr = HRESULT_FROM_WIN32(RegNotifyChangeKeyValue(m_key, TRUE, WatchFilter, m_changed, TRUE));
    if (FAILED(hr))
    {
        return hr;
    }
    if (!RegisterWaitForSingleObject(&m_wait, m_changed, OnChanged, this, INFINITE, WT_EXECUTEDEFAULT))
    {
        return GetLastErrorResult();
    }

    hr = Initialize();
    return FAILED(hr) ? hr : S_OK;
}

HRESULT SettingsKey::OpenKeys()
{
    Text path;
    Text fallbackPath;
    HRESULT hr;
    LSTATUS status;

    switch (m_mode)
    {
    case CreateIfMissing:
        hr = BuildPaths(&path, &fallbackPath);
        if (FAILED(hr))
        {
            return hr;
        }
        status = CreatePhoneKey(m_root, path.Get(), REG_OPTION_NON_VOLATILE, ReadWriteAccess, &m_key, nullptr);
        if (status == ERROR_CHILD_MUST_BE_VOLATILE)
        {
            status = CreatePhoneKey(m_root, path.Get(), REG_OPTION_VOLATILE, ReadWriteAccess, &m_key, nullptr);
        }
        if (status != ERROR_SUCCESS)
        {
            return HRESULT_FROM_WIN32(status);
        }
        if (!fallbackPath.IsEmpty())
        {
            OpenPhoneKey(m_root, fallbackPath.Get(), ReadAccess, &m_fallbackKey);
        }
        return S_OK;

    case OpenReadWrite:
        hr = BuildPaths(&path, &fallbackPath);
        if (FAILED(hr))
        {
            return hr;
        }
        status = OpenPhoneKey(m_root, path.Get(), ReadWriteAccess, &m_key);
        if (status != ERROR_SUCCESS)
        {
            return HRESULT_FROM_WIN32(status);
        }
        if (!fallbackPath.IsEmpty())
        {
            OpenPhoneKey(m_root, fallbackPath.Get(), ReadAccess, &m_fallbackKey);
        }
        return S_OK;

    case OpenReadOnly:
    {
        hr = BuildPaths(&path, &fallbackPath);
        if (FAILED(hr))
        {
            return hr;
        }
        status = OpenPhoneKey(m_root, path.Get(), ReadAccess, &m_key);
        LSTATUS fallbackStatus = ERROR_FILE_NOT_FOUND;
        if (!fallbackPath.IsEmpty())
        {
            fallbackStatus = OpenPhoneKey(m_root, fallbackPath.Get(), ReadAccess, &m_fallbackKey);
        }
        if (status == ERROR_SUCCESS)
        {
            return S_OK;
        }
        if (fallbackStatus == ERROR_SUCCESS)
        {
            m_key = m_fallbackKey;
            m_fallbackKey = nullptr;
            return S_OK;
        }
        return HRESULT_FROM_WIN32(status);
    }

    default:
        Expect(false);
        return S_OK;
    }
}

//
// With state separation the values are in another key, and the usual one is only asked for what is
// missing there
//
HRESULT SettingsKey::BuildPaths(Text *path, Text *fallbackPath) const
{
    path->Clear();
    HRESULT hr = JoinPath(m_path, m_subPath, fallbackPath);
    if (FAILED(hr))
    {
        return hr;
    }

    WCHAR target[MAX_PATH];
    DWORD size = sizeof(target);
    if (m_redirection != nullptr && m_redirection[0] != L'\0' &&
        RegGetValueW(m_root, m_redirection, L"TargetPath", RRF_RT_REG_SZ, nullptr, target, &size) == ERROR_SUCCESS)
    {
        return JoinPath(target, m_subPath, path);
    }

    path->Swap(*fallbackPath);
    return S_OK;
}

HRESULT SettingsKey::JoinPath(PCWSTR path, PCWSTR subPath, Text *joined)
{
    if (path[0] != L'\0')
    {
        if (!joined->Assign(path))
        {
            return E_OUTOFMEMORY;
        }
        if (subPath[0] != L'\0' && subPath[0] != L'\\' && !joined->Append(L"\\"))
        {
            return E_OUTOFMEMORY;
        }
    }
    else
    {
        joined->Clear();
        if (subPath[0] == L'\\')
        {
            subPath++;
        }
    }
    return joined->Append(subPath) ? S_OK : E_OUTOFMEMORY;
}

//
// The original also sets the events of a list of listeners here. Nothing in the DLL adds one.
//
void CALLBACK SettingsKey::OnChanged(void *context, BOOLEAN)
{
    SettingsKey *settings = static_cast<SettingsKey *>(context);
    settings->MarkChanged();
    RegNotifyChangeKeyValue(settings->m_key, TRUE, WatchFilter, settings->m_changed, TRUE);
}

HRESULT Setting::Initialize(PCWSTR name, SettingsKey *owner)
{
    if (!m_name.Assign(name))
    {
        return E_OUTOFMEMORY;
    }
    m_owner = owner;
    return S_OK;
}

HRESULT NumberSettingWithoutDefault::Initialize(PCWSTR name, SettingsKey *owner, NumberCheck check)
{
    HRESULT hr = Setting::Initialize(name, owner);
    if (FAILED(hr))
    {
        return hr;
    }
    m_check = check;
    return S_OK;
}

HRESULT NumberSettingWithoutDefault::ReadFrom(HKEY key, DWORD *value, BOOL *found)
{
    *found = FALSE;
    Expect(m_owner->Key() != nullptr);
    if (m_stamp == m_owner->Stamp())
    {
        *value = m_value;
        *found = TRUE;
        return S_OK;
    }

    //
    // The stamp from before, so a change meanwhile is not missed
    //
    LONG stamp = m_owner->Stamp();
    DWORD data = 0;
    DWORD size = sizeof(data);
    LSTATUS status = RegQueryValueExW(key, m_name.Get(), nullptr, nullptr, reinterpret_cast<BYTE *>(&data), &size);
    if (status != ERROR_SUCCESS)
    {
        //
        // As in the original any error counts as "not there"
        //
        return S_OK;
    }
    *found = TRUE;

    if (m_check != nullptr && !m_check(&data))
    {
        return HRESULT_FROM_WIN32(ERROR_BAD_CONFIGURATION);
    }
    m_value = data;
    m_stamp = stamp;
    *value = data;
    return S_OK;
}

HRESULT NumberSetting::Initialize(PCWSTR name, SettingsKey *owner, DWORD defaultValue, NumberCheck check)
{
    HRESULT hr = NumberSettingWithoutDefault::Initialize(name, owner, check);
    if (FAILED(hr))
    {
        return hr;
    }
    m_default = defaultValue;
    return S_OK;
}

HRESULT NumberSetting::Get(DWORD *value)
{
    Expect(m_owner->Key() != nullptr);

    BOOL found = FALSE;
    HRESULT hr = ReadFrom(m_owner->Key(), value, &found);
    if (FAILED(hr) || found)
    {
        return hr;
    }
    if (m_owner->FallbackKey() != nullptr)
    {
        hr = ReadFrom(m_owner->FallbackKey(), value, &found);
        if (FAILED(hr) || found)
        {
            return hr;
        }
    }
    *value = m_default;
    return S_OK;
}

HRESULT NumberSetting::Set(DWORD value)
{
    if (m_check != nullptr && !m_check(&value))
    {
        return HRESULT_FROM_WIN32(ERROR_BAD_CONFIGURATION);
    }
    Expect(m_owner->Key() != nullptr);
    LSTATUS status = RegSetValueExW(m_owner->Key(), m_name.Get(), 0, REG_DWORD,
                                    reinterpret_cast<const BYTE *>(&value), sizeof(value));
    if (status != ERROR_SUCCESS)
    {
        return HRESULT_FROM_WIN32(status);
    }
    m_owner->MarkChanged();
    return S_OK;
}

HRESULT TextSettingWithoutDefault::ReadFrom(HKEY key, Text *value, BOOL *found)
{
    *found = FALSE;
    Expect(m_owner->Key() != nullptr);
    if (m_stamp == m_owner->Stamp())
    {
        if (!value->Assign(m_value))
        {
            return E_OUTOFMEMORY;
        }
        *found = TRUE;
        return S_OK;
    }

    LONG stamp = m_owner->Stamp();
    DWORD type = MAXDWORD;
    DWORD size = 0;
    LSTATUS status = RegQueryValueExW(key, m_name.Get(), nullptr, &type, nullptr, &size);
    if (status != ERROR_SUCCESS)
    {
        //
        // As in the original any error counts as "not there", also below
        //
        return S_OK;
    }

    //
    // RegGetValueW refuses any other type, so it counts as "not there" too
    //
    Expect(type == REG_SZ);

    PWSTR buffer = static_cast<PWSTR>(malloc(size / sizeof(WCHAR) * sizeof(WCHAR)));
    if (buffer == nullptr)
    {
        return S_OK;
    }
    Text data;
    status = RegGetValueW(key, nullptr, m_name.Get(), RRF_RT_REG_SZ, nullptr, buffer, &size);
    *found = status == ERROR_SUCCESS && data.Assign(buffer);
    free(buffer);
    if (!*found)
    {
        return S_OK;
    }

    if (!m_value.Assign(data))
    {
        return E_OUTOFMEMORY;
    }
    m_stamp = stamp;
    return value->Assign(data) ? S_OK : E_OUTOFMEMORY;
}

HRESULT TextSetting::Initialize(PCWSTR name, SettingsKey *owner, const Text &defaultValue)
{
    HRESULT hr = Setting::Initialize(name, owner);
    if (FAILED(hr))
    {
        return hr;
    }
    return m_default.Assign(defaultValue) ? S_OK : E_OUTOFMEMORY;
}

HRESULT TextSetting::Get(Text *value)
{
    Expect(m_owner->Key() != nullptr);

    BOOL found = FALSE;
    HRESULT hr = ReadFrom(m_owner->Key(), value, &found);
    if (FAILED(hr) || found)
    {
        return hr;
    }
    if (m_owner->FallbackKey() != nullptr)
    {
        hr = ReadFrom(m_owner->FallbackKey(), value, &found);
        if (FAILED(hr) || found)
        {
            return hr;
        }
    }
    return value->Assign(m_default) ? S_OK : E_OUTOFMEMORY;
}

HRESULT TextListSetting::Initialize(PCWSTR name, SettingsKey *owner, const TextList &defaultValues)
{
    HRESULT hr = Setting::Initialize(name, owner);
    if (FAILED(hr))
    {
        return hr;
    }
    m_default.Clear();
    return m_default.Assign(defaultValues) ? S_OK : E_OUTOFMEMORY;
}

PhoneSettings::PhoneSettings()
    : SettingsKey(HKEY_LOCAL_MACHINE, PhonePath, L"\\Settings", PhoneRedirection, OpenReadOnly)
{
}

HRESULT PhoneSettings::Initialize()
{
    HRESULT hr;
    Text noText;
    if (FAILED(hr = AssistedDialSetting.Initialize(L"AssistedDialSetting", this, IsBooleanSetting)) ||
        FAILED(hr = AutomaticCallAudioRoutingBasedOnProximitySensor.Initialize(
            L"AutomaticCallAudioRoutingBasedOnProximitySensor", this, 0, IsBooleanSetting)) ||
        FAILED(hr = DefaultCallAudioRoutingBehavior.Initialize(
            L"DefaultCallAudioRoutingBehavior", this, 0, IsThreeWaySetting)) ||
        FAILED(hr = IncomingInternationalAssist.Initialize(
            L"IncomingInternationalAssist", this, 0, IsBooleanSetting)) ||
        FAILED(hr = ContinuousDTMFEnabled.Initialize(L"ContinuousDTMFEnabled", this, IsBooleanSetting)) ||
        FAILED(hr = HideCallForwarding.Initialize(L"HideCallForwarding", this, 0, IsBooleanSetting)) ||
        FAILED(hr = PhoneLineFactories.Initialize(L"PhoneLineFactories", this)) ||
        FAILED(hr = ShowAssistedDialing.Initialize(L"ShowAssistedDialing", this, 1, IsBooleanSetting)) ||
        FAILED(hr = ShowLongTones.Initialize(L"ShowLongTones", this, 0, IsBooleanSetting)) ||
        FAILED(hr = PartnerAppProvisioningFilePath.Initialize(L"PartnerAppProvisioningFilePath", this)) ||
        FAILED(hr = PartnerAppTaskUri.Initialize(L"PartnerAppTaskUri", this)) ||
        FAILED(hr = PartnerImmediateDialStrings.Initialize(L"PartnerImmediateDialStrings", this)) ||
        FAILED(hr = PartnerNonImmediateDialStrings.Initialize(L"PartnerNonImmediateDialStrings", this)) ||
        FAILED(hr = HomeNetworkSpecificDialStrings.Initialize(L"HomeNetworkSpecificDialStrings", this)) ||
        FAILED(hr = NoLogNumberList.Initialize(L"NoLogNumberList", this, m_noNumbers)) ||
        FAILED(hr = PersoUnlockCode.Initialize(L"PersoUnlockCode", this)) ||
        FAILED(hr = AllowHomeNetworkSpecificDialStringsWhileRoaming.Initialize(
            L"AllowHomeNetworkSpecificDialStringsWhileRoaming", this, IsBooleanSetting)) ||
        FAILED(hr = TextReplyPresetMessages.Initialize(L"TextReplyPresetMessages", this)) ||
        FAILED(hr = TextReplySetting.Initialize(L"TextReplySetting", this, 1, IsBooleanSetting)) ||
        FAILED(hr = RefreshConditionalCallForwarding.Initialize(
            L"RefreshConditionalCallForwarding", this, 0, IsBooleanSetting)) ||
        FAILED(hr = PreferredCallUpgradeLineId.Initialize(L"PreferredCallUpgradeLineId", this, noText)) ||
        FAILED(hr = PreferredVoipOutgoingLineId.Initialize(L"PreferredVoipOutgoingLineId", this, noText)) ||
        FAILED(hr = ObfuscateFeaturesAboveLock.Initialize(L"ObfuscateFeaturesAboveLock", this, 0, IsBooleanSetting)) ||
        FAILED(hr = VoLTEAudioQualityString.Initialize(L"VoLTEAudioQualityString", this)) ||
        FAILED(hr = ConferenceCallMaximumPartyCount.Initialize(L"ConferenceCallMaximumPartyCount", this, 0, nullptr)) ||
        FAILED(hr = VideoCallingLabel.Initialize(L"VideoCallingLabel", this)) ||
        FAILED(hr = VideoCallingDescription.Initialize(L"VideoCallingDescription", this)) ||
        FAILED(hr = VideoCallingChargesTitle.Initialize(L"VideoCallingChargesTitle", this)) ||
        FAILED(hr = VideoCallingChargesMessage.Initialize(L"VideoCallingChargesMessage", this)) ||
        FAILED(hr = VideoCallingDismissButtonsTimerMilliseconds.Initialize(
            L"VideoCallingDismissButtonsTimerMilliseconds", this, 5000, nullptr)) ||
        FAILED(hr = VideoCapabilityLabel.Initialize(L"VideoCapabilityLabel", this, noText)) ||
        FAILED(hr = VideoCapabilityDescription.Initialize(L"VideoCapabilityDescription", this, noText)) ||
        FAILED(hr = AdjustCDMACallTime.Initialize(L"AdjustCDMACallTime", this, 0, IsBooleanSetting)) ||
        FAILED(hr = LowVideoQualityTimeout.Initialize(L"LowVideoQualityTimeout", this, 0, nullptr)) ||
        FAILED(hr = DisplayNumberAsDialed.Initialize(L"DisplayNumberAsDialed", this, 0, IsBooleanSetting)) ||
        FAILED(hr = UseVoiceDomainForEmergencyCallBranding.Initialize(
            L"UseVoiceDomainForEmergencyCallBranding", this, 0, IsBooleanSetting)) ||
        FAILED(hr = RecordingFeatureDisabled.Initialize(L"RecordingFeatureDisabled", this, 0, IsBooleanSetting)) ||
        FAILED(hr = RecordingOff.Initialize(L"RecordingOff", this, 0, IsBooleanSetting)) ||
        FAILED(hr = PreferredRecordingApplication.Initialize(L"PreferredRecordingApplication", this, noText)) ||
        FAILED(hr = EnableIR94Feature.Initialize(L"EnableIR94Feature", this, 0, IsBooleanSetting)) ||
        FAILED(hr = IncomingCallAnnounceEnabled.Initialize(
            L"IncomingCallAnnounceEnabled", this, 0, IsBooleanSetting)) ||
        FAILED(hr = RTTCallFeature.Initialize(L"RTTCallFeature", this, 0, IsThreeWaySetting)))
    {
        return hr;
    }
    return S_OK;
}

ShellSettings::ShellSettings()
    : SettingsKey(HKEY_CURRENT_USER, L"", L"Software\\Microsoft\\Phone\\ShellUI", nullptr, CreateIfMissing)
{
}

HRESULT ShellSettings::Initialize()
{
    HRESULT hr;
    if (FAILED(hr = RingSwitch.Initialize(L"RingSwitch", this, 1, IsBooleanSetting)) ||
        FAILED(hr = TurnOnScreen.Initialize(L"TurnOnScreen", this, 1, IsBooleanSetting)) ||
        FAILED(hr = RingWait.Initialize(L"RingWait", this, 500, nullptr)) ||
        FAILED(hr = RingDelay.Initialize(L"RingDelay", this, 200, nullptr)) ||
        FAILED(hr = EnableSoftwareProximitySensorMitigation.Initialize(
            L"EnableSoftwareProximitySensorMitigation", this, 0, IsBooleanSetting)) ||
        FAILED(hr = DisableVoicemailPhoneNumberDisplay.Initialize(
            L"DisableVoicemailPhoneNumberDisplay", this, 0, IsBooleanSetting)) ||
        FAILED(hr = DisplayNoDataMessageDuringCall.Initialize(
            L"DisplayNoDataMessageDuringCall", this, 0, IsBooleanSetting)) ||
        FAILED(hr = DisableVideoUpgradeStoreNavigation.Initialize(
            L"DisableVideoUpgradeStoreNavigation", this, 0, IsBooleanSetting)) ||
        FAILED(hr = VideoTransitionTimeout.Initialize(L"VideoTransitionTimeout", this, 0, nullptr)) ||
        FAILED(hr = DisableCallRecordingWarning.Initialize(
            L"DisableCallRecordingWarning", this, 0, IsBooleanSetting)) ||
        FAILED(hr = EnableAnswerVibrate.Initialize(L"EnableAnswerVibrate", this, 0, IsBooleanSetting)))
    {
        return hr;
    }
    return S_OK;
}

TestSettings::TestSettings()
    : SettingsKey(HKEY_LOCAL_MACHINE, PhonePath, L"\\Test", PhoneRedirection, CreateIfMissing)
{
}

HRESULT TestSettings::Initialize()
{
    HRESULT hr;
    Text noText;
    Text registrar;
    if (!registrar.Assign(L"Microsoft.Bluetooth.Profiles.Hfp.Internal.HfpHandsFreeDeviceRegistrar"))
    {
        return E_OUTOFMEMORY;
    }
    if (FAILED(hr = DisableProximitySensor.Initialize(L"DisableProximitySensor", this, 0, IsBooleanSetting)) ||
        FAILED(hr = LastPlayedVoiceText.Initialize(L"LastPlayedVoiceText", this, noText)) ||
        FAILED(hr = VVMHomeMcc.Initialize(L"VVMHomeMcc", this, 0, nullptr)) ||
        FAILED(hr = VVMHomeMnc.Initialize(L"VVMHomeMnc", this, 0, nullptr)) ||
        FAILED(hr = DisableEmergencyCalls.Initialize(L"DisableEmergencyCalls", this, 0, IsBooleanSetting)) ||
        FAILED(hr = ForceCdmaHeuristicsOn.Initialize(L"ForceCdmaHeuristicsOn", this, 0, IsBooleanSetting)) ||
        FAILED(hr = AssistedDialingHomeLcid.Initialize(L"AssistedDialingHomeLcid", this, 0, nullptr)) ||
        FAILED(hr = AssistedDialingUserGeoId.Initialize(L"AssistedDialingUserGeoId", this, 0, nullptr)) ||
        FAILED(hr = SuppressInvalidSimDialog.Initialize(L"SuppressInvalidSimDialog", this, 0, IsBooleanSetting)) ||
        FAILED(hr = HfpHandsFreeDeviceRegistrarClassName.Initialize(
            L"HfpHandsFreeDeviceRegistrarClassName", this, registrar)))
    {
        return hr;
    }
    return S_OK;
}
