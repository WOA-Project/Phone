/*++

Module Name:

    SimSettings.h

Abstract:

    The settings of one SIM. The values are below Software\Microsoft\Phone\PerSIMSettings\<SIM> and,
    if they are missing there, in the key it redirects to.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include "PhoneSettings.h"

//
// Most values have a second key for all SIMs. The original makes that key when the value gets its name
// and holds it open, but nothing in the DLL reads or writes it.
//
class SettingSubKey
{
public:
    SettingSubKey() = default;
    ~SettingSubKey();
    SettingSubKey(const SettingSubKey&) = delete;
    SettingSubKey& operator=(const SettingSubKey&) = delete;

    HRESULT Create(const SettingsKey *owner, PCWSTR subPath);

private:
    HKEY m_key = nullptr;
};

class NumberSettingWithSubKey : public NumberSetting
{
public:
    HRESULT Initialize(PCWSTR name, SettingsKey *owner, DWORD defaultValue, PCWSTR subPath, NumberCheck check); // 180047d40, 180047f30

private:
    SettingSubKey m_subKey;
};

class TextSettingWithSubKey : public TextSetting
{
public:
    HRESULT Initialize(PCWSTR name, SettingsKey *owner, const Text &defaultValue);  // 180047b58

private:
    SettingSubKey m_subKey;
};

class TextListSettingWithSubKey : public TextListSetting
{
public:
    HRESULT Initialize(PCWSTR name, SettingsKey *owner, const TextList &defaultValues); // 180047970

private:
    SettingSubKey m_subKey;
};

class FactoryListSettingWithSubKey : public FactoryListSetting
{
public:
    HRESULT Initialize(PCWSTR name, SettingsKey *owner);                            // 1800476e8

private:
    SettingSubKey m_subKey;
};

class SimSettings : public SettingsKey
{
public:
    //
    // subPath has to live until Start() is done
    //
    explicit SimSettings(PCWSTR subPath);                                       // 18002fd50

    NumberSettingWithSubKey IgnoreUssdExclusions;                               // 0x098
    TextListSettingWithSubKey UssdExclusionList;                                // 0x0e0
    NumberSettingWithSubKey IgnoreCallerIdBlockingPrefix;                       // 0x180
    TextListSettingWithSubKey CallerIdBlockingPrefixList;                       // 0x1c8
    NumberSettingWithSubKey IgnoreProhibitedDialingPrefix;                      // 0x268
    TextListSettingWithSubKey ProhibitedDialingPrefixList;                      // 0x2b0
    TextSettingWithSubKey MOSimFallbackVoicemailNumber;                         // 0x350
    TextSettingWithSubKey SimOverrideVoicemailNumber;                           // 0x3d0
    NumberSettingWithSubKey IgnoreMWINotifications;                             // 0x450
    FactoryListSettingWithSubKey RoamingNumberOverrides;                        // 0x498
    NumberSettingWithSubKey DefaultEnableVideoCalling;                          // 0x518
    NumberSetting VideoCallingEnableSetOnce;                                    // 0x560
    NumberSettingWithSubKey ShowVideoCallingSwitch;                             // 0x5a0
    NumberSettingWithSubKey DefaultEnableVideoCapability;                       // 0x5e8
    NumberSettingWithSubKey ShowVideoCapabilitySwitch;                          // 0x630
    NumberSettingWithoutDefault VideoCapabilitySharingEnabled;                  // 0x678
    NumberSettingWithSubKey VideoCapabilitySharingLastModified;                 // 0x6b0
    NumberSettingWithSubKey ThrottlePeriodVideoCapabilityInMs;                  // 0x6f8
    NumberSettingWithSubKey SupressVideoCallingChargesDialog;                   // 0x740
    NumberSettingWithSubKey ShowCallerIdNetworkDefaultSetting;                  // 0x788
    NumberSettingWithSubKey DefaultCallerIdSetting;                             // 0x7d0
    NumberSettingWithSubKey AutoDismissUssdWaitingDialog;                       // 0x818
    NumberSettingWithSubKey ResetCallForwardingSetting;                         // 0x860
    TextSettingWithoutDefault AlertServerID;                                    // 0x8a8
    TextSettingWithoutDefault AlertType;                                        // 0x900
    TextSettingWithoutDefault AlertSource;                                      // 0x958
    TextSettingWithoutDefault AlertData;                                        // 0x9b0
    NumberSettingWithoutDefault AlertDataType;                                  // 0xa08
    NumberSettingWithSubKey AllowVideoConferencing;                             // 0xa40
    NumberSettingWithSubKey AllowMixedAudioVideoConferencing;                   // 0xa88
    NumberSettingWithSubKey CachedVideoCallingEnabledSetting;                   // 0xad0
    TextSettingWithSubKey WiFiCallingOperatorName;                              // 0xb18
    NumberSetting ShowWiFiCallingUpsellMsg;                                     // 0xb98
    NumberSetting SuppressWiFiCallingUpsellMsg;                                 // 0xbd8
    TextSettingWithoutDefault EVRCAudioQualityString;                           // 0xc18
    TextSettingWithoutDefault EVRCBAudioQualityString;                          // 0xc70
    TextSettingWithoutDefault EVRCNWAudioQualityString;                         // 0xcc8
    TextSettingWithoutDefault EVRCWBAudioQualityString;                         // 0xd20
    TextSettingWithoutDefault EVSFBAudioQualityString;                          // 0xd78
    TextSettingWithoutDefault EVSNBAudioQualityString;                          // 0xdd0
    TextSettingWithoutDefault EVSSWBAudioQualityString;                         // 0xe28
    TextSettingWithoutDefault EVSWBAudioQualityString;                          // 0xe80
    TextSettingWithoutDefault GSMEFRAudioQualityString;                         // 0xed8
    TextSettingWithoutDefault GSMFRAudioQualityString;                          // 0xf30
    TextSettingWithoutDefault GSMHRAudioQualityString;                          // 0xf88
    TextSettingWithoutDefault QCELP13KAudioQualityString;                       // 0xfe0
    NumberSetting ExplicitCallTransferEnabled;                                  // 0x1038
    NumberSetting EnableSupplementaryServiceEraseToDeactivateOverride;          // 0x1078
    NumberSetting MccOverrideForBusyTone;                                       // 0x10b8
    NumberSetting MccOverrideForCallWaitingTone;                                // 0x10f8
    NumberSetting MccOverrideForRingbackTone;                                   // 0x1138

protected:
    HRESULT Initialize() override;                                              // 180030650

private:
    TextList m_noTexts;                                                         // 0x1178
};

//
// Makes and starts the settings of a SIM. The caller deletes them. 18002fb48
//
HRESULT CreateSimSettings(PCWSTR sim, SimSettings **settings);

//
// Reads a text that has no default. ERROR_FILE_NOT_FOUND if neither key has it. 180048120
//
HRESULT GetTextSetting(TextSettingWithoutDefault &setting, Text *value);

//
// The same for a number. value stays as it is if neither key has it, and that is no error.
//
HRESULT GetNumberSetting(NumberSettingWithoutDefault &setting, DWORD *value);
