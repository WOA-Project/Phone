/*++

Module Name:

    WnfTypes.h

Abstract:

    What the states of the modem contain. The sizes are those the states are
    created and read with in build 18908.

--*/

#pragma once

#include <pshpack4.h>

struct WNF_CELL_SYSTEM_CONFIG_TYPE
{
    ULONG ModemCount;
    WNF_STATE_NAME ModemConfig[4];      // the state with the configuration of each modem
};
static_assert(sizeof(WNF_CELL_SYSTEM_CONFIG_TYPE) == 0x24, "WNF_CELL_SYSTEM_CONFIG_TYPE");

//
// A modem and the names of its other states. An empty name means the state
// does not exist.
//
#define CELL_MAX_SLOTS 4
#define CELL_MAX_CANS 2

struct WNF_CELL_MODEM_CONFIG_TYPE
{
    GUID ModemId;                                       // 0x00
    ULONG CanCount;                                     // 0x10
    ULONG SlotCount;                                    // 0x14
    WNF_STATE_NAME SlotConfig[CELL_MAX_SLOTS];          // 0x18
    WNF_STATE_NAME CanConfig[CELL_MAX_CANS];            // 0x38
    WNF_STATE_NAME PowerState;                          // 0x48
    WNF_STATE_NAME UserPreferredPowerState;             // 0x50
    WNF_STATE_NAME RadioType;                           // 0x58
    WNF_STATE_NAME DataEnabledByUser;                   // 0x60
    WNF_STATE_NAME CanConfigurationSetComplete;         // 0x68
    WNF_STATE_NAME ModemResetState;                     // 0x70
};
static_assert(sizeof(WNF_CELL_MODEM_CONFIG_TYPE) == 0x78, "WNF_CELL_MODEM_CONFIG_TYPE");

//
// The SIM card in a slot. The name is the one the user gave it or a default.
// If there is a base name, the end of the phone number is appended to it.
//
#define CELL_UICC_FRIENDLY_NAME_LENGTH 17

struct WNF_CELL_UICC_STATUS_DETAILS_TYPE
{
    BYTE IccId[10];                                     // 0x00
    WCHAR FriendlyName[CELL_UICC_FRIENDLY_NAME_LENGTH]; // 0x0A
    WCHAR BaseFriendlyName[16];                         // 0x2C
};
static_assert(sizeof(WNF_CELL_UICC_STATUS_DETAILS_TYPE) == 0x4C, "WNF_CELL_UICC_STATUS_DETAILS_TYPE");

//
// The registration a media preference is for. The layout of
// WNF_CELL_PS_MEDIA_PREFERENCE is that of CELLULAR_PS_MEDIA_CONFIGURATION.
//
#define WNF_CELL_PS_MEDIA_HOME 0x1
#define WNF_CELL_PS_MEDIA_ROAMING 0x2
#define WNF_CELL_PS_MEDIA_ROAMING_DOMESTIC 0x4
#define WNF_CELL_PS_MEDIA_ALL 0x7

struct WNF_CELL_PS_MEDIA_PREFERENCE
{
    DWORD dwRegistrations;                              // 0x00
    RILPSMEDIACONFIGURATION Configuration;              // 0x04
};
static_assert(sizeof(WNF_CELL_PS_MEDIA_PREFERENCE) == sizeof(CELLULAR_PS_MEDIA_CONFIGURATION), "WNF_CELL_PS_MEDIA_PREFERENCE");

struct WNF_CELL_PS_MEDIA_PREFERENCES_TYPE
{
    DWORD dwSetter;                                     // 0x00: CellularPSMediaConfigurationSetter
    DWORD cPreferences;                                 // 0x04
    WNF_CELL_PS_MEDIA_PREFERENCE Preferences[64];       // 0x08
};
static_assert(sizeof(WNF_CELL_PS_MEDIA_PREFERENCES_TYPE) == 0x308, "WNF_CELL_PS_MEDIA_PREFERENCES_TYPE");

