/*++

Module Name:

    WwanTypes.h

Abstract:

    Types and functions of the WWAN service that the SDK does not declare. Only
    what CellManager uses; the names of fields without a public name are ours.

--*/

#pragma once

#include <memory>

struct WWAN_SAP;
enum WWAN_INTF_OPCODE : int;
enum WWAN_PROFILE_INVALID_REASON : int;

// {3e5545d2-1137-4dc8-a198-33f1c657515f}
extern "C" __declspec(selectany) const GUID WWAN_PROFILE_SET_GUID_INTERNET_AO =
    {0x3e5545d2, 0x1137, 0x4dc8, {0xa1, 0x98, 0x33, 0xf1, 0xc6, 0x57, 0x51, 0x5f}};

// {31a32d76-e07f-499d-8fa3-dda73ba77057}
extern "C" __declspec(selectany) const GUID WWAN_PROFILE_SET_GUID_ALL_HOST_PROFILES =
    {0x31a32d76, 0xe07f, 0x499d, {0x8f, 0xa3, 0xdd, 0xa7, 0x3b, 0xa7, 0x70, 0x57}};

// {53e2c5d3-d13c-4068-aa38-9c48ff2e55a8}
extern "C" __declspec(selectany) const GUID WWAN_PROFILE_SET_GUID_MMS_OD =
    {0x53e2c5d3, 0xd13c, 0x4068, {0xaa, 0x38, 0x9c, 0x48, 0xff, 0x2e, 0x55, 0xa8}};

//
// WwanHelper: the modems the WWAN service knows and the interface of each of
// their executors.
//
struct WWAN_MODEM_ENTRY
{
    ULONG published;                    // 0x00, always 1 for a RIL modem
    ULONG modemIndex;                   // 0x04
    GUID modemId;                       // 0x08
    ULONG executorCount;                // 0x18
    GUID interfaceIds[2];               // 0x1C
};
static_assert(sizeof(WWAN_MODEM_ENTRY) == 0x3C, "WWAN_MODEM_ENTRY");

struct WWAN_MODEM_LIST
{
    ULONG count;                        // 0x00
    WWAN_MODEM_ENTRY entries[4];        // 0x04
};
static_assert(sizeof(WWAN_MODEM_LIST) == 0xF4, "WWAN_MODEM_LIST");

//
// WwanHelper: whether profiles of a set may connect, or where they may roam.
//
const WWAN_INTF_OPCODE WWAN_INTF_OPCODE_PROFILE_SET_ENABLEMENT = (WWAN_INTF_OPCODE)0x0F;
const WWAN_INTF_OPCODE WWAN_INTF_OPCODE_PROFILE_SET_ROAM_CONTROL = (WWAN_INTF_OPCODE)0x10;

//
// CCellularModemContainer
//
const WWAN_INTF_OPCODE WWAN_INTF_OPCODE_IWLAN_PREFERENCE = (WWAN_INTF_OPCODE)0x1D;
const WWAN_INTF_OPCODE WWAN_INTF_OPCODE_PS_REGISTRATION_STATUS = (WWAN_INTF_OPCODE)0x39;

struct WWAN_PROFILE_SET_STATE
{
    GUID profileSet;                    // 0x00
    ULONG state;                        // 0x10
};

struct WWAN_PROFILE_SET_STATE_LIST
{
    ULONG count;                        // 0x00
    WWAN_PROFILE_SET_STATE states[1];   // 0x04
};
static_assert(sizeof(WWAN_PROFILE_SET_STATE_LIST) == 0x18, "WWAN_PROFILE_SET_STATE_LIST");

//
// UpdateHelper: a profile. The names are those of the elements of its XML form.
//
enum WWAN_CONNECTION_MODE : ULONG
{
    WwanConnectionModeManual = 0,
    WwanConnectionModeAuto = 1,
    WwanConnectionModeAutoHome = 2
};

struct WWAN_PROFILE_INFO
{
    BYTE unknown[0x204];                // 0x000, only a buffer here
};

enum WWAN_AUTH_PROTOCOL : ULONG
{
    WwanAuthProtocolNone = 0,
    WwanAuthProtocolPap = 1,
    WwanAuthProtocolChap = 2,
    WwanAuthProtocolMsChapV2 = 3,
    WwanAuthProtocolAutoSelection = 4,
    WwanAuthProtocolInvalid = 5
};

enum WWAN_IP_TYPE : ULONG
{
    WwanIpTypeDefault = 0,
    WwanIpTypeIPv4 = 1,
    WwanIpTypeIPv6 = 2,
    WwanIpTypeIPv4v6 = 3,
    WwanIpTypeXlat = 4
};

struct WWAN_PROFILE
{
    WCHAR name[256];                    // 0x0000
    WCHAR description[256];             // 0x0200
    WCHAR iconFilePath[1024];           // 0x0400
    ULONG isDefault;                    // 0x0C00
    ULONG profileCreationType;          // 0x0C04
    WCHAR subscriberId[16];             // 0x0C08
    WCHAR simIccId[21];                 // 0x0C28
    WCHAR homeProviderName[21];         // 0x0C52
    ULONG unknownC7C;                   // 0x0C7C
    WWAN_CONNECTION_MODE connectionMode;// 0x0C80
    ULONG unknownC84;                   // 0x0C84

