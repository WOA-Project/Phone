/*++

Module Name:

    CellularApi.h

Abstract:

    The interfaces of CellularAPI.dll and between the classes of CellManager.
    Order, names and parameters of the methods are those of the method tables of
    CellularAPI.dll and wwansvc.dll 18908. Where one interface ends and the
    internal one derived from it begins is not visible there and is assumed; it
    does not change the tables.

--*/

#pragma once

// {3f9a55b0-8355-4ce4-b6d6-a65cac63db67}
extern "C" __declspec(selectany) const CLSID CLSID_Cellular =
    {0x3f9a55b0, 0x8355, 0x4ce4, {0xb6, 0xd6, 0xa6, 0x5c, 0xac, 0x63, 0xdb, 0x67}};

// {0fa0ea11-c51b-4f8e-8e0c-f83c1c92d393}
extern "C" __declspec(selectany) const CLSID CLSID_CCellManagerUiFactory =
    {0x0fa0ea11, 0xc51b, 0x4f8e, {0x8e, 0x0c, 0xf8, 0x3c, 0x1c, 0x92, 0xd3, 0x93}};

// {c3c409c2-7ca8-45a5-82bb-acc545aa8134}
extern "C" __declspec(selectany) const CLSID CLSID_CCellManagerProductFeatures =
    {0xc3c409c2, 0x7ca8, 0x45a5, {0x82, 0xbb, 0xac, 0xc5, 0x45, 0xaa, 0x81, 0x34}};

// {581333f6-28db-41be-bc7a-ff201f12f3f6}
extern "C" __declspec(selectany) const CLSID CLSID_RadioManagementAPI =
    {0x581333f6, 0x28db, 0x41be, {0xbc, 0x7a, 0xff, 0x20, 0x1f, 0x12, 0xf3, 0xf6}};

class CellModemCommandData;
struct CellManagerUiDismissInfo;
struct SMS_ADDRESS;
struct WNF_CELL_DEVICE_INFO_TYPE;

//
// Which capability HasIhvRilCapability asks for: the high word tells the group,
// the low word the bits.
//
enum IHVRILCAPABILITIESMASK : int;

//
// Not used by CellManager beyond passing them on.
//
enum SMS_DATA_ENCODING : int;
enum PROVIDER_SPECIFIC_MESSAGE_CLASS : int;
enum PROVIDER_SPECIFIC_REPLACE_OPTION : int;
enum SmsMessageFormat : int;
enum UICCCALLFORWARDINGSTATUS : int;

//
// The names of the values are those of the value map CanState.
//
enum CANSTATES
{
    CAN_STATE_IDLE = 1,
    CAN_STATE_SCANNING = 2,
    CAN_STATE_SAVING_REGISTRATION_PREFS = 3,
    CAN_STATE_TURNING_OFF = 4,
    CAN_STATE_TURNING_ON = 5,
    CAN_STATE_OFF = 6
};

struct RILSIDNID
{
    DWORD cbSize;
    DWORD dwParams;     // 1: dwSID, 2: dwNID
    DWORD dwSID;
    DWORD dwNID;
};