struct WNF_CELL_HOME_OPERATOR_INFO_TYPE
{
    DWORD cOperators;                                   // 0x00: one for each line
    RILNETWORKCODE Operators[2];                        // 0x04
};
static_assert(sizeof(WNF_CELL_HOME_OPERATOR_INFO_TYPE) == 0x44, "WNF_CELL_HOME_OPERATOR_INFO_TYPE");

//
// WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2.dwFlags
//
#define WNF_CELL_REGISTRATION_PREFERENCES_PLMN_UNSET 0x1    // the card forbids to choose a network

struct WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2
{
    DWORD cbSize;                                       // 0x000
    BOOL fSetByUser;                                    // 0x004
    RILSYSTEMSELECTIONPREFS_V2 Preferences;             // 0x008
    DWORD dwFlags;                                      // 0x100
    DWORD dwPossibleSystemTypes;                        // 0x104
};
static_assert(sizeof(WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2) == 0x108, "WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2");

//
// The card and the applications (lines) an executor is configured with.
//
struct WNF_CELL_CAN_CONFIGURATION_TYPE
{
    DWORD cbSize;                                       // 0x00
    DWORD dwSlotIndex;                                  // 0x04
    BOOL fVirtualCard;                                  // 0x08: and one of the lines is a RUIM application
    BYTE UiccId[10];                                    // 0x0C
    DWORD cLines;                                       // 0x18
    BYTE LineIds[2][43];                                // 0x1C
};
static_assert(sizeof(WNF_CELL_CAN_CONFIGURATION_TYPE) == 0x74, "WNF_CELL_CAN_CONFIGURATION_TYPE");

struct WNF_CELL_PHONE_NUMBER_TYPE
{
    WCHAR wszNumber[32];                                // 0x00
};
static_assert(sizeof(WNF_CELL_PHONE_NUMBER_TYPE) == 0x40, "WNF_CELL_PHONE_NUMBER_TYPE");

struct WNF_CELL_IMSI_TYPE
{
    DWORD cImsi;                                        // 0x00: one for each line
    WCHAR wszImsi[2][16];                               // 0x04
};
static_assert(sizeof(WNF_CELL_IMSI_TYPE) == 0x44, "WNF_CELL_IMSI_TYPE");

struct WNF_CELL_DEVICE_INFO_TYPE
{
    WCHAR wszManufacturer[32];                          // 0x00
    WCHAR wszModel[32];                                 // 0x40
    WCHAR wszRevision[16];                              // 0x80
    WCHAR wszSerialNumberGW[20];                        // 0xA0
    WCHAR wszSerialNumberCdma[20];                      // 0xC8
};
static_assert(sizeof(WNF_CELL_DEVICE_INFO_TYPE) == 0xF0, "WNF_CELL_DEVICE_INFO_TYPE");

struct DECLSPEC_ALIGN(8) WNF_CELL_OPERATOR_LIST_TYPE
{
    ULONGLONG TickCount;                                // 0x00: when the list was made
    HRESULT hrScan;                                     // 0x08
    DWORD cOperators;                                   // 0x0C
    RILOPERATORINFO Operators[16];                      // 0x10
};
static_assert(sizeof(WNF_CELL_OPERATOR_LIST_TYPE) == 0xAD0, "WNF_CELL_OPERATOR_LIST_TYPE");

struct WNF_CELL_REGISTRATION_STATUS_DETAILS_TYPE
{
    DWORD cStatus;                                      // 0x00
    RILREGSTATUSINFO Status[2];                         // 0x04
};
static_assert(sizeof(WNF_CELL_REGISTRATION_STATUS_DETAILS_TYPE) == 0x1DC, "WNF_CELL_REGISTRATION_STATUS_DETAILS_TYPE");

struct WNF_CELL_OPERATOR_NAME_TYPE
{
    WCHAR wszOperatorName[32];                          // 0x00
};
static_assert(sizeof(WNF_CELL_OPERATOR_NAME_TYPE) == 0x40, "WNF_CELL_OPERATOR_NAME_TYPE");