    // Context
    ULONG contextFlags;                 // 0x0C88, WWAN_CONTEXT_...
    ULONG ignorePassword;               // 0x0C8C
    WCHAR accessString[101];            // 0x0C90
    WCHAR userName[257];                // 0x0D5A
    ULONG passwordForm;                 // 0x0F5C
    WCHAR password[256];                // 0x0F60
    ULONG compression;                  // 0x1160
    WWAN_AUTH_PROTOCOL authProtocol;    // 0x1164
    ULONG encryptedPasswordSize;        // 0x1168
    ULONG unknown116C;                  // 0x116C
    BYTE *encryptedPassword;            // 0x1170
    WWAN_IP_TYPE ipType;                // 0x1178
    ULONG unknown117C[3];               // 0x117C

    void *dataRoamingPartners;          // 0x1188
    ULONG isPurchaseProfile;            // 0x1190
    ULONG displayProviderNameIsLong;    // 0x1194
    WCHAR displayProviderName[66];      // 0x1198
    ULONG isAdditionalPdpContextProfile;// 0x121C
    ULONG isTetheringProfile;           // 0x1220
    ULONG isExtendedProfile;            // 0x1224, needs version 4 of the format
    ULONG unknown1228;                  // 0x1228
    ULONG purposeGroupCount;            // 0x122C
    GUID purposeGroups[10];             // 0x1230
    BYTE unknown12D0[0x40];             // 0x12D0
    ULONG adminEnable;                  // 0x1310
    BYTE unknown1314[0x1C];             // 0x1314

    // MmsConfiguration
    WCHAR mmscUrl[256];                 // 0x1330
    ULONG mmscPort;                     // 0x1530
    ULONG mmsMaximumMessageSize;        // 0x1534
    BYTE unknown1538[0xC];              // 0x1538
    LONG unknown1544;                   // 0x1544, -1 in a new profile
    BYTE unknown1548[0x320];            // 0x1548
};
static_assert(sizeof(WWAN_PROFILE) == 0x1868, "WWAN_PROFILE");
static_assert(FIELD_OFFSET(WWAN_PROFILE, accessString) == 3216, "WWAN_PROFILE.accessString");
static_assert(FIELD_OFFSET(WWAN_PROFILE, userName) == 3418, "WWAN_PROFILE.userName");
static_assert(FIELD_OFFSET(WWAN_PROFILE, password) == 3936, "WWAN_PROFILE.password");
static_assert(FIELD_OFFSET(WWAN_PROFILE, authProtocol) == 4452, "WWAN_PROFILE.authProtocol");
static_assert(FIELD_OFFSET(WWAN_PROFILE, ipType) == 4472, "WWAN_PROFILE.ipType");
static_assert(FIELD_OFFSET(WWAN_PROFILE, purposeGroups) == 4656, "WWAN_PROFILE.purposeGroups");
static_assert(FIELD_OFFSET(WWAN_PROFILE, adminEnable) == 0x1310, "WWAN_PROFILE.adminEnable");
static_assert(FIELD_OFFSET(WWAN_PROFILE, mmscUrl) == 4912, "WWAN_PROFILE.mmscUrl");

//
// Bits of contextFlags.
//
const ULONG WWAN_CONTEXT_HAS_ACCESS_STRING = 0x1;
const ULONG WWAN_CONTEXT_HAS_USER_NAME = 0x2;
const ULONG WWAN_CONTEXT_HAS_PASSWORD = 0x4;
const ULONG WWAN_CONTEXT_HAS_IP_TYPE = 0x8;

//
// UpdateHelper: a row of the table of connections that the Windows Connection
// Manager may use at the same time.
//
struct WCM_CONNECTION_ENTRY
{
    WCHAR description[128] = {};        // 0x000
    ULONG idleDisconnectTimeout = (ULONG)-1;    // 0x100
    bool useRequiresMappingsPolicy = false;     // 0x104
};
static_assert(sizeof(WCM_CONNECTION_ENTRY) == 0x108, "WCM_CONNECTION_ENTRY");

ULONG AddWcmMultiplexingTableConnectionEntry(
    PCWSTR connectionName, PCWSTR entryName, const WCM_CONNECTION_ENTRY *entry);

ULONG RemoveWcmMultiplexingTableConnectionEntry(PCWSTR connectionName);

//
// The executor of the WWAN interface: status values of the service.
//
const ULONG WWAN_STATUS_TIMEOUT = 0xC0040002;           // names ours
const ULONG WWAN_STATUS_FAILURE = 0xC0040003;
const ULONG WWAN_STATUS_NOT_AVAILABLE = 0xC004000F;
const ULONG WWAN_STATUS_PENDING = 0xC004001B;
const ULONG WWAN_STATUS_INVALID_OPCODE = 0xC0040020;
const ULONG WWAN_STATUS_AUTH_SYNC_FAILURE = 0xC0040201;
const ULONG WWAN_STATUS_INVALID_DATA = 0xC000090B;