struct IAvailableOperatorsNotification;
struct ICan;
struct ICanCapabilityChange;
struct ICanContainer;
struct ICanFocusStateChange;
struct ICanInfoCompletion;
struct ICanInternal;
struct ICanRegistrationStateChange;
struct ICanStateChange;
struct ICellManagerArdCallback;
struct ICellular;
struct ICellularCanAvailabilityChange;
struct ICellularEquipmentStateChange;
struct ICellularModem;
struct ICellularModemExistenceChange;
struct ICellularModemExistenceChangeExtension;
struct __declspec(uuid("b718304f-cb6b-4809-b822-242d13a9501f")) ICellularModemInternal;
struct IChangePinCompletion;
struct IClearIdleModeText;
struct ICloseChannelCompletion;
struct ICloseChannelGroupCompletion;
struct IConfiguredLinesChange;
struct IDataAffinityChange;
struct IDeleteAdditionalPhonebookNumberStringCompletion;
struct IDeleteMessageCompletion;
struct IDeletePhonebookEntryCompletion;
struct IEmergencyModeChanges;
struct IEnablePinCompletion;
struct IExchangeAPDUCompletion;
struct IExecutorRFStateChange;
struct IGeolocationRequestNotification;
struct IGetATRCompletion;
struct IGetAllAdditionalPhonebookNumberStringsCompletion;
struct IGetAllEmergencyNumbersCompletion;
struct IGetDMProfileInfoCompletion;
struct IGetDeviceInfoDone;
struct IGetExecutorConfigCompletion;
struct IGetMessageServiceOptionCompletion;
struct IGetMessageStatusCompletion;
struct IGetNAICompletion;
struct IGetOperatorListCompletion;
struct IGetPRLIDCompletion;
struct IGetPSMediaPreferencesCompletion;
struct IGetPersoCheckStateCompletion;
struct IGetPersoDeactivationStateCompletion;
struct IGetPhonebookOptionsCompletion;
struct IGetPhonebookStoreLocationsCompletion;
struct IGetPreferredPLMNCompletion;
struct IGetRFStateExCompletion;
struct IGetRadioConfigurationsCompletion;
struct IGetRecordStatusCompletion;
struct IGetSIDNIDCompletion;
struct IGetServiceProviderNameCompletion;
struct IGetSmscCompletion;
struct IGetSupportedPersoFeaturesCompletion;
struct IGetUICCCallForwardingNumberCompletion;
struct IGetUICCCallForwardingStatusCompletion;
struct IGetUiccToolkitProfileCompletion;
struct IGetVoicemailCountCompletion;
struct IGetVoicemailNumberCompletion;
struct IIMSFailureChange;
struct IIMSHandoverAttemptChange;
struct IIMSIChange;
struct IIMSICompletion;
struct IIMSStatusChange;
struct __declspec(uuid("713ecc74-f1e4-4139-bc22-d4701f6a593a")) ILine;
struct __declspec(uuid("60cb0c50-22e5-4de1-89fb-f389fade7682")) ILineInternal;
struct ILocationChange;
struct IMaximumPhonebookEntriesReadCompletion;
struct IModemOpaqueCommandCompletion;
struct IModemResetStateChanges;
struct INetworkTimeChange;
struct INitzNotification;
struct IOpaqueModemNotifications;
struct IOpenChannelCompletion;
struct IPRLIDChange;
struct IPSMediaPreferencesChangeNotification;
struct IPersoDeactivationCompletion;
struct IPhonebookChanges;
struct IPhonebookEntry;
struct IPinLockStateCompletion;
struct IPositionInfoCompletion;
struct IPowerStateChange;
struct IProvisionStatusNotification;
struct IRadioConfigInUseChange;
struct IRawRegistrationStateChange;
struct IRawSignalStrengthChange;
struct IReadMessageCompletion;
struct IReadPhonebookEntriesCompletion;
struct IReadRecordCompletion;
struct IReceiveMessageCallback;
struct IRegisterForVoicemailNumberChange;
struct IRegistrationPreferencesChange;
struct IRegistrationStatus;
struct ISendSmsMessageCallback;
struct IServiceProviderNameChange;
struct ISetDMProfileInfoCompletion;
struct ISetExecutorConfigCompletion;
struct ISetGeolocationDataCompletion;
struct ISetMessageStatusCompletion;
struct ISetPSMediaPreferencesCompletion;
struct ISetPreferredPLMNCompletion;
struct ISetRFStateCompletion;
struct ISetUICCCallForwardingNumberCompletion;
struct ISetUICCCallForwardingStatusCompletion;
struct ISetVoicemailCountCompletion;
struct ISetVoicemailNumberCompletion;
struct ISignalStrengthChange;
struct ISimpleModemCompletion;
struct ISlot;
struct ISlotChange;
struct ISlotSetPowerCompletion;
struct ISlotStateChange;
struct ISmsMessage;
struct ISmsModel;
struct ISmsModelChange;
struct ISmsModelInternal;
struct ISmsTextMessage;
struct ISmsTextMessageInternal;
struct ISubscriberNumbersChange;
struct ISubscriberNumbersCompletion;
struct ISystemSelectionPreferenceChange;
struct IUICC;
struct IUICCApp;
struct IUICCAppChange;
struct IUICCAppFileChange;
struct IUICCAppPersoStateChange;
struct IUICCAppPinStateChange;
struct IUICCChange;
struct IUICCGetServiceStateCompletion;
struct IUICCSMSStorageStatusChange;
struct IUICCServiceLockCompletion;
struct IUICCSetServiceStateCompletion;
struct IUICCToolkitCommandReceived;
struct IUiccFriendlyNameChange;
struct IUiccServiceProviderNameChange;
struct IUnblockPinCompletion;
struct IUnlockPinCompletion;
struct IWnfNotifiable;
struct IWriteAdditionalPhonebookNumberStringCompletion;
struct IWriteMessageCompletion;
struct IWritePhonebookEntryCompletion;
struct IWriteRecordCompletion;

struct ICanCapabilityChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnSupportedSystemTypesChange(ULONG, ICan*) = 0;
};