struct WNF_CELL_SIGNAL_STRENGTH_DETAILS_TYPE
{
    DWORD cSignalQuality;                               // 0x00
    RILSIGNALQUALITY SignalQuality[2];                  // 0x04
};
static_assert(sizeof(WNF_CELL_SIGNAL_STRENGTH_DETAILS_TYPE) == 0x3C, "WNF_CELL_SIGNAL_STRENGTH_DETAILS_TYPE");

//
// The states of an executor.
//
struct WNF_CELL_CAN_CONFIG_TYPE
{
    GUID CanId;                                         // 0x00
    WNF_STATE_NAME SignalStrengthBars;                  // 0x10
    WNF_STATE_NAME SignalStrengthDetails;               // 0x18
    WNF_STATE_NAME SystemType;                          // 0x20
    WNF_STATE_NAME OperatorName;                        // 0x28
    WNF_STATE_NAME RegistrationStatus;                  // 0x30
    WNF_STATE_NAME RegistrationStatusDetails;           // 0x38
    WNF_STATE_NAME NetworkTime;                         // 0x40
    WNF_STATE_NAME AvailableOperators;                  // 0x48
    WNF_STATE_NAME CdmaActivation;                      // 0x50
    WNF_STATE_NAME DeviceInfo;                          // 0x58
    WNF_STATE_NAME Imsi;                                // 0x60
    WNF_STATE_NAME PhoneNumber;                         // 0x68
    WNF_STATE_NAME VoicemailNumber;                     // 0x70
    WNF_STATE_NAME ConfiguredLines;                     // 0x78
    WNF_STATE_NAME RegistrationPreferences;             // 0x80
    WNF_STATE_NAME CanState;                            // 0x88
    WNF_STATE_NAME SupportedSystemTypes;                // 0x90
    WNF_STATE_NAME PersoStatus;                         // 0x98
    WNF_STATE_NAME HomeOperator;                        // 0xA0
    WNF_STATE_NAME HomePrlId;                           // 0xA8
    WNF_STATE_NAME ImsStatus;                           // 0xB0
    WNF_STATE_NAME PSMediaPreferences;                  // 0xB8
    WNF_STATE_NAME WifiCallingSettings;                 // 0xC0
};
static_assert(sizeof(WNF_CELL_CAN_CONFIG_TYPE) == 0xC8, "WNF_CELL_CAN_CONFIG_TYPE");

struct WNF_CELL_CDMA_ACTIVATION_TYPE
{
    BOOL fActivated;                                    // 0x00
    DWORD dwReserved;                                   // 0x04: always 0
    DWORD dwProvisionState;                             // 0x08: CDMA_PROVISION_STATE
};
static_assert(sizeof(WNF_CELL_CDMA_ACTIVATION_TYPE) == 0xC, "WNF_CELL_CDMA_ACTIVATION_TYPE");

//
// WNF_CELL_PERSO_STATUS_TYPE.dwState
//
#define WNF_CELL_PERSO_STATE_NONE 0         // no lock
#define WNF_CELL_PERSO_STATE_LOCKED 1       // the card does not pass a lock of the phone
#define WNF_CELL_PERSO_STATE_ACTIVE 2       // the card passes, the phone still has the lock

struct WNF_CELL_PERSO_STATUS_TYPE
{
    DWORD dwState;                                      // 0x00
    DWORD dwPersoFeature;                               // 0x04: RILPERSOFEATURE
};
static_assert(sizeof(WNF_CELL_PERSO_STATUS_TYPE) == 0x8, "WNF_CELL_PERSO_STATUS_TYPE");

