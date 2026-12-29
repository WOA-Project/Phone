/*++

Module Name:

    CanContainer.h

Abstract:

    An executor of the modem (CAN): registration, lines, signal and the states
    published for them.

--*/

#pragma once

#include "MediaPrompt.h"
#include "ProvisionStatusUIHelper.h"
#include "RoamingFilter.h"
#include "Settings.h"
#include "SuffixFilter.h"


//
// Gives the SMS of a model that no other provider takes. Part of CellularAPI.dll.
//
struct __declspec(uuid("da823914-7a42-4cef-b8fc-6b4ca5bb45c1")) ISmsAppProvider : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE RegisterForIncomingMessages(
        IReceiveMessageCallback *callback,
        LONG64 context,
        PWSTR name,
        ISimpleModemCompletion *completion,
        LONG64 completionContext) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterForIncomingMessages(void) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPortNumbers(ULONG *portNumbers, ULONG count) = 0;
    virtual HRESULT STDMETHODCALLTYPE AcceptAllMessages(BOOL acceptAll) = 0;
};

//
// {163b2022-bc88-47e1-8cb7-19cc11239033}
//
extern "C" __declspec(selectany) const GUID SID_PROVIDERMODEL =
    {0x163b2022, 0xbc88, 0x47e1, {0x8c, 0xb7, 0x19, 0xcc, 0x11, 0x23, 0x90, 0x33}};

//
// The states of an executor.
//
struct CanWnfStates
{
    CanWnfStates();
    ~CanWnfStates();

    std::unique_ptr<CWnfPublisher<WNF_CELL_CAN_CONFIG_TYPE>> m_canConfig;                               // 0x00
    std::unique_ptr<CWnfPublisher<ULONG>> m_signalStrengthBars;                                         // 0x08
    std::unique_ptr<CWnfPublisher<WNF_CELL_SIGNAL_STRENGTH_DETAILS_TYPE>> m_signalStrengthDetails;      // 0x10
    std::unique_ptr<CWnfPublisher<ULONG>> m_systemType;                                                 // 0x18
    std::unique_ptr<CWnfPublisher<WNF_CELL_OPERATOR_NAME_TYPE>> m_operatorName;                         // 0x20
    std::unique_ptr<CWnfPublisher<RILREGSTAT>> m_registrationStatus;                                    // 0x28
    std::unique_ptr<CWnfPublisher<WNF_CELL_REGISTRATION_STATUS_DETAILS_TYPE>> m_registrationStatusDetails; // 0x30
    std::unique_ptr<CWnfPublisher<CELLNITZINFO>> m_networkTime;                                         // 0x38
    std::unique_ptr<CWnfPublisher<WNF_CELL_OPERATOR_LIST_TYPE>> m_availableOperators;                   // 0x40
    std::unique_ptr<CWnfPublisher<WNF_CELL_CDMA_ACTIVATION_TYPE>> m_cdmaActivation;                     // 0x48
    std::unique_ptr<CWnfPublisher<WNF_CELL_DEVICE_INFO_TYPE>> m_deviceInfo;                             // 0x50
    std::unique_ptr<CWnfPublisher<WNF_CELL_IMSI_TYPE>> m_imsi;                                          // 0x58
    std::unique_ptr<CWnfPublisher<WNF_CELL_PHONE_NUMBER_TYPE>> m_phoneNumber;                           // 0x60
    std::unique_ptr<CWnfPublisher<WNF_CELL_PHONE_NUMBER_TYPE>> m_voicemailNumber;                       // 0x68
    std::unique_ptr<CWnfPublisher<WNF_CELL_CAN_CONFIGURATION_TYPE>> m_configuredLines;                  // 0x70
    std::unique_ptr<CWnfPublisher<WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2>> m_registrationPreferences; // 0x78
    std::unique_ptr<CWnfPublisher<ULONG>> m_canState;                                                   // 0x80: CANSTATES
    std::unique_ptr<CWnfPublisher<ULONG>> m_supportedSystemTypes;                                       // 0x88
    std::unique_ptr<CWnfPublisher<WNF_CELL_PERSO_STATUS_TYPE>> m_persoStatus;                           // 0x90
    std::unique_ptr<CWnfPublisher<WNF_CELL_HOME_OPERATOR_INFO_TYPE>> m_homeOperator;                    // 0x98
    std::unique_ptr<CWnfPublisher<ULONG>> m_homePrlId;                                                  // 0xA0
    std::unique_ptr<CWnfPublisher<WNF_CELL_IMS_STATUS_TYPE>> m_imsStatus;                               // 0xA8
    std::unique_ptr<CWnfPublisher<WNF_CELL_PS_MEDIA_PREFERENCES_TYPE>> m_psMediaPreferences;            // 0xB0
    std::unique_ptr<CWnfPublisher<WNF_CELL_WIFI_CALLING_SETTINGS_TYPE>> m_wifiCallingSettings;          // 0xB8
};
static_assert(sizeof(CanWnfStates) == 0xC0, "CanWnfStates");