struct ICanContainer : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnExecutorConfigChanged(std::vector<CComPtr<ILine>> const&, CellModemCommandData*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCan(ICan**) = 0;
    virtual HRESULT STDMETHODCALLTYPE SaveRegistrationPreferences(RILSYSTEMSELECTIONPREFS_V2 const*, RILSETSYSTEMSELECTIONPREFSFLAG, bool, bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE EnforceDoNotStayInManualSelectionMode(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetExecutorPowerState(bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetExecutorPowerState(bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE ScanForAvailableOperators(RILSYSTEMTYPE) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetConfiguredLines(std::vector<CComPtr<ILine>>&) = 0;
    virtual HRESULT STDMETHODCALLTYPE CancelScanForAvailableOperators(void) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnModemPowerState(MODEMPOWERSTATE) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForSmsModelChanges(void) = 0;
    virtual HRESULT STDMETHODCALLTYPE AvoidCDMASystem(RILCDMAAVOIDANCEREQUESTYPE) = 0;
    virtual HRESULT STDMETHODCALLTYPE ShouldConfigureLines(std::vector<CComPtr<ILine>> const&, bool*) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnDataSuspensionChanged(BOOL) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetCurrentDataRoamingState(CellularDataRoamingSetting) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentDataRoamingState(CellularDataRoamingSetting*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetIntendedDataRoamingStateOnWwanReady(CellularDataRoamingSetting*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetIntendedDataRoamingStateOnWwanReady(CellularDataRoamingSetting*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SavePSMediaPreferences(CELLULAR_PS_MEDIA_CONFIGURATION const*, ULONG, CellularPSMediaConfigurationSetter) = 0;
    virtual HRESULT STDMETHODCALLTYPE Inform2GSettingsChanges(void) = 0;
    virtual HRESULT STDMETHODCALLTYPE SavePendingPSMediaPreferences(bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE ApplyPSMediaPreferences(void) = 0;
    virtual HRESULT STDMETHODCALLTYPE ReloadMVSetting(bool) = 0;
    virtual HRESULT STDMETHODCALLTYPE UpdateRegistrationStatusFromPS(RILREGSTATUSINFO*, ULONG) = 0;
};

struct ICanInfoCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnGetInfoCompletion(HRESULT, PCWSTR, LONG64) = 0;
};

struct ICan : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetId(GUID*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetModemId(GUID*) = 0;
    virtual HRESULT STDMETHODCALLTYPE HasIhvRilCapability(IHVRILCAPABILITIESMASK, BOOL*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SaveRegistrationPreferences(RILSYSTEMSELECTIONPREFS_V2*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForRegistrationChanges(ICanRegistrationStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForRegistrationChanges(ICanRegistrationStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForRegistrationPreferenceChanges(IRegistrationPreferencesChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForRegistrationPreferenceChanges(IRegistrationPreferencesChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForConfiguredLinesChanges(IConfiguredLinesChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForConfiguredLinesChanges(IConfiguredLinesChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForCanStateChanges(ICanStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForCanStateChanges(ICanStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE ScanAvailableOperators(RILSYSTEMTYPE) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForAvailableNetworks(IAvailableOperatorsNotification*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnRegisterForAvailableOperators(IAvailableOperatorsNotification*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDMProfileConfigInfo(IGetDMProfileInfoCompletion*, RILDMCONFIGINFOITEM, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDMProfileConfigInfo(ISetDMProfileInfoCompletion*, RILDMCONFIGINFOITEM, RILDMCONFIGINFOVALUE const*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPSMediaPreferences(IGetPSMediaPreferencesCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SavePSMediaPreferences(CELLULAR_PS_MEDIA_CONFIGURATION*, ULONG, CellularPSMediaConfigurationSetter) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForSignalStrengthChanges(ISignalStrengthChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForSignalStrengthChanges(ISignalStrengthChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE QueryService(REFIID, REFIID, void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterforCapabilitiesChanges(ICanCapabilityChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForCapabilityChanges(ICanCapabilityChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetInfo(RILDEVICEINFORMATION, ICanInfoCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForLocationChanges(ILocationChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForLocationChanges(ILocationChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPositionInfo(IPositionInfoCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForNetworkTime(INetworkTimeChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForNetworkTime(INetworkTimeChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForSmsModelChanges(ISmsModelChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForSmsModelChanges(ISmsModelChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetExecutorIndex(ULONG*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPowerStatus(BOOL, PowerStateChangeReason) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForIMSStatusChanges(IIMSStatusChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForIMSStatusChanges(IIMSStatusChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SwitchToNextCDMANetwork(RILCDMAAVOIDANCEREQUESTYPE) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForIMSHandoverAttemptChanges(IIMSHandoverAttemptChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForIMSHandoverAttemptChanges(IIMSHandoverAttemptChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForIMSFailureChanges(IIMSFailureChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForIMSFailureChanges(IIMSFailureChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForPSMediaPreferencesChanges(IPSMediaPreferencesChangeNotification*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForPSMediaPreferencesChanges(IPSMediaPreferencesChangeNotification*) = 0;
    virtual HRESULT STDMETHODCALLTYPE Get2GSupportSettings(BOOL*, BOOL*) = 0;
    virtual HRESULT STDMETHODCALLTYPE Inform2GSettingsChanges(void) = 0;
};

struct __declspec(uuid("58a80502-5e4e-41bc-8493-12dfbd4a00d4")) ICanInternal : public ICan
{
    virtual HRESULT STDMETHODCALLTYPE GetOperatorList(IGetOperatorListCompletion*, RILSYSTEMTYPE, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE CancelGetOperatorList(ISimpleModemCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetExecutorConfig(ISetExecutorConfigCompletion*, RILEXECUTORCONFIG*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetExecutorConfig(IGetExecutorConfigCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetSystemSelectionPreferences(ISimpleModemCompletion*, RILSYSTEMSELECTIONPREFS_V2 const*, RILSETSYSTEMSELECTIONPREFSFLAG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSystemSelectionPreferences(ISystemSelectionPreferenceChange*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForSystemSelectionPreferences(ISystemSelectionPreferenceChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForSystemSelectionPreferences(ISystemSelectionPreferenceChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForNitzNotifications(INitzNotification*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForNitzNotifications(INitzNotification*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForProvisionStatusNotifications(IProvisionStatusNotification*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForProvisionStatusNotifications(IProvisionStatusNotification*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetExecutorRFState(ISimpleModemCompletion*, BOOL, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForExecutorRFStateChanges(IExecutorRFStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForExecutorRFStateChanges(IExecutorRFStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetRawRegistrationStatus(IRawRegistrationStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForRawRegistrationChanges(IRawRegistrationStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForRawRegistrationChanges(IRawRegistrationStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForRawSignalStrengthChanges(IRawSignalStrengthChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForRawSignalStrengthChanges(IRawSignalStrengthChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE AvoidCDMASystem(ISimpleModemCompletion*, RILCDMAAVOIDANCEREQUESTYPE, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPSMediaPreferences(ISetPSMediaPreferencesCompletion*, RILPSMEDIACONFIGURATION const*, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForGeolocationRequestNotification(IGeolocationRequestNotification*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForGeolocationRequestNotification(IGeolocationRequestNotification*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetGeolocationData(ISetGeolocationDataCompletion*, RILSETGEOLOCATIONDATAPARAMS const*) = 0;
    virtual HRESULT STDMETHODCALLTYPE IsThisPrimaryCanForInternetData(BOOL*) = 0;
};

struct ICanRegistrationStateChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnRegistrationStatusChanged(IRegistrationStatus**, ULONG, ICan*) = 0;
};

struct ICanStateChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnCanStateChange(CANSTATES, ICan*) = 0;
};

struct ICellManagerArdCallback : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnUiDismissed(CellManagerArdType, LONG64, CellManagerUiDismissInfo*) = 0;
};

struct __declspec(uuid("bc5d649c-7dd5-4fee-bbc2-b80d73abed98")) ICellular : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE RegisterForModemExistenceChanges(ICellularModemExistenceChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForModemExistenceChanges(ICellularModemExistenceChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE Destroy(void) = 0;
    virtual HRESULT STDMETHODCALLTYPE WaitForDestroyCompletion(void) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAllEmergencyNumbers(IGetAllEmergencyNumbersCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForEmergencyModeChanges(IEmergencyModeChanges*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForEmergencyModeChanges(IEmergencyModeChanges*) = 0;
    virtual HRESULT STDMETHODCALLTYPE ExitEmergencyMode(ISimpleModemCompletion*, LONG64) = 0;
};

struct ICellularCanAvailabilityChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnCanAdded(ICan*, ICellularModem*) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnCanRemoved(ICan*, ICellularModem*) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnCanDone(ICellularModem*) = 0;
};

struct ICellularEquipmentStateChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnEquipmentStateChange(RILEQUIPMENTSTATE) = 0;
};

struct ICellularModemExistenceChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnModemAdded(ICellularModem*) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnModemRemoved(ICellularModem*) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnModemExistenceDone(void) = 0;
    virtual HRESULT STDMETHODCALLTYPE NonBlockingSetPowerStateForAllModems(MODEMPOWERSTATE, PowerStateChangeReason) = 0;
};

struct ICellularModemExistenceChangeExtension : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnModemShuttingDown(ICellularModem*) = 0;
};

struct ICellularModem : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetId(GUID*) = 0;
    virtual HRESULT STDMETHODCALLTYPE HasIhvRilCapability(IHVRILCAPABILITIESMASK, BOOL*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForCanAvailabilityChanges(ICellularCanAvailabilityChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForCanAvailabilityChanges(ICellularCanAvailabilityChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForPowerStateChanges(IPowerStateChange*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForPowerStateChanges(IPowerStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPowerState(MODEMPOWERSTATE, PowerStateChangeReason) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForDataAffinityChanges(IDataAffinityChange*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForDataAffinityChanges(IDataAffinityChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetLocationUpdateFilterOverride(BOOL) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForSlotChanges(ISlotChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForSlotChanges(ISlotChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetModemIndex(ULONG*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPersoDeactivationState(IGetPersoDeactivationStateCompletion*, RILPERSOFEATURE, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE DeactivatePersoLockOnFeature(IPersoDeactivationCompletion*, RILPERSOFEATURE, PCSTR, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSupportedPersoFeatures(IGetSupportedPersoFeaturesCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SendModemOpaqueCommand(IModemOpaqueCommandCompletion*, BYTE*, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForOpaqueModemNotifications(IOpaqueModemNotifications*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnRegisterForOpaqueModemNotifications(IOpaqueModemNotifications*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetRFState(ISetRFStateCompletion*, RILRFSTATE*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetRFState(IGetRFStateExCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForRadioConfigInUseChanges(IRadioConfigInUseChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForRadioConfigInUseChanges(IRadioConfigInUseChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDataAffinityForSlot(ISlot*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForCanFocusStateChanges(ICanFocusStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForCanFocusStateChanges(ICanFocusStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetCanFocus(ISimpleModemCompletion*, ICan**, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE ResetModem(ISimpleModemCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForModemResetStateChanges(IModemResetStateChanges*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForModemResetStateChanges(IModemResetStateChanges*) = 0;
};

struct __declspec(uuid("b718304f-cb6b-4809-b822-242d13a9501f")) ICellularModemInternal : public ICellularModem
{
    virtual HRESULT STDMETHODCALLTYPE Initialize(ULONG) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetEquipmentState(RILEQUIPMENTSTATE, ISimpleModemCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetEquipmentState(ICellularEquipmentStateChange*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForEquipmentStateChanges(ICellularEquipmentStateChange*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForEquipmentStateChanges(ICellularEquipmentStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE WatchUiccFileChange(void) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetNotificationFilterState(ULONG, ULONG) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForClearIdleModeText(IClearIdleModeText*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForClearIdleModeText(IClearIdleModeText*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetRadioConfigurations(IGetRadioConfigurationsCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE Destroy(void) = 0;
};

struct IChangePinCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnChangePinCompletion(HRESULT, LONG64) = 0;
};

struct IConfiguredLinesChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnConfiguredLinesChange(ILine**, ULONG, ICan*) = 0;
};

struct IEmergencyModeChanges : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnEmergencyModeChanged(ICan*, BOOL) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnEmergencyNumberListChanged(RILEMERGENCYNUMBERSLIST*, ULONG) = 0;
};

struct IEnablePinCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnEnablePinCompletion(HRESULT, LONG64) = 0;
};

struct IExecutorRFStateChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnExecutorRFStateChanged(BOOL, ICan*) = 0;
};

struct IGeolocationRequestNotification : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnGeolocationRequest(RILREQUESTGEOLOCATIONDATA const*) = 0;
};

struct IGetATRCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnGetATRCompletion(HRESULT, RILUICCATRINFO*, LONG64) = 0;
};

struct IGetAllEmergencyNumbersCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnGetAllEmergencyNumbersCompletion(HRESULT, RILEMERGENCYNUMBERSLIST*, ULONG, LONG64) = 0;
};

struct IGetDMProfileInfoCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnGetDMProfileConfigCompletion(HRESULT, RILDMCONFIGINFOVALUE*, LONG64) = 0;
};

struct IGetDeviceInfoDone : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnGetDeviceInfoDone(HRESULT, WNF_CELL_DEVICE_INFO_TYPE const*, void*) = 0;
};

struct IGetOperatorListCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnAvailableOperatorList(HRESULT, RILOPERATORINFO*, ULONG, LONG64) = 0;
};

struct IGetPRLIDCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnGetPRLIDCompletion(HRESULT, ULONG, LONG64) = 0;
};

struct IGetPSMediaPreferencesCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnGetPSMediaPreferencesCompletion(HRESULT, RILPSMEDIACONFIGURATIONSET*, LONG64) = 0;
};

struct IGetPersoCheckStateCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnGetPersoCheckStateCompletion(HRESULT, ULONG, RILUICCAPPPERSOCHECKSTATUSSTATE, LONG64) = 0;
};

struct IGetPersoDeactivationStateCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnGetPersoDeactivationStateCompletion(HRESULT, RILPERSODEACTIVATIONSTATE*, LONG64) = 0;
};

struct IGetPhonebookOptionsCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnGetPhonebookOptionsCompletion(HRESULT, RILPHONEBOOKINFO*, ULONG, LONG64) = 0;
};

struct IGetRecordStatusCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnGetRecordStatusCompletion(HRESULT, RILUICCRECORDSTATUS*, ULONG, LONG64) = 0;
};

struct IGetSIDNIDCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnGetSIDNIDCompletion(HRESULT, RILSIDNID *, LONG64) = 0;
};

struct IGetServiceProviderNameCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnGetServiceProviderNameCompletion(HRESULT, PWSTR, ULONG, LONG64) = 0;
};

struct IGetSupportedPersoFeaturesCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnGetSupportedPersoFeaturesCompletion(HRESULT, ULONG, LONG64) = 0;
};

struct IGetVoicemailNumberCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnGetVoicemailNumberCompletion(HRESULT, RILADDRESS*, LONG64) = 0;
};

struct IIMSFailureChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnIMSFailureChanged(RILIMSFAILURE*, ICan*) = 0;
};

struct IIMSIChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnIMSIChange(RILIMSI*, IUICCApp*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnIMSIInvalid(IUICCApp*, LONG64) = 0;
};

struct IIMSICompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnGetIMSICompletion(HRESULT, RILIMSI* const, LONG64) = 0;
};

struct IIMSStatusChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnIMSStatusChanged(RILIMSSTATUS_V4*, ICan*) = 0;
};

struct __declspec(uuid("713ecc74-f1e4-4139-bc22-d4701f6a593a")) ILine : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetModemId(GUID*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSlotIndex(ULONG*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetId(BYTE*, ULONG*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAppId(BYTE*, ULONG*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUiccId(BYTE*, ULONG*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUiccAppHandle(ULONG*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetType(RILUICCAPPTYPE*) = 0;
    virtual HRESULT STDMETHODCALLTYPE HasIhvRilCapability(IHVRILCAPABILITIESMASK, BOOL*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPinLockState(IPinLockStateCompletion*, RILUICCKEYREF, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUICCServiceLock(IUICCServiceLockCompletion*, RILUICCSERVICESERVICE, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnlockPin(IUnlockPinCompletion*, RILUICCKEYREF, PCSTR, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetEnablePin(IEnablePinCompletion*, RILUICCKEYREF, PCSTR, BOOL, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnblockPin(IUnblockPinCompletion*, RILUICCKEYREF, PCSTR, PCSTR, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE ChangePin(IChangePinCompletion*, RILUICCKEYREF, PCSTR, PCSTR, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForDataChanges(IUICCAppChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForDataChanges(IUICCAppChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForPinStateChange(IUICCAppPinStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForPinStateChange(IUICCAppPinStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForPersoStateChange(IUICCAppPersoStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForPersoStateChange(IUICCAppPersoStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetRecordStatus(IGetRecordStatusCompletion*, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE ReadRecord(IReadRecordCompletion*, ULONG, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE WriteRecord(IWriteRecordCompletion*, ULONG, ULONG, unsigned PCSTR, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetRecordStatusOnFilePath(IGetRecordStatusCompletion*, PCWSTR, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE ReadRecordOnFilePath(IReadRecordCompletion*, PCWSTR, ULONG, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE WriteRecordOnFilePath(IWriteRecordCompletion*, PCWSTR, ULONG, ULONG, unsigned PCSTR, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPersoCheckState(IGetPersoCheckStateCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForFileDataChangeNotification(IUICCAppFileChange*, ULONG) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForFileDataChangeNotification(IUICCAppFileChange*, ULONG) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUICCServiceState(IUICCGetServiceStateCompletion*, RILUICCSERVICESERVICE, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetUICCServiceState(IUICCSetServiceStateCompletion*, RILUICCSERVICESERVICE, RILUICCLOCKCREDENTIAL*, BOOL, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPreferredPLMN(IGetPreferredPLMNCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPreferredPLMN(ISetPreferredPLMNCompletion*, RILOPERATORNAMES*, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForPhonebookChanges(IPhonebookChanges*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForPhonebookChanges(IPhonebookChanges*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMaximumPhonebookEntriesRead(IMaximumPhonebookEntriesReadCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPhonebookStoreLocations(IGetPhonebookStoreLocationsCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE ReadPhonebookEntries(IReadPhonebookEntriesCompletion*, RILPHONEENTRYSTORELOCATION, ULONG, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreatePhonebookEntry(IPhonebookEntry**) = 0;
    virtual HRESULT STDMETHODCALLTYPE WritePhonebookEntry(IWritePhonebookEntryCompletion*, RILPHONEENTRYSTORELOCATION, IPhonebookEntry*, RILUICCLOCKCREDENTIAL*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE DeletePhonebookEntry(IDeletePhonebookEntryCompletion*, RILPHONEENTRYSTORELOCATION, ULONG, RILUICCLOCKCREDENTIAL*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPhonebookOptions(IGetPhonebookOptionsCompletion*, RILPHONEENTRYSTORELOCATION, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAllAdditionalPhonebookNumberStrings(IGetAllAdditionalPhonebookNumberStringsCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE WriteAdditionalPhonebookNumberString(IWriteAdditionalPhonebookNumberStringCompletion*, RILPHONEBOOKADDITIONALNUMBERSTRING*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE DeleteAdditionalPhonebookNumberString(IDeleteAdditionalPhonebookNumberStringCompletion*, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetIMSI(IIMSICompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSIDNID(IGetSIDNIDCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSubscriberNumbers(ISubscriberNumbersCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetVoicemailNumber(IGetVoicemailNumberCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetVoicemailNumber(ISetVoicemailNumberCompletion*, RILADDRESS*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetMessageStatus(ISetMessageStatusCompletion*, ULONG, RILMESSAGESTATUS, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMessageStatus(IGetMessageStatusCompletion*, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMessageServiceOptions(IGetMessageServiceOptionCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE ReadMessage(IReadMessageCompletion*, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE WriteMessage(IWriteMessageCompletion*, RILMESSAGE*, RILMESSAGESTATUS, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE DeleteMessage(IDeleteMessageCompletion*, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetVoicemailCount(IGetVoicemailCountCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetVoicemailCount(ISetVoicemailCountCompletion*, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPRLID(IGetPRLIDCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetNAI(IGetNAICompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForSMSStorageStatusChanges(IUICCSMSStorageStatusChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForSMSStorageStatusChanges(IUICCSMSStorageStatusChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForIMSIChange(IIMSIChange*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForIMSIChange(IIMSIChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForSubscriberNumbersChange(ISubscriberNumbersChange*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForSubscriberNumbersChange(ISubscriberNumbersChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForPRLIDChange(IPRLIDChange*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForPRLIDChange(IPRLIDChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForVoicemailNumberChange(IRegisterForVoicemailNumberChange*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForVoicemailNumberChange(IRegisterForVoicemailNumberChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetUICCCallForwardingStatus(ISetUICCCallForwardingStatusCompletion*, UICCCALLFORWARDINGSTATUS, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUICCCallForwardingStatus(IGetUICCCallForwardingStatusCompletion*, LONG64) = 0;
};

struct __declspec(uuid("60cb0c50-22e5-4de1-89fb-f389fade7682")) ILineInternal : public ILine
{
    virtual HRESULT STDMETHODCALLTYPE SetUICCCallForwardingNumber(ISetUICCCallForwardingNumberCompletion*, RILADDRESS*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUICCCallForwardingNumber(IGetUICCCallForwardingNumberCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetServiceProviderName(IGetServiceProviderNameCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForServiceProviderNameChanges(IServiceProviderNameChange*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForServiceProviderNameChanges(IServiceProviderNameChange*) = 0;
};

struct IModemOpaqueCommandCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnModemOpaqueCommandCompletion(HRESULT, BYTE*, ULONG, LONG64) = 0;
};

struct IModemResetStateChanges : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnModemResetStateChanged(RILMODEMRESETSTATE) = 0;
};

struct INitzNotification : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnNitzNotification(RILNITZINFO_V2*, ICan*) = 0;
};

struct IPRLIDChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnPRLIDChange(HRESULT, ULONG, LONG64) = 0;
};

struct IPersoDeactivationCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnPersoDeactivationCompletion(HRESULT, RILPERSODEACTIVATIONSTATE*, LONG64) = 0;
};

struct IPinLockStateCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnGetPinLockStateCompletion(HRESULT, RILUICCLOCKSTATE*, ULONG, LONG64) = 0;
};

struct IPositionInfoCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnGetPositionInfoCompletion(HRESULT, RILPOSITIONINFO_V2*, LONG64) = 0;
};

struct IPowerStateChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnPowerStateChange(MODEMPOWERSTATE, LONG64) = 0;
};

struct IProvisionStatusNotification : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnProvisionStatusNotification(RILPROVISIONSTATUS*, ICan*) = 0;
};

struct IRadioConfigInUseChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnRadioConfigInUseChanged(RILRADIOCONFIGURATION*) = 0;
};

struct IRawRegistrationStateChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnRawRegistrationStatusChange(RILREGSTATUSINFO*, ULONG) = 0;
};

struct IRawSignalStrengthChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnRawSignalStrengthChange(RILSIGNALQUALITY*, ULONG) = 0;
};

struct IReadMessageCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnReadMessageCompletion(HRESULT, RILMESSAGE*, ULONG, LONG64) = 0;
};

struct IReadRecordCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnReadRecordCompletion(HRESULT, BYTE*, ULONG, LONG64) = 0;
};

struct IReceiveMessageCallback : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE HandleNewMessage(ISmsMessage*, LONG64) = 0;
};

struct IRegisterForVoicemailNumberChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnVoicemailNumberChange(HRESULT, RILADDRESS*, IUICCApp*, LONG64) = 0;
};

struct ISetDMProfileInfoCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnSetDMProfileConfigCompletion(HRESULT, LONG64) = 0;
};

struct ISetExecutorConfigCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnSetExecutorConfigCompletion(ULONG, RILEXECUTORCONFIG*, LONG64) = 0;
};

struct ISetPSMediaPreferencesCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnSetPSMediaPreferencesCompletion(HRESULT, RILPSMEDIACONFIGURATIONSET*, LONG64) = 0;
};

struct ISetVoicemailNumberCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnSetVoicemailNumberCompletion(HRESULT, LONG64) = 0;
};

struct ISimpleModemCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnFinished(HRESULT, LONG64) = 0;
};

struct ISlot : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetModemId(GUID*) = 0;
    virtual HRESULT STDMETHODCALLTYPE HasIhvRilCapability(IHVRILCAPABILITIESMASK, BOOL*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPowerState(BOOL, ISlotSetPowerCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSlotIndex(ULONG*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForChanges(ISlotStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForChanges(ISlotStateChange*) = 0;
};

struct ISlotChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnSlotAdded(ISlot*, ICellularModem*) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnSlotRemoved(ISlot*, ICellularModem*) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnSlotExistenceDone(ICellularModem*) = 0;
};

struct ISlotSetPowerCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnSlotSetPowerCompletion(HRESULT, LONG64) = 0;
};

struct ISlotStateChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnSlotStateChanged(RILUICCSLOTSTATE, ISlot*) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnUICCAdded(IUICC*, ISlot*) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnUICCRemoved(IUICC*, ISlot*) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnFirstSnapshotDone(ISlot*) = 0;
};

struct ISmsModelChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnSmsModelAdded(ISmsModel*, ICan*) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnSmsModelRemoved(ISmsModel*, ICan*) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnSmsModelFetchDone(ICan*) = 0;
};

struct ISmsModel : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE HasIhvRilCapability(IHVRILCAPABILITIESMASK, BOOL*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSmsc(IGetSmscCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetSmsc(ISimpleModemCompletion*, SMS_ADDRESS*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetMsgMemoryStatus(ISimpleModemCompletion*, BOOL, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE QueryService(REFIID, REFIID, void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForSmsReadyStatus(ISimpleModemCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetLine(ILine**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetIccIdString(PWSTR, ULONG*) = 0;
};

struct ISmsModelInternal : public ISmsModel
{
};

struct ISmsTextMessage : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetLine(ILine**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUiccAppId(BYTE*, ULONG) = 0;
    virtual HRESULT STDMETHODCALLTYPE Acknowledge(void) = 0;
    virtual HRESULT STDMETHODCALLTYPE SendMessageW(ISendSmsMessageCallback*, LONG64, ULONG) = 0;
    virtual HRESULT STDMETHODCALLTYPE CalculateMessageFragments(PWSTR, ULONG*, ULONG*, ULONG*, ULONG*, ULONG*, ULONG*, SMS_DATA_ENCODING*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetNetworkReceiveTime(_SYSTEMTIME*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMsgID(ULONG*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDestinationAddress(SMS_ADDRESS*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetCallbackAddress(SMS_ADDRESS*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetMessageBody(PWSTR) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSenderAddress(SMS_ADDRESS*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMessageBody(PWSTR*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMessageClass(PROVIDER_SPECIFIC_MESSAGE_CLASS*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMessageReplaceOption(PROVIDER_SPECIFIC_REPLACE_OPTION*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeliveryNotification(BOOL) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUICCIndex(ULONG*) = 0;
    virtual HRESULT STDMETHODCALLTYPE IsUICCMessage(BOOL*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCallbackAddress(SMS_ADDRESS*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMesageFormat(SmsMessageFormat*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetEncoding(SMS_DATA_ENCODING*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetEncoding(SMS_DATA_ENCODING) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProtocolId(ULONG*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProtocolId(ULONG) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetTeleserviceId(ULONG*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetTeleserviceId(ULONG) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetAttemptCount(ULONG) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetBinaryMessageBody(BYTE*, ULONG) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPortNumber(ULONG) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUICCIndexList(ULONG*, ULONG*) = 0;
};

struct ISmsTextMessageInternal : public ISmsTextMessage
{
};

struct ISubscriberNumbersChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnSubscriberNumbersChange(HRESULT, RILUICCSUBSCRIBERNUMBERS*, IUICCApp*, LONG64) = 0;
};

struct ISubscriberNumbersCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnGetSubscriberNumbersCompletion(HRESULT, RILUICCSUBSCRIBERNUMBERS*, ULONG, LONG64) = 0;
};

struct ISystemSelectionPreferenceChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnSystemSelectionPreferenceChanged(RILSYSTEMSELECTIONPREFS_V2*, ICan*) = 0;
};

struct IUICC : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetModemId(GUID*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSlotIndex(ULONG*) = 0;
    virtual HRESULT STDMETHODCALLTYPE HasIhvRilCapability(IHVRILCAPABILITIESMASK, BOOL*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForChanges(IUICCChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForChanges(IUICCChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterToolkitService(ISimpleModemCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetToolkitProfile(ISimpleModemCompletion*, RILUICCTOOLKITPROFILE*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetToolkitProfile(IGetUiccToolkitProfileCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetATR(IGetATRCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE OpenChannel(IOpenChannelCompletion*, ULONG, BYTE*, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE CloseChannel(ICloseChannelCompletion*, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE CloseChannelGroup(ICloseChannelGroupCompletion*, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE ExchangeAPDU(IExchangeAPDUCompletion*, ULONG, BYTE*, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SendToolkitCmdResponse(ISimpleModemCompletion*, BYTE*, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SendToolkitEnvelope(ISimpleModemCompletion*, BYTE*, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForToolkitCommand(IUICCToolkitCommandReceived*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForToolkitCommand(IUICCToolkitCommandReceived*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetFriendlyName(PCWSTR) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForFriendlyNameChanges(IUiccFriendlyNameChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForFriendlyNameChanges(IUiccFriendlyNameChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForServiceProviderNameChanges(IUiccServiceProviderNameChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForServiceProviderNameChanges(IUiccServiceProviderNameChange*) = 0;
};

struct IUICCApp : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetModemId(GUID*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSlotIndex(ULONG*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetId(BYTE*, ULONG*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAppId(BYTE*, ULONG*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUiccId(BYTE*, ULONG*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUiccAppHandle(ULONG*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetType(RILUICCAPPTYPE*) = 0;
    virtual HRESULT STDMETHODCALLTYPE HasIhvRilCapability(IHVRILCAPABILITIESMASK, BOOL*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPinLockState(IPinLockStateCompletion*, RILUICCKEYREF, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUICCServiceLock(IUICCServiceLockCompletion*, RILUICCSERVICESERVICE, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnlockPin(IUnlockPinCompletion*, RILUICCKEYREF, PCSTR, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetEnablePin(IEnablePinCompletion*, RILUICCKEYREF, PCSTR, BOOL, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnblockPin(IUnblockPinCompletion*, RILUICCKEYREF, PCSTR, PCSTR, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE ChangePin(IChangePinCompletion*, RILUICCKEYREF, PCSTR, PCSTR, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForDataChanges(IUICCAppChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForDataChanges(IUICCAppChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForPinStateChange(IUICCAppPinStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForPinStateChange(IUICCAppPinStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForPersoStateChange(IUICCAppPersoStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForPersoStateChange(IUICCAppPersoStateChange*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetRecordStatus(IGetRecordStatusCompletion*, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE ReadRecord(IReadRecordCompletion*, ULONG, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE WriteRecord(IWriteRecordCompletion*, ULONG, ULONG, unsigned PCSTR, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetRecordStatusOnFilePath(IGetRecordStatusCompletion*, PCWSTR, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE ReadRecordOnFilePath(IReadRecordCompletion*, PCWSTR, ULONG, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE WriteRecordOnFilePath(IWriteRecordCompletion*, PCWSTR, ULONG, ULONG, unsigned PCSTR, ULONG, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPersoCheckState(IGetPersoCheckStateCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterForFileDataChangeNotification(IUICCAppFileChange*, ULONG) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForFileDataChangeNotification(IUICCAppFileChange*, ULONG) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUICCServiceState(IUICCGetServiceStateCompletion*, RILUICCSERVICESERVICE, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetUICCServiceState(IUICCSetServiceStateCompletion*, RILUICCSERVICESERVICE, RILUICCLOCKCREDENTIAL*, BOOL, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPreferredPLMN(IGetPreferredPLMNCompletion*, LONG64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPreferredPLMN(ISetPreferredPLMNCompletion*, RILOPERATORNAMES*, ULONG, LONG64) = 0;
};

struct IUICCAppChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnUICCAppDataChange(ULONG, IUICCApp*) = 0;
};

struct IUICCAppFileChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnUICCFileDataChange(ULONG, IUICCApp*) = 0;
};

struct IUICCAppPersoStateChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnUICCPersoCheckStatusChange(RILUICCAPPPERSOCHECKSTATUS*, IUICCApp*) = 0;
};

struct IUICCAppPinStateChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnUICCPinLockStateChange(RILUICCLOCKSTATE*, IUICCApp*) = 0;
};

struct IUICCChange : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE UICCIccID(BYTE*, ULONG, IUICC*) = 0;
    virtual HRESULT STDMETHODCALLTYPE IsVirtualCardFlag(BOOL, IUICC*) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnUICCAppAdded(IUICCApp*, IUICC*) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnUICCAppRemoved(IUICCApp*, IUICC*) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnUICCAppFetchDone(IUICC*) = 0;
};

struct IUnblockPinCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnUnblockPinCompletion(HRESULT, LONG64) = 0;
};

struct IUnlockPinCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnUnlockPinCompletion(HRESULT, LONG64) = 0;
};

struct IWnfNotifiable : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnWnfNotification(WNF_STATE_NAME, void const*, ULONG) = 0;
};