//
// The parameter bits and values are those of RILIMSSTATUS_V4.
//
struct WNF_CELL_IMS_STATUS_TYPE
{
    DWORD dwParams;                                     // 0x00
    DWORD dwAvailableServices;                          // 0x04
    DWORD dwIMSSystemType;                              // 0x08: RILIMSSYSTEMTYPE
};
static_assert(sizeof(WNF_CELL_IMS_STATUS_TYPE) == 0xC, "WNF_CELL_IMS_STATUS_TYPE");

struct WNF_CELL_WIFI_CALLING_SETTINGS_TYPE
{
    bool fShowPreferences;                              // 0x00
};
static_assert(sizeof(WNF_CELL_WIFI_CALLING_SETTINGS_TYPE) == 0x1, "WNF_CELL_WIFI_CALLING_SETTINGS_TYPE");

//
// The names of the states of a slot.
//
struct WNF_CELL_SLOT_CONFIG_TYPE
{
    WNF_STATE_NAME UiccStatus;                          // 0x00
    WNF_STATE_NAME UiccStatusDetails;                   // 0x08
    WNF_STATE_NAME PreferredLanguages;                  // 0x10
    WNF_STATE_NAME UiccPinState;                        // 0x18
};
static_assert(sizeof(WNF_CELL_SLOT_CONFIG_TYPE) == 0x20, "WNF_CELL_SLOT_CONFIG_TYPE");

//
// Languages the SIM card asks for, two characters each (EF PL and EF LI).
//
#define CELL_MAX_PREFERRED_LANGUAGES 5

struct WNF_CELL_PREFERRED_LANGUAGES_TYPE
{
    ULONG LanguageCount;                                // 0x00
    WORD Languages[CELL_MAX_PREFERRED_LANGUAGES];       // 0x04
};
static_assert(sizeof(WNF_CELL_PREFERRED_LANGUAGES_TYPE) == 0x10, "WNF_CELL_PREFERRED_LANGUAGES_TYPE");

//
// The PIN last reported for the SIM card, RIL_UICCKEYREF_NEV if there is none.
//
struct WNF_CELL_UICC_PIN_STATE_DETAILS_TYPE
{
    ULONG KeyRef;                                       // 0x00
    ULONG VerifyAttemptsLeft;                           // 0x04
    ULONG UnblockAttemptsLeft;                          // 0x08
};
static_assert(sizeof(WNF_CELL_UICC_PIN_STATE_DETAILS_TYPE) == 0xC, "WNF_CELL_UICC_PIN_STATE_DETAILS_TYPE");

struct DECLSPEC_ALIGN(8) CELLNITZINFO
{
    RILNITZINFO_V2 NitzInfo;                            // 0x00
    ULONGLONG TickCount;                                // 0x28: when the time arrived
};
static_assert(sizeof(CELLNITZINFO) == 0x30, "CELLNITZINFO");

//
// Whether the user allows cellular data, and which executor carries it.
//
struct WNF_CELL_DATA_STATE_TYPE
{
    BYTE DataEnabled;                                   // 0x00
    BYTE CanIndex;                                      // 0x01
    BYTE Reserved[2];                                   // 0x02
};
static_assert(sizeof(WNF_CELL_DATA_STATE_TYPE) == 0x4, "WNF_CELL_DATA_STATE_TYPE");

//
// The state of the card in a slot. The names follow the slot and lock states of
// the RIL that lead to them.
//
enum WNF_CELL_UICC_STATUS_TYPE
{
    WNF_CELL_UICC_STATUS_NOT_AVAILABLE = 0,     // no card, slot off or not ready
    WNF_CELL_UICC_STATUS_UNKNOWN = 1,           // card there, lock state not known
    WNF_CELL_UICC_STATUS_PIN_VERIFIED = 2,      // PIN enabled and entered
    WNF_CELL_UICC_STATUS_NO_PIN = 3,            // PIN not enabled
    WNF_CELL_UICC_STATUS_PIN_REQUIRED = 4,
    WNF_CELL_UICC_STATUS_PUK_REQUIRED = 5,
    WNF_CELL_UICC_STATUS_PUK_BLOCKED = 6
};

#include <poppack.h>