class CCanContainer :
    public ICanContainer,                           // 0x00
    public IUICCAppPersoStateChange,                // 0x08
    public IGetPersoDeactivationStateCompletion,    // 0x10
    public IUICCAppPinStateChange,                  // 0x18
    public IUICCAppChange,                          // 0x20
    public IReadRecordCompletion,                   // 0x28
    public ISubscriberNumbersChange,                // 0x30
    public IRegisterForVoicemailNumberChange,       // 0x38
    public IIMSIChange,                             // 0x40
    public IPRLIDChange,                            // 0x48
    public IGetSIDNIDCompletion,                    // 0x50
    public ISimpleModemCompletion,                  // 0x58
    public INitzNotification,                       // 0x60
    public ICanCapabilityChange,                    // 0x68
    public IProvisionStatusNotification,            // 0x70
    public IGetOperatorListCompletion,              // 0x78
    public ISystemSelectionPreferenceChange,        // 0x80
    public IGetServiceProviderNameCompletion,       // 0x88
    public IExecutorRFStateChange,                  // 0x90
    public IRawRegistrationStateChange,             // 0x98
    public IRawSignalStrengthChange,                // 0xA0
    public ISmsModelChange,                         // 0xA8
    public IReceiveMessageCallback,                 // 0xB0
    public IIMSStatusChange,                        // 0xB8
    public IIMSFailureChange,                       // 0xC0
    public SynchronizedObject,                      // 0xC8
    public IGetPSMediaPreferencesCompletion,        // 0xD8
    public ISetPSMediaPreferencesCompletion,        // 0xE0
    public IGeolocationRequestNotification          // 0xE8
{
public:
    //
    // The states belong to the modem container, which also owns this object.
    // They are the arrays of all executors and of all slots.
    //
    CCanContainer(
        CCellularModemContainer *modemContainer,
        ICellularModem *modem,
        ICan *can,
        CanWnfStates *canWnfStates,
        SlotWnfStates *slotWnfStates,
        std::shared_ptr<CellManager::CSettings> settings,
        Synchronizer *synchronizer);
    virtual ~CCanContainer();

    ULONG GetIndex() const { return m_canIndex; }

    //
    // What Dispatch runs.
    //
    enum EventId : unsigned int
    {
        EventRawRegistrationStatus = 0x40000001,    // RILREGSTATUSINFO[], count
        EventRawSignalStrength = 0x40000002,        // RILSIGNALQUALITY[], count
        EventGeolocationRequest = 0x40000003,       // RILREQUESTGEOLOCATIONDATA*
        EventIgnored = 0x40000004                   // accepted, nothing is done
    };

    //
    // What a command to the RIL was for, given back to OnFinished.
    //
    enum CommandId : int
    {
        CommandSetSystemSelectionPreferences = (int)0xCA1C0000,
        CommandSetExecutorRFState = (int)0xCA1C0001,
        CommandCancelGetOperatorList = (int)0xCA1C0002,
        CommandAvoidCDMASystem = (int)0xCA1C0003
    };

    //
    // IUnknown
    //
    virtual HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **object) override;
    virtual ULONG STDMETHODCALLTYPE AddRef() override;
    virtual ULONG STDMETHODCALLTYPE Release() override;

    //
    // SynchronizedObject
    //
    virtual void Dispatch(int eventId, void *arg1, void *arg2, void *arg3) override;

    //
    // ICanContainer
    //
    virtual HRESULT STDMETHODCALLTYPE OnExecutorConfigChanged(
        const std::vector<CComPtr<ILine>>& lines, CellModemCommandData *commandData) override;
    virtual HRESULT STDMETHODCALLTYPE GetCan(ICan **can) override;
    virtual HRESULT STDMETHODCALLTYPE SaveRegistrationPreferences(
        const RILSYSTEMSELECTIONPREFS_V2 *preferences,
        RILSETSYSTEMSELECTIONPREFSFLAG flags,
        bool force,
        bool setByUser) override;
    virtual HRESULT STDMETHODCALLTYPE EnforceDoNotStayInManualSelectionMode(bool *enforced) override;
    virtual HRESULT STDMETHODCALLTYPE SetExecutorPowerState(bool powerOn) override;
    virtual HRESULT STDMETHODCALLTYPE GetExecutorPowerState(bool *powerOn) override;
    virtual HRESULT STDMETHODCALLTYPE ScanForAvailableOperators(RILSYSTEMTYPE systemTypes) override;
    virtual HRESULT STDMETHODCALLTYPE GetConfiguredLines(std::vector<CComPtr<ILine>>& lines) override;
    virtual HRESULT STDMETHODCALLTYPE CancelScanForAvailableOperators() override;
    virtual HRESULT STDMETHODCALLTYPE OnModemPowerState(MODEMPOWERSTATE powerState) override;
    virtual HRESULT STDMETHODCALLTYPE RegisterForSmsModelChanges() override;
    virtual HRESULT STDMETHODCALLTYPE AvoidCDMASystem(RILCDMAAVOIDANCEREQUESTYPE requestType) override;
    virtual HRESULT STDMETHODCALLTYPE ShouldConfigureLines(
        const std::vector<CComPtr<ILine>>& lines, bool *shouldConfigure) override;
    virtual HRESULT STDMETHODCALLTYPE OnDataSuspensionChanged(BOOL suspended) override;
    virtual HRESULT STDMETHODCALLTYPE SetCurrentDataRoamingState(CellularDataRoamingSetting setting) override;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentDataRoamingState(CellularDataRoamingSetting *setting) override;
    virtual HRESULT STDMETHODCALLTYPE SetIntendedDataRoamingStateOnWwanReady(CellularDataRoamingSetting *setting) override;
    virtual HRESULT STDMETHODCALLTYPE GetIntendedDataRoamingStateOnWwanReady(CellularDataRoamingSetting *setting) override;
    virtual HRESULT STDMETHODCALLTYPE SavePSMediaPreferences(
        const CELLULAR_PS_MEDIA_CONFIGURATION *configurations,
        ULONG count,
        CellularPSMediaConfigurationSetter setter) override;
    virtual HRESULT STDMETHODCALLTYPE Inform2GSettingsChanges() override;
    virtual HRESULT STDMETHODCALLTYPE SavePendingPSMediaPreferences(bool save) override;
    virtual HRESULT STDMETHODCALLTYPE ApplyPSMediaPreferences() override;
    virtual HRESULT STDMETHODCALLTYPE ReloadMVSetting(bool forceResend) override;
    virtual HRESULT STDMETHODCALLTYPE UpdateRegistrationStatusFromPS(RILREGSTATUSINFO *status, ULONG count) override;

    //
    // The card
    //
    virtual HRESULT STDMETHODCALLTYPE OnUICCPersoCheckStatusChange(
        RILUICCAPPPERSOCHECKSTATUS *status, IUICCApp *app) override;
    virtual HRESULT STDMETHODCALLTYPE OnGetPersoDeactivationStateCompletion(
        HRESULT result, RILPERSODEACTIVATIONSTATE *state, LONG64 context) override;
    virtual HRESULT STDMETHODCALLTYPE OnUICCPinLockStateChange(RILUICCLOCKSTATE *lockState, IUICCApp *app) override;
    virtual HRESULT STDMETHODCALLTYPE OnUICCAppDataChange(ULONG dataChange, IUICCApp *app) override;
    virtual HRESULT STDMETHODCALLTYPE OnReadRecordCompletion(
        HRESULT result, BYTE *record, ULONG recordSize, LONG64 context) override;
    virtual HRESULT STDMETHODCALLTYPE OnSubscriberNumbersChange(
        HRESULT result, RILUICCSUBSCRIBERNUMBERS *numbers, IUICCApp *app, LONG64 context) override;
    virtual HRESULT STDMETHODCALLTYPE OnVoicemailNumberChange(
        HRESULT result, RILADDRESS *number, IUICCApp *app, LONG64 context) override;
    virtual HRESULT STDMETHODCALLTYPE OnIMSIChange(RILIMSI *imsi, IUICCApp *app, LONG64 context) override;
    virtual HRESULT STDMETHODCALLTYPE OnIMSIInvalid(IUICCApp *app, LONG64 context) override;
    virtual HRESULT STDMETHODCALLTYPE OnPRLIDChange(HRESULT result, ULONG prlId, LONG64 context) override;
    virtual HRESULT STDMETHODCALLTYPE OnGetSIDNIDCompletion(HRESULT result, RILSIDNID *sidNid, LONG64 context) override;
    virtual HRESULT STDMETHODCALLTYPE OnGetServiceProviderNameCompletion(
        HRESULT result, PWSTR name, ULONG nameLength, LONG64 context) override;

    //
    // The executor
    //
    virtual HRESULT STDMETHODCALLTYPE OnFinished(HRESULT result, LONG64 context) override;
    virtual HRESULT STDMETHODCALLTYPE OnRawRegistrationStatusChange(RILREGSTATUSINFO *status, ULONG count) override;
    virtual HRESULT STDMETHODCALLTYPE OnRawSignalStrengthChange(RILSIGNALQUALITY *signalQuality, ULONG count) override;
    virtual HRESULT STDMETHODCALLTYPE OnNitzNotification(RILNITZINFO_V2 *nitzInfo, ICan *can) override;
    virtual HRESULT STDMETHODCALLTYPE OnSupportedSystemTypesChange(ULONG systemTypes, ICan *can) override;
    virtual HRESULT STDMETHODCALLTYPE OnSystemSelectionPreferenceChanged(
        RILSYSTEMSELECTIONPREFS_V2 *preferences, ICan *can) override;
    virtual HRESULT STDMETHODCALLTYPE OnProvisionStatusNotification(RILPROVISIONSTATUS *status, ICan *can) override;
    virtual HRESULT STDMETHODCALLTYPE OnAvailableOperatorList(
        HRESULT result, RILOPERATORINFO *operators, ULONG count, LONG64 context) override;
    virtual HRESULT STDMETHODCALLTYPE OnExecutorRFStateChanged(BOOL rfOn, ICan *can) override;
    virtual HRESULT STDMETHODCALLTYPE OnIMSStatusChanged(RILIMSSTATUS_V4 *status, ICan *can) override;
    virtual HRESULT STDMETHODCALLTYPE OnIMSFailureChanged(RILIMSFAILURE *failure, ICan *can) override;
    virtual HRESULT STDMETHODCALLTYPE OnSetPSMediaPreferencesCompletion(
        HRESULT result, RILPSMEDIACONFIGURATIONSET *configuration, LONG64 context) override;
    virtual HRESULT STDMETHODCALLTYPE OnGetPSMediaPreferencesCompletion(
        HRESULT result, RILPSMEDIACONFIGURATIONSET *configuration, LONG64 context) override;
    virtual HRESULT STDMETHODCALLTYPE OnGeolocationRequest(const RILREQUESTGEOLOCATIONDATA *request) override;

    //
    // SMS. Nobody here reads them, they are only acknowledged.
    //
    virtual HRESULT STDMETHODCALLTYPE OnSmsModelAdded(ISmsModel *model, ICan *can) override;
    virtual HRESULT STDMETHODCALLTYPE OnSmsModelRemoved(ISmsModel *model, ICan *can) override;
    virtual HRESULT STDMETHODCALLTYPE OnSmsModelFetchDone(ICan *can) override;
    virtual HRESULT STDMETHODCALLTYPE HandleNewMessage(ISmsMessage *message, LONG64 context) override;

    //
    // Only within Dispatch of the modem container and its executors.
    //
    HRESULT EmbeddedDispatch_UpdateRawRegistrationStatus(RILREGSTATUSINFO *status, ULONG count, bool fromPS);
    HRESULT EmbeddedDispatch_UpdateRawSignalStrengthChange(RILSIGNALQUALITY *signalQuality, ULONG count);

