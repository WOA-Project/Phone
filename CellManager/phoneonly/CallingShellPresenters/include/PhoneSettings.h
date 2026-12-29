/*++

Module Name:

    PhoneSettings.h

Abstract:

    The registry values the presenters read. An object stands for one key and watches it: values are
    read once and again after the key changed.

        PhoneSettings   HKLM Software\Microsoft\Phone\Settings            (18000c4b0, 3608 bytes)
        ShellSettings   HKCU Software\Microsoft\Phone\ShellUI             (180019b78, 856 bytes)
        TestSettings    HKLM Software\Microsoft\Phone\Test                (180020da8, 976 bytes)

    The settings of one SIM are a fourth class with the same base; they belong to the call progress
    presenter. Use: new, Start(), then Get() of a value.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include "Text.h"

class SettingsKey
{
public:
    enum OpenMode
    {
        CreateIfMissing = 0,        // read and write, the key is made if it is not there
        OpenReadWrite = 1,
        OpenReadOnly = 2,
    };

    virtual ~SettingsKey();         // 0

    //
    // Opens the key, starts to watch it, then Initialize(). 18000b5f8
    //
    HRESULT Start();

    //
    // The key and the key it redirects to; the second one may be missing
    //
    HKEY Key() const { return m_key; }
    HKEY FallbackKey() const { return m_fallbackKey; }
    HKEY Root() const { return m_root; }
    PCWSTR Path() const { return m_path; }

    //
    // Grows with every change of the key
    //
    LONG Stamp() const { return m_stamp; }
    void MarkChanged() { InterlockedIncrement(&m_stamp); }

    //
    // path + "\" + subPath. 18000bd70
    //
    static HRESULT JoinPath(PCWSTR path, PCWSTR subPath, Text *joined);

protected:
    //
    // The texts are not copied. redirection may be null: a value TargetPath in that key of root says
    // which path stands in for path.
    //
    SettingsKey(HKEY root, PCWSTR path, PCWSTR subPath, PCWSTR redirection, OpenMode mode);

    //
    // Gives the values their names. 1
    //
    virtual HRESULT Initialize() = 0;

private:
    HRESULT OpenKeys();
    HRESULT BuildPaths(Text *path, Text *fallbackPath) const;
    static void CALLBACK OnChanged(void *context, BOOLEAN timedOut);

    HANDLE m_changed;               // 0x48
    HKEY m_key;                     // 0x50
    HKEY m_fallbackKey;             // 0x58
    HANDLE m_wait;                  // 0x60
    HKEY m_root;                    // 0x68
    volatile LONG m_stamp;          // 0x70
    PCWSTR m_path;                  // 0x78
    PCWSTR m_subPath;               // 0x80
    PCWSTR m_redirection;           // 0x88
    OpenMode m_mode;                // 0x90
};

//
// The checks of numbers. A value that fails gives ERROR_BAD_CONFIGURATION.
//
typedef bool (*NumberCheck)(const DWORD *value);
bool IsBooleanSetting(const DWORD *value);          // 18000c490: 0 or 1
bool IsThreeWaySetting(const DWORD *value);         // 18000c4a0: 0, 1 or 2

//
// What the values have in common: the name and the key they are in
//
class Setting
{
public:
    PCWSTR Name() const { return m_name.Get(); }
    SettingsKey *Owner() const { return m_owner; }
    HRESULT Initialize(PCWSTR name, SettingsKey *owner);            // 180013668

protected:
    Text m_name;
    SettingsKey *m_owner = nullptr;
    LONG m_stamp = -1;              // of the key when the value was read
};

//
// A number without a default. The original never reads one of these.
//
class NumberSettingWithoutDefault : public Setting
{
public:
    HRESULT Initialize(PCWSTR name, SettingsKey *owner, NumberCheck check);

protected:
    //
    // found is false if the key does not have the value. 180013918, 18001d190
    //
    HRESULT ReadFrom(HKEY key, DWORD *value, BOOL *found);

    NumberCheck m_check = nullptr;
    DWORD m_value = 0;
};

class NumberSetting : public NumberSettingWithoutDefault
{
public:
    HRESULT Initialize(PCWSTR name, SettingsKey *owner, DWORD defaultValue, NumberCheck check); // 1800134d0

    //
    // The key, then the key it redirects to, then the default. 1800135a0, 18001d0c8
    //
    HRESULT Get(DWORD *value);

    //
    // Writes the value (inline in 180046250)
    //
    HRESULT Set(DWORD value);

private:
    DWORD m_default = 0;
};

class TextSettingWithoutDefault : public Setting
{
protected:
    HRESULT ReadFrom(HKEY key, Text *value, BOOL *found);           // 180048490, 180048710

    Text m_value;
};

class TextSetting : public TextSettingWithoutDefault
{
public:
    HRESULT Initialize(PCWSTR name, SettingsKey *owner, const Text &defaultValue); // 180013430
    HRESULT Get(Text *value);

private:
    Text m_default;
};

//
// A list of texts. Named, never read here.
//
class TextListSettingWithoutDefault : public Setting
{
protected:
    TextList m_values;
};

class TextListSetting : public TextListSettingWithoutDefault
{
public:
    HRESULT Initialize(PCWSTR name, SettingsKey *owner, const TextList &defaultValues); // 180013318

private:
    TextList m_default;
};

//
// A list of objects made from class ids. Named, never read.
//
class FactoryListSetting : public Setting
{
};

class PhoneSettings : public SettingsKey
{
public:
    PhoneSettings();                                                            // 18000c4b0

    NumberSettingWithoutDefault AssistedDialSetting;                            // 0x098
    NumberSetting IncomingInternationalAssist;                                  // 0x0d0
    NumberSettingWithoutDefault ContinuousDTMFEnabled;                          // 0x110
    FactoryListSetting PhoneLineFactories;                                      // 0x148
    NumberSetting ShowAssistedDialing;                                          // 0x1a0
    TextListSetting NoLogNumberList;                                            // 0x1e0
    NumberSetting AutomaticCallAudioRoutingBasedOnProximitySensor;              // 0x278
    NumberSetting DefaultCallAudioRoutingBehavior;                              // 0x2b8
    NumberSetting HideCallForwarding;                                           // 0x2f8
    NumberSetting ShowLongTones;                                                // 0x338
    TextSettingWithoutDefault PartnerAppProvisioningFilePath;                   // 0x378
    TextSettingWithoutDefault PartnerAppTaskUri;                                // 0x3d0
    TextListSettingWithoutDefault PartnerImmediateDialStrings;                  // 0x428
    TextListSettingWithoutDefault PartnerNonImmediateDialStrings;               // 0x490
    TextListSettingWithoutDefault HomeNetworkSpecificDialStrings;               // 0x4f8
    TextSettingWithoutDefault PersoUnlockCode;                                  // 0x560
    NumberSettingWithoutDefault AllowHomeNetworkSpecificDialStringsWhileRoaming; // 0x5b8
    TextListSettingWithoutDefault TextReplyPresetMessages;                      // 0x5f0
    NumberSetting TextReplySetting;                                             // 0x658
    NumberSetting RefreshConditionalCallForwarding;                             // 0x698
    TextSetting PreferredCallUpgradeLineId;                                     // 0x6d8
    TextSetting PreferredVoipOutgoingLineId;                                    // 0x750
    NumberSetting ObfuscateFeaturesAboveLock;                                   // 0x7c8
    TextSettingWithoutDefault VoLTEAudioQualityString;                          // 0x808
    NumberSetting ConferenceCallMaximumPartyCount;                              // 0x860
    TextSettingWithoutDefault VideoCallingLabel;                                // 0x8a0
    TextSettingWithoutDefault VideoCallingDescription;                          // 0x8f8
    TextSetting VideoCapabilityLabel;                                           // 0x950
    TextSetting VideoCapabilityDescription;                                     // 0x9c8
    TextSettingWithoutDefault VideoCallingChargesTitle;                         // 0xa40
    TextSettingWithoutDefault VideoCallingChargesMessage;                       // 0xa98
    NumberSetting VideoCallingDismissButtonsTimerMilliseconds;                  // 0xaf0
    NumberSetting AdjustCDMACallTime;                                           // 0xb30
    NumberSetting LowVideoQualityTimeout;                                       // 0xb70
    NumberSetting DisplayNumberAsDialed;                                        // 0xbb0
    NumberSetting UseVoiceDomainForEmergencyCallBranding;                       // 0xbf0
    NumberSetting RecordingFeatureDisabled;                                     // 0xc30
    NumberSetting RecordingOff;                                                 // 0xc70
    TextSetting PreferredRecordingApplication;                                  // 0xcb0
    NumberSetting EnableIR94Feature;                                            // 0xd28
    NumberSetting IncomingCallAnnounceEnabled;                                  // 0xd68
    NumberSetting RTTCallFeature;                                               // 0xda8

protected:
    HRESULT Initialize() override;                                              // 18000cbf0

private:
    TextList m_noNumbers;                                                       // 0xde8
};

class ShellSettings : public SettingsKey
{
public:
    ShellSettings();                                                            // 180019b78

    NumberSetting RingSwitch;                                                   // 0x098
    NumberSetting TurnOnScreen;                                                 // 0x0d8
    NumberSetting RingWait;                                                     // 0x118
    NumberSetting RingDelay;                                                    // 0x158
    NumberSetting EnableSoftwareProximitySensorMitigation;                      // 0x198
    NumberSetting DisableVoicemailPhoneNumberDisplay;                           // 0x1d8
    NumberSetting DisplayNoDataMessageDuringCall;                               // 0x218
    NumberSetting DisableVideoUpgradeStoreNavigation;                           // 0x258
    NumberSetting VideoTransitionTimeout;                                       // 0x298
    NumberSetting DisableCallRecordingWarning;                                  // 0x2d8
    NumberSetting EnableAnswerVibrate;                                          // 0x318

protected:
    HRESULT Initialize() override;                                              // 180019d10
};

class TestSettings : public SettingsKey
{
public:
    TestSettings();                                                             // 180020da8

    BOOL Started = FALSE;                                                       // 0x098, set by the owner after Start()
    NumberSetting DisableProximitySensor;                                       // 0x0a0
    TextSetting LastPlayedVoiceText;                                            // 0x0e0
    NumberSetting VVMHomeMnc;                                                   // 0x158
    NumberSetting VVMHomeMcc;                                                   // 0x198
    NumberSetting DisableEmergencyCalls;                                        // 0x1d8
    NumberSetting ForceCdmaHeuristicsOn;                                        // 0x218
    NumberSetting AssistedDialingHomeLcid;                                      // 0x258
    NumberSetting AssistedDialingUserGeoId;                                     // 0x298
    NumberSetting AssistedDialingOverride;                                      // 0x2d8, never gets a name
    NumberSetting SuppressInvalidSimDialog;                                     // 0x318
    TextSetting HfpHandsFreeDeviceRegistrarClassName;                           // 0x358

protected:
    HRESULT Initialize() override;                                              // 180020fa0
};