#define WWAN_PROVIDERID_LEN 7
#define WWAN_PROVIDERNAME_LEN 21
#define WWAN_SUBSCRIBERID_LEN 16
#define WWAN_SIMICCID_LEN 21
#define WWAN_ROAMTEXT_LEN 64
#define WWAN_PIN_LEN 17
#define WWAN_TN_LEN 23

enum _WWAN_INTERFACE_TYPE : int
{
    WwanInterfaceTypeUnknown = -1,
    WwanInterfaceTypeRil2 = 2,          // phone modem, the RIL does the control part
    WwanInterfaceTypeRil3 = 3,          // same; the card slots are also asked at the miniport
    WwanInterfaceTypeRil5 = 5
};

enum _CELLULAR_MODEM_MULTISIM_TYPE : int;
enum WWAN_API_TYPE : int;
enum WWAN_SESSION_OWNERSHIP : int;
enum WWAN_SETQUERY_TYPE : int { WwanSet = 0, WwanQuery = 1 };
enum _WWAN_MODEM_CONFIG_MODE : int;
enum _WWAN_SMS_FORMAT : int;
struct _WWAN_CONNECTION_ISTREAM_DATA;
struct _WWAN_PROVIDER2;
struct WWAN_PREFERRED_PROVIDER_LIST;
struct _WWAN_DEVICE_SERVICE_INFO;
struct _WWAN_INTERFACE_DEVICE_SERVICES_INFO;
struct _WWAN_USSD_REQUEST;
struct _WWAN_SMS_FILTER;
struct _WWAN_SMS_READ;
struct _WWAN_SET_SMS_CONFIGURATION;

enum _WWAN_RADIO : int { WwanRadioOff = 0, WwanRadioOn = 1 };
enum _WWAN_RADIO_MODE : int { WwanRadioModeNormal = 1 };
struct _WWAN_RADIO_STATE { _WWAN_RADIO HwRadioState; _WWAN_RADIO SwRadioState; };

enum _WWAN_REGISTER_MODE : int { WwanRegisterModeAutomatic = 1, WwanRegisterModeManual = 2 };
enum _WWAN_REGISTER_STATE : int
{
    WwanRegisterStateNone = 0, WwanRegisterStateDeregistered = 1, WwanRegisterStateSearching = 2,
    WwanRegisterStateHome = 3, WwanRegisterStateRoaming = 4, WwanRegisterStatePartner = 5,
    WwanRegisterStateDenied = 6
};

enum _WWAN_CELLULAR_CLASS : int { WwanCellularClassGsm = 1, WwanCellularClassCdma = 2 };

//
// Bits of the data classes that CDMA networks have.
//
const ULONG WWAN_DATA_CLASS_CDMA_MASK = 0x260000;

struct _WWAN_REGISTRATION_STATE
{
    ULONG NetworkError;                         // 0x00
    _WWAN_REGISTER_STATE RegisterState;         // 0x04
    _WWAN_REGISTER_MODE RegisterMode;           // 0x08
    WCHAR ProviderId[WWAN_PROVIDERID_LEN];      // 0x0C
    WCHAR ProviderName[WWAN_PROVIDERNAME_LEN];  // 0x1A
    WCHAR RoamingText[WWAN_ROAMTEXT_LEN];       // 0x44
    ULONG RegistrationFlags;                    // 0xC4
    _WWAN_CELLULAR_CLASS CurrentCellularClass;  // 0xC8
    ULONG unknownCC;                            // 0xCC
};
static_assert(sizeof(_WWAN_REGISTRATION_STATE) == 0xD0, "_WWAN_REGISTRATION_STATE");

enum _WWAN_PACKET_SERVICE_STATE : int
{
    WwanPacketServiceStateUnknown = 0, WwanPacketServiceStateAttaching = 1, WwanPacketServiceStateAttached = 2,
    WwanPacketServiceStateDetaching = 3, WwanPacketServiceStateDetached = 4
};

struct _WWAN_PACKET_SERVICE
{
    ULONG NetworkError;                         // 0x00
    _WWAN_PACKET_SERVICE_STATE PacketServiceState;  // 0x04
    ULONG AvailableDataClass;                   // 0x08
    ULONG CurrentDataClass;                     // 0x0C
    ULONG FrequencyRange;                       // 0x10
};
static_assert(sizeof(_WWAN_PACKET_SERVICE) == 0x14, "_WWAN_PACKET_SERVICE");

const ULONG WWAN_PROVIDER_STATE_HOME = 0x1;

struct _WWAN_PROVIDER
{
    WCHAR ProviderId[WWAN_PROVIDERID_LEN];      // 0x00
    ULONG ProviderState;                        // 0x10
    WCHAR ProviderName[WWAN_PROVIDERNAME_LEN];  // 0x14
    ULONG DataClass;                            // 0x40
};
static_assert(sizeof(_WWAN_PROVIDER) == 0x44, "_WWAN_PROVIDER");

