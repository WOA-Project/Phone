/*++

Module Name:

    CellularModemContainer.h

Abstract:

    A modem: its power, slots, executors and the states published for them.

--*/

#pragma once

#include "ApnSettingsStore.h"
#include "CanContainer.h"
#include "CellManagerUi.h"
#include "CellService.h"
#include "Settings.h"
#include "StateSeparation.h"
#include "UICCContainer.h"
#include "WwanHelper.h"

//
// The source file as the original reports it with fatal errors.
//
#define MODEMCONTAINER_FILE "onecoreuap\\net\\wwan\\service\\cellmanager\\lib\\ccellularmodemcontainer.cpp"

//
// Work of the modem container that waits in the synchronizer. The comment tells
// the arguments.
//
enum MODEM_CONTAINER_EVENT : unsigned int
{
    ModemEvent_EquipmentStateChanged = 0x20000001,      // RILEQUIPMENTSTATE
    ModemEvent_Finished = 0x20000002,                   // HRESULT, CellModemCommandData*
    ModemEvent_CanAdded = 0x20000003,                   // ICan*
    ModemEvent_CanRemoved = 0x20000004,                 // ICan*
    ModemEvent_CanDone = 0x20000005,
    ModemEvent_SlotAdded = 0x20000008,                  // ISlot*, ICellularModem*
    ModemEvent_SlotRemoved = 0x20000009,                // ISlot*, ICellularModem*
    ModemEvent_SlotExistenceDone = 0x2000000A,          // ICellularModem*
    ModemEvent_SlotStateChanged = 0x2000000B,           // RILUICCSLOTSTATE, ISlot*
    ModemEvent_UiccAdded = 0x2000000C,                  // IUICC*, ISlot*
    ModemEvent_UiccRemoved = 0x2000000D,                // IUICC*, ISlot*
    ModemEvent_FirstSnapshotDone = 0x2000000E,          // ISlot*
    ModemEvent_UiccAppAdded = 0x2000000F,               // IUICCApp*, IUICC*
    ModemEvent_UiccAppRemoved = 0x20000010,             // IUICCApp*, IUICC*
    ModemEvent_UiccAppFetchDone = 0x20000011,           // IUICC*
    ModemEvent_DeviceInfoDone = 0x20000015,             // HRESULT, WNF_CELL_DEVICE_INFO_TYPE*, its publisher
    ModemEvent_ModeSuggestionTimeout = 0x20000023,      // executor, TP_CALLBACK_INSTANCE*, thread id
    ModemEvent_UiDismissed = 0x20000024,                // CellManagerArdType, context, owned CellManagerUiDismissInfo*
    ModemEvent_UiccIccId = 0x20000027,                  // BYTE*, length, IUICC*
    ModemEvent_RadioConfigInUseChanged = 0x20000028,    // RILRADIOCONFIGURATION*
    ModemEvent_UiccIsVirtual = 0x2000002A,              // BOOL, IUICC*
    ModemEvent_SupportedPersoFeatures = 0x2000002D,     // RILPERSOFEATURE bits
    ModemEvent_AtrRead = 0x2000002E,                    // HRESULT, RILUICCATRINFO*, slot
    ModemEvent_SmsModelRegistrationTimeout = 0x2000002F, // executor, TP_CALLBACK_INSTANCE*, thread id
    ModemEvent_CanConfigurationSetComplete = 0x20000031,
    ModemEvent_ShowConfigureDataAffinityArd = 0x20000032, // slot
    ModemEvent_ConfigureCans = 0x20000034,
    ModemEvent_ShowDataRoamingAllowArd = 0x20000035,    // executor
    ModemEvent_ModemResetStateChanged = 0x20000036,     // RILMODEMRESETSTATE
    ModemEvent_SetTransientDataEnabledState = 0x20000037 // bool
};