private:
    //
    // The last request of the network for the location, and room for the answer.
    //
    struct GeolocationData
    {
        RILREQUESTGEOLOCATIONDATA request;          // 0x00
        RILOSGEOLOCATIONINFO location;              // 0x24: never used
    };
    static_assert(sizeof(GeolocationData) == 0x594, "GeolocationData");

    //
    // The context of GetPersoDeactivationState: the locks are asked for one
    // after the other.
    //
    struct PersoCheckContext
    {
        RILUICCAPPPERSOCHECKSTATUSSTATE checkState; // 0x00: what the card reported
        DWORD persoFeature;                         // 0x04: the lock asked for
    };

    HRESULT SavePSMediaPreferencesInternal(
        const CELLULAR_PS_MEDIA_CONFIGURATION *configurations,
        ULONG count,
        CellularPSMediaConfigurationSetter setter);
    HRESULT OnPSMediaPreferencesCompletion(
        HRESULT result, RILPSMEDIACONFIGURATIONSET *configuration, LONG64 context, bool afterSet);

    HRESULT SetupPreferences(
        const RILSYSTEMSELECTIONPREFS_V2 *preferences, RILSETSYSTEMSELECTIONPREFSFLAG flags, bool setByUser);
    HRESULT GetDefaultSystemSelectionPrefs(RILSYSTEMSELECTIONPREFS_V2& preferences, ULONG possibleSystemTypes);
    HRESULT ChangeToAutomaticRegistrationPreferences();
    void GetPossibleSystemTypesFromLinesAndSupportedSystemType(
        const std::vector<CComPtr<ILine>>& lines, ULONG& systemTypes);
    void AdjustPreferredSystemTypes(ULONG supportedSystemTypes);
    void AdjustLteAsNeeded(RILREGSTAT regStatus);
    void SuggestOrAdjustModeAsNeeded(MODEMPOWERSTATE powerState, bool suggestGlobalMode);
    LONG64 GetManualRegistrationDefaultTimeout();

    void RestoreCanStateToLastReportedRfState();
    void RestoreDataEnabledStateAfterScanNetworks();
    HRESULT UpdateFriendlyName(PCWSTR providerName, PCWSTR phoneNumber);
    bool RunRoamingFilter(RILREGSTATUSINFO *status, ULONG count);
    void PublishDataActivityFlagAsNeeded(RILREGSTATUSINFO *status, ULONG count);
    void LogUnfilteredRegistrationTelemetry(RILREGSTATUSINFO *status, ULONG count);

    //
    // Parts of other functions in the original.
    //
    CanWnfStates& States() const { return m_canWnfStates[m_canIndex]; }
    PCWSTR GetPublishedImsi() const;
    HRESULT ChangeCanState(CANSTATES newState, ULONG line);
    void UnregisterFromLines();
    void ClearLineStates();
    void PublishPersoStatus(DWORD state, DWORD persoFeature);
    MODEMPOWERSTATE GetPreferredPowerState();
    DWORD NextSupportedPersoFeature(DWORD persoFeature) const;

    volatile LONG m_refCount;                                                                   // 0x0F0
    CCellularModemContainer *m_modemContainer;                                                  // 0x0F8
    CComPtr<ICellularModem> m_modem;                                                            // 0x100
    RILRADIOCONFIGURATIONRADIOTYPE m_radioType;                                                 // 0x108
    CComPtr<ICanInternal> m_can;                                                                // 0x110
    CanWnfStates *m_canWnfStates;                                                               // 0x118
    SlotWnfStates *m_slotWnfStates;                                                             // 0x120
    ULONG m_canIndex;                                                                           // 0x128
    CComPtr<ILineInternal> m_registrationLine;                                                  // 0x130: the last line
    CComPtr<ILineInternal> m_firstLine;                                                         // 0x138
    bool m_suggestDataRoamingArd;                                                               // 0x140
    bool m_avoidStayingInManualSelection;                                                       // 0x141
    ULONG m_restrictToGlobalMode;                                                               // 0x144: 1: at home and in domestic roaming, 2: always
    bool m_disableLteWhenRoaming;                                                               // 0x148
    ULONG m_nitzFiltering;                                                                      // 0x14C: system types whose time is ignored
    BOOL m_ignoresRoamingMode;                                                                  // 0x150: capability 0x2000001
    BOOL m_hasExecutorRFControl;                                                                // 0x154: capability 0x2000002
    bool m_firstRFNotificationSeen;                                                             // 0x158
    bool m_registeredForDataChanges;                                                            // 0x159
    ULONG m_lastReportedRFState;                                                                // 0x15C: CANSTATES
    std::vector<CComPtr<ILine>> m_lines;                                                        // 0x160
    std::shared_ptr<CellManager::CSettings> m_settings;                                         // 0x178
    ULONG m_unused188;                                                                          // 0x188: never set
    ULONG m_supportedSystemTypes;                                                               // 0x18C
    std::unique_ptr<CRoamingFilter> m_roamingFilter;                                            // 0x190
    std::unique_ptr<CSuffixFilter> m_suffixFilter;                                              // 0x198
    bool m_lastStatusWasRoaming;                                                                // 0x1A0: also in the registry
    ULONG m_lastRoamingMcc;                                                                     // 0x1A4
    ULONG m_lastRoamingMnc;                                                                     // 0x1A8
    CProvisionStatusUIHelper m_provisionStatusUIHelper;                                         // 0x1B0
    std::unique_ptr<CWnfPublisher<ULONG>> m_possibleDataActivityChange;                         // 0x238
    std::unique_ptr<CWnfPublisher<ULONG>> m_registrationChangedTriggerMV;                       // 0x240
    using MediaBatch = CellManager::MediaBatch<CELLULAR_PS_MEDIA_CONFIGURATION,
        std::extent<decltype(WNF_CELL_PS_MEDIA_PREFERENCES_TYPE::Preferences)>::value>;
    MediaBatch m_pendingPSMediaPreferences;                                                      // 0x248: the user has to confirm them
    std::unique_ptr<WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2> m_swappedPreferences;            // 0x260: of the other executor
    std::unique_ptr<CellularDataRoamingSetting> m_swappedDataRoamingSetting;                    // 0x268
    bool m_swappedPowerState;                                                                   // 0x270
    std::unordered_map<ISmsModel *, CComPtr<ISmsAppProvider>> m_smsProviders;                   // 0x278
    RILREGSTAT m_lastRegStatus;                                                                 // 0x2B8
    ULONG m_lastSystemTypes;                                                                    // 0x2BC
    RILSIGNALQUALITY m_rawSignalQuality[2];                                                     // 0x2C0
    ULONG m_rawSignalQualityCount;                                                              // 0x2F8
    RILREGSTATUSINFO m_rawRegStatus[2];                                                         // 0x2FC
    ULONG m_rawRegStatusCount;                                                                  // 0x4D4
    BOOL m_dataSuspended;                                                                       // 0x4D8
    CellularDataRoamingSetting m_currentDataRoamingSetting;                                     // 0x4DC
    std::unique_ptr<CellularDataRoamingSetting> m_intendedDataRoamingSetting;                   // 0x4E0
    ULONG m_psMediaConfigurationCount;                                                          // 0x4E8
    std::unique_ptr<RILPSMEDIACONFIGURATION[]> m_psMediaConfiguration;                          // 0x4F0: what the RIL uses
    bool m_psMediaConfigurationUnknown;                                                         // 0x4F8
    std::unique_ptr<GeolocationData> m_geolocationData;                                         // 0x500
};

static_assert(sizeof(CCanContainer) == 0x508, "CCanContainer");