enum _WWAN_READY_STATE : int
{
    WwanReadyStateOff = 0, WwanReadyStateInitialized = 1, WwanReadyStateSimNotInserted = 2, WwanReadyStateBadSim = 3,
    WwanReadyStateFailure = 4, WwanReadyStateNotActivated = 5, WwanReadyStateDeviceLocked = 6,
    WwanReadyStateNoEsimProfile = 7
};

struct _WWAN_READY_INFO
{
    _WWAN_READY_STATE ReadyState;               // 0x00
    ULONG EmergencyMode;                        // 0x04
    WCHAR SubscriberId[WWAN_SUBSCRIBERID_LEN];  // 0x08
    WCHAR SimIccId[WWAN_SIMICCID_LEN];          // 0x28
    BYTE unknown52;                             // 0x52
    ULONG unknown54;                            // 0x54
    ULONG TelephoneNumberCount;                 // 0x58
};
static_assert(sizeof(_WWAN_READY_INFO) == 0x5C, "_WWAN_READY_INFO");

struct WWAN_SUBSCRIBER_INFORMATION
{
    _WWAN_READY_STATE ReadyState;               // 0x00
    ULONG EmergencyMode;                        // 0x04
    WCHAR SubscriberId[WWAN_SUBSCRIBERID_LEN];  // 0x08
    WCHAR SimIccId[WWAN_SIMICCID_LEN];          // 0x28
    BYTE unknown52;                             // 0x52
    ULONG TelephoneNumberCount;                 // 0x54
    WCHAR TelephoneNumbers[1][WWAN_TN_LEN];     // 0x58
};
static_assert(FIELD_OFFSET(WWAN_SUBSCRIBER_INFORMATION, TelephoneNumbers) == 0x58, "WWAN_SUBSCRIBER_INFORMATION");

struct WWAN_SIGNAL_STATE                        // name ours
{
    ULONG Rssi;                                 // 0x00: 0 to 31
    ULONG ErrorRate;                            // 0x04
    ULONG unknown08[2];                         // 0x08
};

//
// PIN of the card.
//
enum _WWAN_PIN_TYPE : int
{
    WwanPinTypeNone = 0, WwanPinTypeCustom = 1, WwanPinTypePin1 = 2, WwanPinTypePin2 = 3, WwanPinTypeNetworkPin = 6,
    WwanPinTypePuk1 = 11, WwanPinTypePuk2 = 12
};
enum _WWAN_PIN_STATE : int { WwanPinStateNone = 0, WwanPinStateEnter = 1 };
enum _WWAN_PIN_OPERATION : int
{
    WwanPinOperationEnter = 0, WwanPinOperationEnable = 1, WwanPinOperationDisable = 2, WwanPinOperationChange = 3,
    WwanPinOperationMax = 4
};

struct _WWAN_PIN_ACTION
{
    _WWAN_PIN_TYPE PinType;                     // 0x00
    _WWAN_PIN_OPERATION PinOperation;           // 0x04
    WCHAR Pin[WWAN_PIN_LEN];                    // 0x08
    WCHAR NewPin[WWAN_PIN_LEN];                 // 0x2A
    BYTE LaunchApp;                             // 0x4C: let the user enter the PIN
};
static_assert(sizeof(_WWAN_PIN_ACTION) == 0x50, "_WWAN_PIN_ACTION");

struct _WWAN_PIN_INFO
{
    _WWAN_PIN_TYPE PinType;                     // 0x00
    _WWAN_PIN_STATE PinState;                   // 0x04
    ULONG AttemptsRemaining;                    // 0x08
};
static_assert(sizeof(_WWAN_PIN_INFO) == 0xC, "_WWAN_PIN_INFO");

//
// The notifications of a PIN state, of the result of an operation and of a
// PIN2 or PUK2 for the phone app. Names ours.
//
struct WWAN_PIN_STATE_NOTIFICATION
{
    ULONG ExecutorIndex;
    _WWAN_PIN_INFO PinInfo;
    ULONG Status;
};
static_assert(sizeof(WWAN_PIN_STATE_NOTIFICATION) == 0x14, "WWAN_PIN_STATE_NOTIFICATION");

struct WWAN_PIN_RESULT_NOTIFICATION
{
    ULONG Status;
    ULONG ExecutorIndex;
    _WWAN_PIN_OPERATION PinOperation;
    _WWAN_PIN_INFO PinInfo;
};
static_assert(sizeof(WWAN_PIN_RESULT_NOTIFICATION) == 0x18, "WWAN_PIN_RESULT_NOTIFICATION");

struct WWAN_PIN2_INPUT_NOTIFICATION
{
    _WWAN_PIN_TYPE PinType;
    ULONG unknown04;                            // always 1
    WCHAR Pin[WWAN_PIN_LEN];
};
static_assert(sizeof(WWAN_PIN2_INPUT_NOTIFICATION) == 0x2C, "WWAN_PIN2_INPUT_NOTIFICATION");