//
// What a command to the RIL was for, given back to OnFinished.
//
enum ModemCommands
{
    ModemCommand_SetExecutorConfig = 1,
    ModemCommand_PowerOn = 3,           // equipment state full
    ModemCommand_PowerOff = 4,          // equipment state minimum
    ModemCommand_ShutDown = 5           // equipment state shutdown
};

struct SlotWnfStates
{
public:
    SlotWnfStates(); // 0df2d0
    ~SlotWnfStates(); // 0df2e0

    std::unique_ptr<CWnfPublisher<WNF_CELL_SLOT_CONFIG_TYPE>> m_slotConfig;                         // 0x00
    std::unique_ptr<CWnfPublisher<WNF_CELL_UICC_STATUS_TYPE>> m_uiccStatus;                         // 0x08
    std::unique_ptr<CWnfPublisher<WNF_CELL_UICC_STATUS_DETAILS_TYPE>> m_uiccStatusDetails;          // 0x10
    std::unique_ptr<CWnfPublisher<WNF_CELL_PREFERRED_LANGUAGES_TYPE>> m_preferredLanguages;         // 0x18
    std::unique_ptr<CWnfPublisher<WNF_CELL_UICC_PIN_STATE_DETAILS_TYPE>> m_uiccPinStateDetails;     // 0x20
};

class CellModemCommandData
{
public:
    CellModemCommandData(
        ModemCommands command,
        ULONG canIndex,
        ULONG slotIndex,
        RILEXECUTORCONFIG const* executorConfig,
        bool executorPowerState,
        WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2 const* registrationPreferences,
        CellularDataRoamingSetting const* dataRoamingSetting,
        SlotAffinityForInternetData slotAffinity); // 0de288

    //
    // A command without executor: everything but the command and the slot for
    // data is empty.
    //
    explicit CellModemCommandData(
        ModemCommands command,
        SlotAffinityForInternetData slotAffinity = SlotAffinityForInternetData_Automatic);

    //
    // While the data connection moves to the other slot, the executors swap
    // their settings. The dialog about manual network selection comes when both
    // are done.
    //
    static bool s_fManualNetworkSelectionArdRequestedForSoftSwap;
    static ULONG s_dwExecutorConfigDoneCntForSoftSwap;

    ModemCommands m_command;                                                                        // 0x00
    ULONG m_canIndex;                                                                               // 0x04
    ULONG m_slotIndex;                                                                              // 0x08
    std::unique_ptr<RILEXECUTORCONFIG> m_executorConfig;                                            // 0x10
    std::unique_ptr<WNF_CELL_REGISTRATION_PREFERENCES_TYPE_V2> m_registrationPreferences;           // 0x18
    std::unique_ptr<CellularDataRoamingSetting> m_dataRoamingSetting;                               // 0x20
    bool m_fExecutorPowerState;                                                                     // 0x28
    SlotAffinityForInternetData m_slotAffinity;                                                     // 0x2c
};

//
// A slot and what is known of the card in it.
//
class CSlotContainer
{
public:
    explicit CSlotContainer(ISlot *slot) :
        m_spSlot(slot), m_fFirstSnapshotDone(false), m_fUiccChanged(false), m_fHasFriendlyName(false)
    {
    }

    ATL::CComPtr<ISlot> m_spSlot;       // 0x00
    bool m_fFirstSnapshotDone;          // 0x08
    bool m_fUiccChanged;                // 0x09: the executors have to be configured again
    bool m_fHasFriendlyName;            // 0x0a: the user or the network gave the card a name
};