//
// Card, slots and files.
//
struct WWAN_UICC_BINDINGS
{
    ULONG SlotIndex;                            // 0x00: -1 without a card
    BYTE IccId[10];                             // 0x04
};
static_assert(sizeof(WWAN_UICC_BINDINGS) == 0x10, "WWAN_UICC_BINDINGS");

struct WWAN_UICCFILE_DESCRIPTION
{
    ULONG AppType;                              // 0x00
    ULONG FilePathLength;                       // 0x04
    WORD FilePath[8];                           // 0x08
    ULONG SizeOrRecord;                         // 0x18
    ULONG IccIdLength;                          // 0x1C
    BYTE IccId[10];                             // 0x20
};

struct WWAN_SLOT_MAPPING_RESULT                 // name ours
{
    ULONG Status;
    ULONG RequestId;
    ULONG SlotIndex;
};

struct WWAN_MULTI_SIM_INFO                      // name ours
{
    ULONG SlotCount;
    ULONG SlotState[2];
};

struct ModemOptionalFeatures
{
    ULONG HasDeviceCapsEx;                      // 0x00
    ULONG OptionalServiceCaps;                  // 0x04: WWAN_OPTIONAL_...
    ULONG HasSystemCaps;                        // 0x08
    ULONG unknown0C;                            // 0x0C
    ULONG ExecutorCount;                        // 0x10
    ULONG SlotCount;                            // 0x14
    ULONG unknown18[4];                         // 0x18
};
static_assert(sizeof(ModemOptionalFeatures) == 0x28, "ModemOptionalFeatures");

const ULONG WWAN_OPTIONAL_MULTI_SIM = 0x4;
const ULONG WWAN_OPTIONAL_PCO = 0x80;
const ULONG WWAN_OPTIONAL_UICC_RESET = 0x100;

//
// What the card tells about the operator, sent with notification 0x58. The
// entries begin after the languages, which are padded to four bytes. Names ours.
//
struct WWAN_UICC_ADDITIONAL_INFO
{
    ULONG Version;                              // 0x00
    ULONG Size;                                 // 0x04
    ULONG Params;                               // 0x08: 1 = languages
    ULONG LanguageCount;                        // 0x0C
    ULONG LineCount;                            // 0x10
};
static_assert(sizeof(WWAN_UICC_ADDITIONAL_INFO) == 0x14, "WWAN_UICC_ADDITIONAL_INFO");

const ULONG WWAN_UICC_LINE_IMSI = 0x2;
const ULONG WWAN_UICC_LINE_MNC_LENGTH = 0x4;
const ULONG WWAN_UICC_LINE_GID1 = 0x8;
const ULONG WWAN_UICC_LINE_PNN = 0x10;

struct WWAN_UICC_LINE_INFO
{
    ULONG Version;                              // 0x00
    ULONG Size;                                 // 0x04
    ULONG Params;                               // 0x08
    WCHAR Imsi[WWAN_SUBSCRIBERID_LEN];          // 0x0C
    ULONG MncLength;                            // 0x2C
    WCHAR ServiceProviderName[WWAN_PROVIDERNAME_LEN];   // 0x30
    ULONG Gid1Length;                           // 0x5C
    ULONG unknown60;                            // 0x60
    ULONG PnnLength;                            // 0x64
    // GID1 and PNN follow                      // 0x68
};
static_assert(sizeof(WWAN_UICC_LINE_INFO) == 0x68, "WWAN_UICC_LINE_INFO");

//
// The cells around the phone, notification 0x62.
//
enum WWAN_CELL_INFO_PARAMS : ULONG              // names ours
{
    WwanCellInfoCellType = 0x1, WwanCellInfoServing = 0x2, WwanCellInfoSystemId = 0x4, WwanCellInfoNetworkId = 0x8,
    WwanCellInfoAreaCode = 0x10, WwanCellInfoCellId = 0x20, WwanCellInfoTimingAdvance = 0x40,
    WwanCellInfoChannel = 0x80, WwanCellInfoBaseStationId = 0x100, WwanCellInfoSignal = 0x200,
    WwanCellInfoFrequencyUL = 0x400, WwanCellInfoFrequencyDL = 0x800, WwanCellInfoFrequencyNT = 0x1000,
    WwanCellInfoPrimaryScramblingCode = 0x2000, WwanCellInfoRsrq = 0x4000, WwanCellInfoEcno = 0x8000,
    WwanCellInfoPathLoss = 0x10000, WwanCellInfoPhysicalCellId = 0x20000, WwanCellInfoCellParameterId = 0x40000,
    WwanCellInfoBaseLatitude = 0x80000, WwanCellInfoBaseLongitude = 0x100000, WwanCellInfoGpsSeconds = 0x200000,
    WwanCellInfoProviderId = 0x400000
};

struct _WWAN_CELL_INFO
{
    ULONG Params;                               // 0x00
    ULONG CellType;                             // 0x04: RILSYSTEMTYPE
    BOOL Serving;                               // 0x08
    ULONG SystemId;                             // 0x0C
    ULONG NetworkId;                            // 0x10
    ULONG AreaCode;                             // 0x14
    ULONG CellId;                               // 0x18
    ULONG TimingAdvance;                        // 0x1C
    ULONG Channel;                              // 0x20
    ULONG BaseStationId;                        // 0x24
    ULONG Signal;                               // 0x28
    ULONG FrequencyUL;                          // 0x2C
    ULONG FrequencyDL;                          // 0x30
    ULONG FrequencyNT;                          // 0x34
    ULONG PrimaryScramblingCode;                // 0x38
    ULONG Rsrq;                                 // 0x3C
    ULONG Ecno;                                 // 0x40
    ULONG PathLoss;                             // 0x44
    ULONG PhysicalCellId;                       // 0x48
    ULONG CellParameterId;                      // 0x4C
    ULONG BaseLatitude;                         // 0x50
    ULONG BaseLongitude;                        // 0x54
    ULONG GpsSeconds;                           // 0x58
    WCHAR ProviderId[WWAN_PROVIDERID_LEN];      // 0x5C
};
static_assert(sizeof(_WWAN_CELL_INFO) == 0x6C, "_WWAN_CELL_INFO");

struct _WWAN_CELL_INFO_LIST                     // name ours
{
    ULONG Count;
    _WWAN_CELL_INFO Cells[1];
};
static_assert(sizeof(_WWAN_CELL_INFO_LIST) == 0x70, "_WWAN_CELL_INFO_LIST");

struct _WWAN_VENDOR_SPECIFIC
{
    ULONG DataSize;                             // 0x00
    BYTE Data[1];                               // 0x04
};

enum _WWAN_AUTH_METHOD : int { WwanAuthMethodAka = 0, WwanAuthMethodAkaPrime = 1, WwanAuthMethodSim = 2 };

struct WWAN_AUTH_CHALLENGE                      // name ours
{
    _WWAN_AUTH_METHOD Method;                   // 0x000
    BYTE Data[292];                             // 0x004
};
static_assert(sizeof(WWAN_AUTH_CHALLENGE) == 0x128, "WWAN_AUTH_CHALLENGE");

enum WWAN_MODEM_OPCODE : int                    // names ours
{
    WwanModemOpcodeLogging = 0, WwanModemOpcodeEnableFilters = 1, WwanModemOpcodeDisableFilters = 2,
    WwanModemOpcodeStartLogs = 3, WwanModemOpcodeStopLogs = 4, WwanModemOpcodeDrainLogs = 5
};

//
// The header of an answer that carries data.
//
struct WWAN_INTF_OP_INFO
{
    ULONG RequestId;                            // 0x00
    ULONG Status;                               // 0x04
    ULONG DataOffset;                           // 0x08
    ULONGLONG DataSize;                         // 0x10
};
static_assert(sizeof(WWAN_INTF_OP_INFO) == 0x18, "WWAN_INTF_OP_INFO");

struct WWAN_OP_RESULT                           // name ours
{
    ULONG RequestId;
    ULONG Status;
    ULONG Value;
};

struct _WWAN_DRIVER_CAPS
{
    ULONG Major;                                // 0x00
    ULONG Minor;                                // 0x04
    ULONG unknown08;                            // 0x08
};

struct _WWAN_DEVICE_CAPS
{
    BYTE unknown00[100];                        // 0x000
    WCHAR DeviceId[18];                         // 0x064
    BYTE unknown88[196];                        // 0x088
    ULONG AuthCaps;                             // 0x14C
    ULONG unknown150[2];                        // 0x150
};
static_assert(sizeof(_WWAN_DEVICE_CAPS) == 0x158, "_WWAN_DEVICE_CAPS");
static_assert(FIELD_OFFSET(_WWAN_DEVICE_CAPS, AuthCaps) == 332, "_WWAN_DEVICE_CAPS.AuthCaps");

//
// An event of the miniport.
//
enum WWAN_EVENT_TYPE : int { WwanEventTypeSource = 0, WwanEventTypeResponse = 1, WwanEventTypeIndication = 2 };

enum WWAN_EVENT_CODE : int
{
    WwanEventCodeRegisterState = 9, WwanEventCodeAuthResponse = 22, WwanEventCodeDeviceServiceResponse = 29,
    WwanEventCodeDeviceServiceEvent = 31, WwanEventCodeUiccSlotMapping = 59, WwanEventCodeUiccSlotInfo = 60,
    WwanEventCodePcoStatus = 62
};

#include <pshpack4.h>
struct WWAN_EVENT
{
    WWAN_EVENT_TYPE Type;                       // 0x00
    WWAN_EVENT_CODE Code;                       // 0x04
    ULONG unknown08[2];                         // 0x08
    ULONG SetQueryType;                         // 0x10: WWAN_SETQUERY_TYPE of the request
    ULONG unknown14;                            // 0x14
    ULONGLONG TransactionHandle;                // 0x18
    ULONG Status;                               // 0x20
    ULONG unknown24[13];                        // 0x24
    ULONG DataSize;                             // 0x58
    BYTE Data[4];                               // 0x5C
};
#include <poppack.h>
static_assert(FIELD_OFFSET(WWAN_EVENT, TransactionHandle) == 24, "WWAN_EVENT.TransactionHandle");
static_assert(FIELD_OFFSET(WWAN_EVENT, Data) == 92, "WWAN_EVENT.Data");