class CCellularModemContainer :
    public ICellularEquipmentStateChange,
    public ISimpleModemCompletion,
    public ICellularCanAvailabilityChange,
    public ISlotChange,
    public ISlotStateChange,
    public IUICCChange,
    public IGetDeviceInfoDone,
    public IRadioConfigInUseChange,
    public IReadRecordCompletion,
    public IUnlockPinCompletion,
    public IGetSupportedPersoFeaturesCompletion,
    public IGetATRCompletion,
    public IWnfNotifiable,
    public IEnablePinCompletion,
    public IChangePinCompletion,
    public ICellManagerArdCallback,
    public IModemResetStateChanges,
    public SynchronizedObject
{
public:
    virtual HRESULT STDMETHODCALLTYPE QueryInterface(GUID const&, void**); // 0d8760
    CCellularModemContainer(ICellularModemInternal*, ICellular*, CWnfPublisher<WNF_CELL_MODEM_CONFIG_TYPE>*, std::shared_ptr<CellManager::CSettings>&, std::shared_ptr<CApnSettingsStore>&, Synchronizer*); // 0de3a0
    virtual ~CCellularModemContainer(); // 0df350
    virtual HRESULT STDMETHODCALLTYPE OnUiDismissed(CellManagerArdType, LONG64, CellManagerUiDismissInfo*); // 0df8e0
    void Dispatch_OnUiDismissed(CellManagerArdType, LONG64, CellManagerUiDismissInfo const*); // 0df918
    HRESULT UpdateIWLANPreferences(GUID, RILPSMEDIAPREFERENCE); // 0dfbd8
    HRESULT RegisterForPSRegistrationSatus(GUID, bool); // 0dfdc0
    HRESULT EmbeddedDispatch_SetDataEnabledState(bool, bool, bool); // 0dffa8
    void Dispatch_SetTransientDataEnabledState(bool); // 0e0208
    HRESULT EmbeddedDispatch_GetDataEnabledState(bool*); // 0e02a8
    HRESULT EmbeddedDispatch_SetDataRoamingState(ULONG, CellularDataRoamingSetting); // 0e03f0
    HRESULT EmbeddedDispatch_GetDataRoamingState(ULONG, CellularDataRoamingSetting*); // 0e0570
    void EmbeddedDispatch_ShowWorldModeARD(ULONG); // 0e0d10
    void Dispatch_ShowDataRoamingAllowARD(ULONG); // 0e1020
    void EmbeddedDispatch_ShowManualNetworkSelectionOnSoftSwapARD(); // 0e11e8
    void EmbeddedDispatch_WifiCallingEmergencyCallWarningARD(); // 0e1390
    static void ModeSuggestionTimeoutCallback(_TP_CALLBACK_INSTANCE*, void*, _TP_TIMER*); // 0e1530
    void EmbeddedDispatch_StartModeSuggestionTimer(ULONG, LONG64); // 0e1b40
    void EmbeddedDispatch_StopModeSuggestionTimer(ULONG, BOOL); // 0e1c98
    void EmbeddedDispatch_StopSmsModelRegistrationTimer(ULONG); // 0e1d90
    static void SmsModelRegistrationTimeoutCallback(_TP_CALLBACK_INSTANCE*, void*, _TP_TIMER*); // 0e1e30
    void EmbeddedDispatch_ShowDataSimChangedARD(); // 0e21b8
    GUID Dispatch_GetID(); // 0e2510
    ULONG Dispatch_GetIndex(); // 0e2560
    virtual void Dispatch(int, void*, void*, void*); // 0e25b0
    HRESULT Dispatch_SetCanPowerState(GUID, BOOL, PowerStateChangeReason); // 0e2f30
    HRESULT Dispatch_SetPowerState(MODEMPOWERSTATE, PowerStateChangeReason, bool, SlotAffinityForInternetData); // 0e3350
    HRESULT Dispatch_Initialize(); // 0e3a58
    HRESULT Dispatch_AsyncCellularCommand(GUID*, AsyncCellularCommand*); // 0e4180
    HRESULT Dispatch_SetFriendlyName(BYTE const*, ULONG, PCWSTR, BOOL); // 0e9c00
    HRESULT Dispatch_SetDataAffinityforSlot(ULONG); // 0ea140
    HRESULT Dispatch_SaveUiccPin(BYTE*, ULONG, RILUICCKEYREF, char*); // 0ea340
    HRESULT Dispatch_OnModemResetStateChanged(RILMODEMRESETSTATE); // 0eaac8
    HRESULT EmbeddedDispatch_VerifyPinIfCached(IUICCApp*); // 0eae38
    void EmbeddedDispatch_OnFinishedConfiguringCan(ICanInternal*); // 0eb048
    HRESULT EmbeddedDispatch_GetUiccId(ULONG, BYTE*, ULONG*, bool*); // 0eb218
    void EmbeddedDispatch_OnDataSuspensionChanged(ULONG, BOOL); // 0eb2f0
    HRESULT GetRadioType(RILRADIOCONFIGURATIONRADIOTYPE*); // 0eb410
    bool IsDualSlot(); // 0eb450
    bool IsDataSlot(ULONG); // 0eb488
    HRESULT EmbeddedDispatch_GetMccFromSidNid(ULONG, ULONG, ULONG*); // 0ebba8
    virtual ULONG STDMETHODCALLTYPE AddRef(); // 0ebfc0
    virtual ULONG STDMETHODCALLTYPE Release(); // 0ebfe0

    //
    // Parts of other functions in the original.
    //
    void EmbeddedDispatch_StartSmsModelRegistrationTimer(ULONG canIndex);
    void EmbeddedDispatch_ShowPhoneUI(ULONG slotIndex);
    HRESULT SetWwanInterface(GUID canId, WWAN_INTF_OPCODE opcode, DWORD value);
    void SetShuttingDown() { m_fShuttingDown = true; }
private:
    virtual HRESULT STDMETHODCALLTYPE OnWnfNotification(WNF_STATE_NAME, void const*, ULONG); // 0e0670
    void EmbeddedDispatch_SetDataEnabledStateOnWwanIndication(); // 0e07d8
    void EmbeddedDispatch_GetAndSetDataRoamingStateOnWwanIndication(); // 0e0a48
    void Dispatch_OnModeSuggestionTimeout(ULONG, _TP_CALLBACK_INSTANCE*, ULONG); // 0e1588
    void SuggestModeChangeARD(ULONG, BOOL); // 0e1738, the second is a CellManagerArdType
    void Dispatch_OnSmsModelRegistrationTimeout(ULONG, _TP_CALLBACK_INSTANCE*, ULONG); // 0e1e88
    void Dispatch_DataSimChangedArdCallback(); // 0e1fe8
    bool GetUiccFriendlyNameForSlot(ULONG, PWSTR); // 0e2428
    HRESULT EmbeddedDispatch_SetAndPublishPowerState(MODEMPOWERSTATE); // 0e2a98
    virtual HRESULT STDMETHODCALLTYPE OnGetDeviceInfoDone(HRESULT, WNF_CELL_DEVICE_INFO_TYPE const*, void*); // 0e2ea0
    virtual HRESULT STDMETHODCALLTYPE OnEquipmentStateChange(RILEQUIPMENTSTATE); // 0e3860
    void Dispatch_OnEquipmentStateChanged(RILEQUIPMENTSTATE); // 0e3898
    HRESULT GetUiccSlotIndexForCan(GUID*, ULONG*); // 0e3c28
    HRESULT GetCardInfoFromSlotIndex(ULONG, std::unique_ptr<RILUICCCARDINFO, void (__cdecl*)(void*)>&, ULONG&); // 0e3e28
    HRESULT TryProcessUiccLineCellularCommand(GUID*, AsyncCellularCommandResponse*); // 0e4f70
    virtual HRESULT STDMETHODCALLTYPE OnFinished(HRESULT, LONG64); // 0e56f0
    void Dispatch_OnFinished(HRESULT, LONG64); // 0e5728
    virtual HRESULT STDMETHODCALLTYPE OnCanAdded(ICan*, ICellularModem*); // 0e5940
    void Dispatch_OnCanAdded(ICan*); // 0e59b0
    virtual HRESULT STDMETHODCALLTYPE OnCanRemoved(ICan*, ICellularModem*); // 0e6820
    void Dispatch_OnCanRemoved(ICan*); // 0e6890
    virtual HRESULT STDMETHODCALLTYPE OnCanDone(ICellularModem*); // 0e6bc0
    void Dispatch_OnCanDone(); // 0e6bf8
    virtual HRESULT STDMETHODCALLTYPE OnSlotAdded(ISlot*, ICellularModem*); // 0e6d40
    void Dispatch_OnSlotAdded(ISlot*, ICellularModem*); // 0e6dd8
    virtual HRESULT STDMETHODCALLTYPE OnSlotRemoved(ISlot*, ICellularModem*); // 0e74e0
    void Dispatch_OnSlotRemoved(ISlot*, ICellularModem*); // 0e7578
    virtual HRESULT STDMETHODCALLTYPE OnSlotExistenceDone(ICellularModem*); // 0e7730
    void Dispatch_OnSlotExistenceDone(ICellularModem*); // 0e77a0
    virtual HRESULT STDMETHODCALLTYPE OnSlotStateChanged(RILUICCSLOTSTATE, ISlot*); // 0e78f0
    void Dispatch_OnSlotStateChanged(RILUICCSLOTSTATE, ISlot*); // 0e7968
    virtual HRESULT STDMETHODCALLTYPE OnUICCAdded(IUICC*, ISlot*); // 0e7d80
    void Dispatch_OnUICCAdded(IUICC*, ISlot*); // 0e7e18
    virtual HRESULT STDMETHODCALLTYPE OnUICCRemoved(IUICC*, ISlot*); // 0e80f0
    void Dispatch_OnUICCRemoved(IUICC*, ISlot*); // 0e8188
    virtual HRESULT STDMETHODCALLTYPE OnFirstSnapshotDone(ISlot*); // 0e82e0
    void Dispatch_OnFirstSnapshotDone(ISlot*); // 0e8350
    virtual HRESULT STDMETHODCALLTYPE UICCIccID(BYTE*, ULONG, IUICC*); // 0e8780
    void Dispatch_UICCIccID(BYTE*, ULONG, IUICC*); // 0e8838
    virtual HRESULT STDMETHODCALLTYPE IsVirtualCardFlag(BOOL, IUICC*); // 0e8950
    void Dispatch_IsVirtualCardFlag(BOOL, IUICC*); // 0e89c8
    virtual HRESULT STDMETHODCALLTYPE OnUICCAppAdded(IUICCApp*, IUICC*); // 0e8b40
    void Dispatch_OnUICCAppAdded(IUICCApp*, IUICC*); // 0e8bd8
    virtual HRESULT STDMETHODCALLTYPE OnReadRecordCompletion(HRESULT, BYTE*, ULONG, LONG64); // 0e8f80
    virtual HRESULT STDMETHODCALLTYPE OnUICCAppRemoved(IUICCApp*, IUICC*); // 0e90d0
    void Dispatch_OnUICCAppRemoved(IUICCApp*, IUICC*); // 0e9168
    virtual HRESULT STDMETHODCALLTYPE OnUICCAppFetchDone(IUICC*); // 0e9450
    void Dispatch_OnUICCAppFetchDone(IUICC*); // 0e94c0
    virtual HRESULT STDMETHODCALLTYPE OnRadioConfigInUseChanged(RILRADIOCONFIGURATION*); // 0ea570
    void Dispatch_OnRadioConfigInUseChanged(RILRADIOCONFIGURATION*); // 0ea5d8
    virtual HRESULT STDMETHODCALLTYPE OnUnlockPinCompletion(HRESULT, LONG64); // 0ea860
    virtual HRESULT STDMETHODCALLTYPE OnChangePinCompletion(HRESULT, LONG64); // 0ea890
    virtual HRESULT STDMETHODCALLTYPE OnEnablePinCompletion(HRESULT, LONG64); // 0ea890
    virtual HRESULT STDMETHODCALLTYPE OnGetSupportedPersoFeaturesCompletion(HRESULT, ULONG, LONG64); // 0ea8c0
    virtual HRESULT STDMETHODCALLTYPE OnGetATRCompletion(HRESULT, RILUICCATRINFO*, LONG64); // 0ea980
    virtual HRESULT STDMETHODCALLTYPE OnModemResetStateChanged(RILMODEMRESETSTATE); // 0eaa90
    ATL::CComPtr<ILine> GetLine(BYTE const*); // 0eaca8
    std::vector<ATL::CComPtr<ILine>> const EmbeddedDispatch_GetAllAvailableLines(); // 0eaf30
    HRESULT EmbeddedDispatch_RestoreUserPreferredPowerState(); // 0eb138
    void Dispatch_ShowConfigureDataAffinityOnImsiDetectionArd(ULONG); // 0eb540
    void Dispatch_WifiCallingEmergencyCallWarningArdCallback(CellManagerUiDismissInfo const*); // 0eb830
    HRESULT EmbeddedDispatch_PublishATRForSlot(ULONG, RILUICCATRINFO*); // 0eb930
    HRESULT DeriveModemPersistentRegSubKey(std::wstring&) const; // 0ebcb0
    HRESULT PersistUserPreferredPowerStateToReg() const; // 0ebde8
    HRESULT GetUserPreferredPowerStateFromReg(MODEMPOWERSTATE&) const; // 0ebed8

    struct ModemWnfStates
    {
        ~ModemWnfStates(); // 0df058

        std::unique_ptr<CWnfPublisher<WNF_CELL_MODEM_CONFIG_TYPE>> m_modemConfig;                   // 0x00
        std::unique_ptr<CWnfPublisher<MODEMPOWERSTATE>> m_powerState;                               // 0x08
        std::unique_ptr<CWnfPublisher<MODEMPOWERSTATE>> m_userPreferredPowerState;                  // 0x10
        std::unique_ptr<CWnfPublisher<RILRADIOCONFIGURATIONRADIOTYPE>> m_radioType;                 // 0x18
        std::unique_ptr<CWnfPublisher<WNF_CELL_DATA_STATE_TYPE>> m_dataEnabledByUser;               // 0x20
        std::unique_ptr<CWnfPublisher<RILMODEMRESETSTATE>> m_modemResetState;                       // 0x28
        std::unique_ptr<CWnfPublisher<ULONG>> m_canConfigurationSetComplete;                        // 0x30
    };

    //
    // What the timers of an executor give back.
    //
    struct TimerContext
    {
        CCellularModemContainer *modem;
        ULONG canIndex;
    };

    //
    // The executors, the policy and the service work on the members directly,
    // always from within Dispatch.
    //
    friend class CCanContainer;
    friend class CellService;
    friend class CPolicyEnforcer;
    friend class CWPRegistrationPolicy;

    //
    // The dialogs. Dismiss closes one that is still open, Close only forgets it.
    //
    static bool IsArdEnabled(PCWSTR valueName);
    static void SetStateValue(PCWSTR valueName, DWORD value);
    HRESULT CreateArd(CellManagerArdType type, PCWSTR text1, PCWSTR text2, ICellManagerArd **ard);
    static void DismissArd(ICellManagerArd*& ard);
    static void CloseArd(ICellManagerArd*& ard);
    void CancelMediaPrompt(ICanContainer *owner = nullptr);

    volatile LONG m_refCount;                                                                       // 0x098
    bool m_fUiccAppsFetched;                                                                        // 0x09c
    ATL::CComPtr<ICellularModemInternal> m_spModem;                                                 // 0x0a0
    ATL::CComPtr<ICellular> m_spCellular;                                                           // 0x0a8
    std::vector<ATL::CComPtr<ICanInternal>> m_vCans;                                                // 0x0b0
    std::vector<ATL::CComPtr<ICanContainer>> m_vCanContainers;                                      // 0x0c8
    CWPRegistrationPolicy *m_pRegistrationPolicy;                                                   // 0x0e0
    std::unique_ptr<CPhoneHelper> m_phoneHelper;                                                    // 0x0e8
    std::vector<std::unique_ptr<CSlotContainer>> m_vSlots;                                          // 0x0f0
    std::unordered_map<IUICC*, std::unique_ptr<CUICCContainer>> m_hashUICCs;                        // 0x108
    std::unique_ptr<StateSeparation> m_cellManagerReg;                                              // 0x148
    ULONG m_supportedPersoFeatures;                                                                 // 0x150: RILPERSOFEATURE bits
    ULONG m_dataCanIndex;                                                                           // 0x154: the executor for internet data
    ModemWnfStates m_modemWnfStates;                                                                // 0x158
    CanWnfStates m_canWnfStates[CELL_MAX_CANS];                                                     // 0x190
    SlotWnfStates m_slotWnfStates[CELL_MAX_SLOTS];                                                  // 0x310
    MODEMPOWERSTATE m_powerState;                                                                   // 0x3b0
    ATL::CComPtr<IUnknown> m_spUnused[CELL_MAX_CANS];                                               // 0x3b8: never set
    ATL::CComPtr<ICellManagerUiFactory> m_spUiFactory;                                              // 0x3c8
    ATL::CComPtr<ICellManagerProductFeatures> m_spProductFeatures;                                  // 0x3d0
    ICellManagerArd *m_pWorldModeArd;                                                               // 0x3d8
    ICellManagerArd *m_pSuggestModeChangeArds[CELL_MAX_CANS];                                       // 0x3e0
    std::unique_ptr<TimerContext> m_suggestModeChangeArdContexts[CELL_MAX_CANS];                    // 0x3f0: never set
    PTP_TIMER m_pModeSuggestionTimers[CELL_MAX_CANS];                                               // 0x400
    std::unique_ptr<TimerContext> m_modeSuggestionTimerContexts[CELL_MAX_CANS];                     // 0x410
    ICellManagerArd *m_pDataSimChangedArd;                                                          // 0x420
    ICellManagerArd *m_pManualNetworkSelectionArd;                                                  // 0x428
    ICellManagerArd *m_pDataRoamingAllowArd;                                                        // 0x430
    ICellManagerArd *m_pDataSimChangedWithPreferenceArd;                                            // 0x438
    ICellManagerArd *m_pPSMediaPreferencesArd;                                                      // 0x440: set by the executors
    ICellManagerArd *m_pWifiCallingWarningArd;                                                      // 0x448
    bool m_fDataSimChangedWithPreferenceArdPending;                                                 // 0x450: waits for the name of the card
    ULONG m_dataSimChangedWithPreferenceArdSlot;                                                    // 0x454
    PTP_TIMER m_pSmsModelRegistrationTimers[CELL_MAX_CANS];                                         // 0x458
    std::unique_ptr<TimerContext> m_smsModelRegistrationTimerContexts[CELL_MAX_CANS];               // 0x468
    std::shared_ptr<CellManager::CSettings> m_spSettings;                                           // 0x478
    std::unique_ptr<CWwanHelper> m_wwanHelper;                                                      // 0x488
    std::shared_ptr<CApnSettingsStore> m_spApnSettingsStore;                                        // 0x490
    ATL::CComPtr<CellService::WnfSubscribeHelper> m_spWwanObjectListSubscription;                   // 0x4a0
    bool m_fShuttingDown;                                                                           // 0x4a8
    bool m_fShowDataSimChangedArdWhenDataSet;                                                       // 0x4a9
    std::unique_ptr<bool> m_pendingDataEnabledState;                                                // 0x4b0: WWAN was not ready for it
    bool m_fUserPreferredPowerStateRestored;                                                        // 0x4b8
    bool m_fRestorePowerStateAfterSoftSwap;                                                         // 0x4b9
    BOOL m_fKeepCan0OnWithoutUicc;                                                                  // 0x4bc
    PowerStateChangeReason m_powerStateChangeReason;                                                // 0x4c0
    CellManager::MediaPrompt<ICanContainer> m_mediaPrompt;                                          // local dispatch state
};