struct WWAN_PCO_STATUS_NOTIFICATION             // name ours
{
    WWAN_INTF_OP_INFO Header;
    BYTE Data[264];
};
static_assert(sizeof(WWAN_PCO_STATUS_NOTIFICATION) == 0x120, "WWAN_PCO_STATUS_NOTIFICATION");

//
// A message inside the service.
//
const ULONG WWAN_NOTIFICATION_SOURCE_INTERFACE = 2;

struct _L2_NOTIFICATION_DATA
{
    ULONG NotificationSource;                   // 0x00
    ULONG NotificationCode;                     // 0x04
    GUID InterfaceGuid;                         // 0x08
    ULONG DataSize;                             // 0x18
    PVOID Data;                                 // 0x20
};
static_assert(FIELD_OFFSET(_L2_NOTIFICATION_DATA, Data) == 0x20, "_L2_NOTIFICATION_DATA");

enum WWAN_INTERFACE_STATE : int                 // names ours, after how the state is computed
{
    WwanInterfaceStateNotReady = 0, WwanInterfaceStateDeviceLocked = 1, WwanInterfaceStateRegistered = 3,
    WwanInterfaceStateDeregistered = 5, WwanInterfaceStateAttached = 6, WwanInterfaceStateAttaching = 7,
    WwanInterfaceStateDetaching = 8, WwanInterfaceStateActivated = 9
};

//
// Who made a request to the miniport. The transaction manager keeps it until
// the answer. Name ours.
//
struct WWAN_REQUEST_CONTEXT
{
    ULONG Api;                                  // 0x00: WWAN_API_TYPE, 0 = the service itself
    ULONG RequestId;                            // 0x04
    ULONGLONG unknown08;                        // 0x08
    ULONG unknown10;                            // 0x10: 1
    ULONG Status;                               // 0x14: of the answer
    ULONGLONG SourceHandle;                     // 0x18
    ULONGLONG unknown20;                        // 0x20
};
static_assert(sizeof(WWAN_REQUEST_CONTEXT) == 0x28, "WWAN_REQUEST_CONTEXT");

//
// All that is known about an interface.
//
#include <pshpack4.h>
struct WWAN_INTERFACE_OBJECT
{
    ULONG HeaderSize;                           // 0x000
    ULONG TotalSize;                            // 0x004
    GUID InterfaceGuid;                         // 0x008
    WCHAR Description[256];                     // 0x018
    _WWAN_DRIVER_CAPS DriverCaps;               // 0x218
    ULONG unknown224;                           // 0x224
    _WWAN_DEVICE_CAPS DeviceCaps;               // 0x228
    ULONGLONG unknown380;                       // 0x380
    ULONG unknown388;                           // 0x388
    ULONG unknown38C;                           // 0x38C
    _WWAN_READY_INFO ReadyInfo;                 // 0x390
    ULONG unknown3EC;                           // 0x3EC
    ULONGLONG TelephoneNumbersOffset;           // 0x3F0
    ULONG unknown3F8[2];                        // 0x3F8
    ULONG PukRequired;                          // 0x400
    _WWAN_RADIO_STATE RadioState;               // 0x404
    ULONG unknown40C;                           // 0x40C
    WWAN_INTERFACE_STATE InterfaceState;        // 0x410
    ULONG unknown414;                           // 0x414
    ULONG PinMode;                              // 0x418: 1 = enabled, 2 = disabled
    ULONG unknown41C;                           // 0x41C
    ULONG PinFormat;                            // 0x420
    ULONG PinLengthMax;                         // 0x424
    BYTE unknown428[0x90];                      // 0x428
    ULONG SignalStatus;                         // 0x4B8
    WWAN_SIGNAL_STATE Signal;                   // 0x4BC
    ULONG HomeProviderStatus;                   // 0x4CC
    _WWAN_PROVIDER HomeProvider;                // 0x4D0
    ULONG unknown514;                           // 0x514
    BYTE unknown518[0x48];                      // 0x518
    ULONG VisibleProvidersTime;                 // 0x560
    ULONG unknown564;                           // 0x564
    _WWAN_REGISTRATION_STATE RegistrationState; // 0x568
    ULONG PacketServiceStatus;                  // 0x638
    _WWAN_PACKET_SERVICE PacketService;         // 0x63C
    ULONG unknown650;                           // 0x650
    BYTE ConnectionState[24];                   // 0x654
    ULONG ConnectionStatus;                     // 0x66C
    BYTE unknown670[0x40];                      // 0x670
    _WWAN_PIN_INFO PinInfo;                     // 0x6B0
    ULONG unknown6BC;                           // 0x6BC
    ULONGLONG unknown6C0[5];                    // 0x6C0
    ULONGLONG unknown6E8[2];                    // 0x6E8
    WWAN_REQUEST_CONTEXT Request;               // 0x6F8: the request that led to this
    ULONG unknown720[4];                        // 0x720
    ULONG IsDataActive;                         // 0x730
    ULONG unknown734;                           // 0x734
    ULONGLONG AuthResponse[9];                  // 0x738
    ULONG AuthStatus;                           // 0x780
    GUID ParentInterfaceGuid;                   // 0x784
    GUID VoiceCanGuid;                          // 0x794
    ULONG IsAdditionalInterface;                // 0x7A4
    ULONG unknown7A8;                           // 0x7A8
    ULONG unknown7AC;                           // 0x7AC
    WCHAR TelephoneNumber[WWAN_TN_LEN];         // 0x7B0
    WORD unknown7DE;                            // 0x7DE
    ULONG unknown7E0[4];                        // 0x7E0
};
#include <poppack.h>
static_assert(sizeof(WWAN_INTERFACE_OBJECT) == 2032, "WWAN_INTERFACE_OBJECT");
static_assert(FIELD_OFFSET(WWAN_INTERFACE_OBJECT, DeviceCaps) == 552, "WWAN_INTERFACE_OBJECT.DeviceCaps");
static_assert(FIELD_OFFSET(WWAN_INTERFACE_OBJECT, HomeProvider) == 1232, "WWAN_INTERFACE_OBJECT.HomeProvider");
static_assert(FIELD_OFFSET(WWAN_INTERFACE_OBJECT, RegistrationState) == 1384, "WWAN_INTERFACE_OBJECT.RegistrationState");
static_assert(FIELD_OFFSET(WWAN_INTERFACE_OBJECT, PinInfo) == 1712, "WWAN_INTERFACE_OBJECT.PinInfo");
static_assert(FIELD_OFFSET(WWAN_INTERFACE_OBJECT, Request) == 1784, "WWAN_INTERFACE_OBJECT.Request");
static_assert(FIELD_OFFSET(WWAN_INTERFACE_OBJECT, AuthStatus) == 1920, "WWAN_INTERFACE_OBJECT.AuthStatus");
static_assert(FIELD_OFFSET(WWAN_INTERFACE_OBJECT, TelephoneNumber) == 1968, "WWAN_INTERFACE_OBJECT.TelephoneNumber");

//
// Functions of the WWAN service. All return a Windows error code.
//
ULONG WwanSapSetInterface(
    const WWAN_SAP *sap,
    const GUID *interfaceId,
    WWAN_INTF_OPCODE opcode,
    ULONG dataSize,
    const BYTE *data,
    ULONG *requestId,
    ULONG *reasonCode,
    BOOL wait);

ULONG WwanSapQueryInterface(
    const WWAN_SAP *sap,
    const GUID *interfaceId,
    WWAN_INTF_OPCODE opcode,
    ULONG *dataSize,
    BYTE **data,
    ULONG *requestId,
    ULONG *reasonCode);

extern "C"
{
void WwanProfileInit(WWAN_PROFILE *profile);
void WwanProfileCleanup(WWAN_PROFILE *profile);
ULONG WwanProfileGenerateXml(WWAN_PROFILE *profile, ULONG passwordForm, PWSTR *xml, BOOL flag);
void *WwanMemAlloc(ULONG size);
void WwanMemFree(void *memory);
}

//
// The part of the WWAN service that owns the profiles.
//
class CWwanExecutor;
class CWnfNotifiable;
class IWwanExecutorSink;

class CWwanManager
{
public:
    static CWwanManager *GetInstance();

    static ULONG GetModemExecIndexFromInterface(const GUID& interfaceId, ULONG *modemIndex, ULONG *executorIndex);

    ULONG SearchProfileHandler(GUID *interfaceId, PCWSTR xml, WWAN_PROFILE_INFO *profileInfo);

    ULONG SetProfileHandler(
        const GUID *interfaceId,
        ULONG flags,
        PCWSTR xml,
        BOOL overwrite,
        void *reserved,
        ULONG *requestId,
        WWAN_PROFILE_INVALID_REASON *invalidReason);

    //
    // Executors (WwanExecutor.cpp).
    //
    static void SetExecutorSink(IWwanExecutorSink *sink);
    static IWwanExecutorSink *GetExecutorSink();
    static ULONG GetNextRequestId();
    static std::shared_ptr<CWwanExecutor> GetExecutorFromInterfaceGuid(const GUID& interfaceId);
    static void AddExecutorToList(const GUID& interfaceId, const std::shared_ptr<CWwanExecutor>& executor);
    static void RemoveInterface(const GUID& interfaceId);
    static void AddModem(const GUID& modemId, CWnfNotifiable *modem);
    static void RemoveModem(const GUID& modemId);
    static void OnWnfNotification(const GUID& target, WNF_STATE_NAME stateName, const void *data, ULONG dataSize);
};

//
// Text events of the WWAN service (Microsoft-Windows-WWAN-SVC-EVENTS).
//
class WwanLog
{
public:
    static void Error(PCSTR function, const GUID *interfaceId, PCWSTR format, ...);
    static void Warning(PCSTR function, const GUID *interfaceId, PCWSTR format, ...);
    static void Info(PCSTR function, const GUID *interfaceId, PCWSTR format, ...);
};
