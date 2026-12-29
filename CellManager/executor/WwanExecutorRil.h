/*++

Module Name:

    WwanExecutorRil.h

Abstract:

    The executor of a phone modem. CellManager controls such a modem through
    the RIL, so this executor answers the clients of the WWAN service from the
    states and the requests of CellManager. The miniport only carries the data
    connections.

    What a client may ask from an executor but not from this one returns
    ERROR_NOT_SUPPORTED, or FALSE.

--*/

#pragma once

#include "AsyncCellularCommand.h"
#include "WwanExecutor.h"

//
// From the types of the WWAN service to those of the RIL.
//
class WwanRilConverter
{
public:
    static RILUICCKEYREF _WwanPintoRilKeyRef(_WWAN_PIN_TYPE pinType);
    static RILREGSTATUSINFO _WwanRegistrationStateToRilRegStatusInfo(
        const _WWAN_REGISTRATION_STATE *registrationState,
        ULONG executorIndex,
        const _WWAN_PACKET_SERVICE& packetService);
};

class CWwanExecutorRil : public CWwanExecutor
{
public:
    CWwanExecutorRil(
        CWwanModem *modem,
        const GUID& interfaceId,
        const GUID& modemId,
        ULONG modemIndex,
        ULONG executorIndex,
        const _WWAN_DRIVER_CAPS& driverCaps,
        const _WWAN_DEVICE_CAPS& deviceCaps,
        _WWAN_INTERFACE_TYPE interfaceType,
        const ModemOptionalFeatures& optionalFeatures);
    ~CWwanExecutorRil() override;

    // CWnfNotifiable
    void OnWnfNotification(const GUID& target, WNF_STATE_NAME stateName, const void *data, ULONG dataSize) override;

    // CWwanExecutor
    ULONG SetInformation(
        const GUID *interfaceId, WWAN_INTF_OPCODE opcode, ULONG dataSize, const BYTE *data, ULONG64 sourceHandle,
        ULONG *requestId, ULONG *reasonCode) override;
    void Initialize(const void *data, ULONG dataSize) override;
    ULONG Scan(ULONG *requestId, ULONG *reasonCode, ULONG flags) override;
    ULONG Register(
        _WWAN_REGISTER_MODE mode, PCWSTR providerId, ULONG dataClass, ULONG *requestId, ULONG *reasonCode) override;

    ULONG QueryDeviceServiceInterfaces(void *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG EnumerateDeviceServices(
        ULONG, _WWAN_DEVICE_SERVICE_INFO *, _WWAN_INTERFACE_DEVICE_SERVICES_INFO *, void *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG OpenDeviceServiceCommandSession(void *, const GUID *, ULONG *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG CloseDeviceServiceCommandSession(void *, const GUID *, ULONG *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG CloseAllDeviceServiceCommandSessions(void *, ULONG *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG SendDeviceServiceCommand(
        void *, const GUID *, WWAN_SETQUERY_TYPE, ULONG, ULONG, const BYTE *, ULONG *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG QueryDeviceServiceSupportedCommands(void *, const GUID *, ULONG *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG AllocateDeviceServiceDataSession(const GUID *, ULONG *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG DeallocateDeviceServiceDataSession(ULONG) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG OpenDeviceServiceDataSession(ULONG, ULONG *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG CloseDeviceServiceDataSession(ULONG, ULONG *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG WriteDeviceServiceSessionData(ULONG, ULONG, const BYTE *, ULONG *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG ChangeDeviceServiceSubscribeEvents(void *, WWAN_API_TYPE, const GUID *, ULONG *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG ValidateDeviceServiceAccess(const GUID *, void *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    BOOL IsDSFirmwareIDPresent() override
    {
        return FALSE;
    }

    BOOL MultiCarrierHandleDeviceRebootRemoval() override
    {
        return FALSE;
    }

    ULONG MultiCarrierPreRebootHandling() override
    {
        return ERROR_NOT_SUPPORTED;
    }

    BOOL MultiCarrierHandleDeviceRebootArrival() override
    {
        return FALSE;
    }

    ULONG MultiCarrierPostRebootHandling() override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG DoSimPinOperation(
        _WWAN_PIN_ACTION *pinAction, ULONG64 sourceHandle, ULONG *requestId, ULONG *reasonCode) override;
    ULONG DoRadioState(_WWAN_RADIO radio, ULONG *requestId, ULONG *reasonCode) override;

    ULONG DoSetPreferredProviders(WWAN_PREFERRED_PROVIDER_LIST *, ULONG, ULONG *, ULONG *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG DoVendorSpecific(
        _WWAN_VENDOR_SPECIFIC *data, ULONG dataSize, ULONG *requestId, ULONG *reasonCode) override;

    ULONG DoSetHomeProvider(_WWAN_PROVIDER2 *, ULONG *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG DoSoftswap(ULONG dataSize, const BYTE *data, ULONG *requestId, ULONG *reasonCode) override;
    ULONG DoResetModem(ULONG dataSize, const BYTE *data, ULONG *requestId, ULONG *reasonCode) override;

    ULONG GetWwanInterfaceObject(
        const GUID *interfaceId, WWAN_INTERFACE_OBJECT **object, ULONG *size, const WWAN_EVENT *event) override;
    ULONG GetConnectionObject(const GUID *interfaceId, _WWAN_CONNECTION_ISTREAM_DATA **object) override;
    ULONG RequestPinState(ULONG *requestId) override;
    ULONG GetPinState(_WWAN_PIN_INFO **pinInfo) override;
    ULONG GetRadioState(_WWAN_RADIO_STATE *radioState) override;
    ULONG GetRadioInfo(_WWAN_RADIO_MODE *radioMode) override;
    ULONG GetSubsInfo(WWAN_SUBSCRIBER_INFORMATION **info, ULONG *size) override;
    ULONG GetVoiceDomain(ULONG *requestId) override;
    ULONG GetImsCapabilities(ULONG *requestId) override;
    ULONG GetUiccInfo(ULONG *requestId) override;
    ULONG GetUiccAdditionalInfo(ULONG *requestId) override;
    ULONG GetUiccFile(ULONG *requestId, WWAN_UICCFILE_DESCRIPTION *description) override;

    ULONG GetModemConfigMode(_WWAN_MODEM_CONFIG_MODE *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG GetCellInformation(ULONG *requestId) override;
    ULONG GetPcoData(ULONG *requestId) override;

    void OnNdisNotification(const WWAN_EVENT *event, const GUID *interfaceId) override;
    void OnWwanNotification(const _L2_NOTIFICATION_DATA *notification) override;

    ULONG GetReadyInfo(_WWAN_READY_INFO& readyInfo) override;
    ULONG GetRegistrationState(_WWAN_REGISTRATION_STATE& registrationState) override;
    ULONG GetHomeProvider(_WWAN_PROVIDER& provider) override;
    ULONG GetRadioId(PWSTR radioId, ULONG length) override;
    ULONG GetInterfaceState(const GUID *interfaceId, WWAN_INTERFACE_STATE& interfaceState) override;
    ULONG GetUiccBindings(WWAN_UICC_BINDINGS& bindings) override;
    ULONG GetUiccRecordStatus(ULONG *requestId, WWAN_UICCFILE_DESCRIPTION *description) override;

    ULONG SmsSend(_WWAN_SMS_FORMAT, ULONG, const BYTE *, ULONG *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG SmsRead(_WWAN_SMS_READ *, ULONG *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG SmsDelete(_WWAN_SMS_FILTER *, ULONG *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG SmsSetConfiguration(_WWAN_SET_SMS_CONFIGURATION *, ULONG *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG GetUssdRequestOwnership(const _WWAN_USSD_REQUEST *, WWAN_SESSION_OWNERSHIP *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG RequestUssd(const _WWAN_USSD_REQUEST *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    //
    // The states of the CAN, for those who need more than the executor tells: the
    // list of the operators after a scan is in AvailableOperators.
    //
    const WNF_CELL_CAN_CONFIG_TYPE& GetCanWnfTable() const
    {
        return m_canWnfTable;
    }

    void OnModemPowerStateChangedNotification(_WWAN_RADIO radio) override;
    ULONG WwanModemLoggingAction(
        WWAN_MODEM_OPCODE opcode, ULONG dataSize, const ULONG *data, ULONG *requestId, ULONG *reasonCode) override;

    ULONG Preshutdown(ULONG *) override
    {
        return ERROR_NOT_SUPPORTED;
    }

    ULONG ResetExecutorConfig(ULONG *requestId) override;

private:
    //
    // One file of a line of the card, and how far its query got.
    //
    struct UICC_FILE                            // name ours
    {
        ULONG RequestId = 0;                    // 0x00
        ULONG Status = WWAN_STATUS_NOT_AVAILABLE;   // 0x04
        ULONG Size = 0;                         // 0x08
        std::shared_ptr<BYTE> Data;             // 0x10
    };

    struct ExecRilUiccLineInfo
    {
        UICC_FILE Gid1;                         // 0x00
        UICC_FILE Pnn;                          // 0x20
    };

    //
    // States of CellManager.
    //
    void onCanWnfsTable(const WNF_CELL_CAN_CONFIG_TYPE *canConfig);
    void onCanConfigurationSetComplete();
    void onCanConfiguration(const WNF_CELL_CAN_CONFIGURATION_TYPE *configuration);
    void onSlotStatus(const WNF_CELL_UICC_STATUS_TYPE *slotStatus);
    void onSlotStatusDetails(const WNF_CELL_UICC_STATUS_DETAILS_TYPE *details);
    void onSlotPreferredLanguages(const WNF_CELL_PREFERRED_LANGUAGES_TYPE *languages);
    void onDeviceInfo(const WNF_CELL_DEVICE_INFO_TYPE *deviceInfo);
    void onImsiInfo(const WNF_CELL_IMSI_TYPE *imsi);
    void onRegStatDetails(const WNF_CELL_REGISTRATION_STATUS_DETAILS_TYPE *details);
    void onSignalStrengthDetails(const WNF_CELL_SIGNAL_STRENGTH_DETAILS_TYPE *details);
    ULONG Subscribe(std::unique_ptr<wwan::WnfSubscribeHelper>& subscription, const WNF_STATE_NAME& stateName);

    ULONG AsyncCellularCommandHelper(
        ULONG inputSize,
        const BYTE *input,
        ULONG *requestId,
        ULONG *reasonCode,
        AsyncCellularCommand::ASYNCCELLULARCMDTYPE type,
        const GUID& canId);
    ULONG ValidateAndConvertUiccFileDescription(
        WWAN_UICCFILE_DESCRIPTION *description, AsyncCellularCommand::UICCFILEPATH_INPUT& input);

    //
    // The state of the registration with the network for data that the miniport
    // reports, for the modem.
    //
    void SetRegisterPSRegistrationStatus(ULONG dataSize, const BYTE *data);
    void SendPSRegStatus();
    void onWwanRegStateChanged(_WWAN_REGISTRATION_STATE *registrationState);

    //
    // What the clients get to see.
    //
    void notify(ULONG notificationCode, ULONG dataSize, const void *data) const;
    WWAN_INTERFACE_OBJECT *createInterfaceObject(const GUID& interfaceId, ULONG size);
    bool sendSubscriberInfo(PCSTR errorFunction);
    void computeInterfaceState(const GUID& interfaceId, WWAN_INTERFACE_STATE& interfaceState);
    bool computeReadyInfo(_WWAN_READY_INFO& readyInfo);
    void computeHomeProvider(_WWAN_PROVIDER& provider);
    ULONG convertToSubscriberInfo(
        const _WWAN_READY_INFO *readyInfo, WWAN_SUBSCRIBER_INFORMATION **info, ULONG *size);
    void reloadMVSetting();

    //
    // Files of the card.
    //
    void resetUiccEFInfo(bool isInitial);
    void queryUiccEFInfo();
    void handleUiccReadRsp(const WWAN_INTF_OP_INFO *result);
    void handleUiccCardInfoRsp(const WWAN_INTF_OP_INFO *result);
    void buildSendUiccAdditionalInfoNotif();
    ULONG getMncLen(ULONG line) const;

    //
    // PIN of the card and personalization of the phone.
    //
    void onUiccPinResultFromModem(ULONG notificationCode, const WWAN_INTF_OP_INFO *result);
    void onUiccPinStateResultFromModem(const WWAN_INTF_OP_INFO *result, const RILUICCLOCKSTATE *lockState);
    void onPersoResultFromModem(const WWAN_INTF_OP_INFO *result, const RILPERSODEACTIVATIONSTATE *state);
    ULONG requestCurrentUiccLockState(const _PIN_REQUEST_METADATA& request);
    ULONG dispatchPIN2PUK2UserInput(const _WWAN_PIN_TYPE& pinType, const std::wstring& pin);
    ULONG LaunchSIMSecurityUX();

    static const WCHAR sc_szExecutorDescription[];

    GUID m_modemId;                                     // 0xBFC0
    ULONG m_executorIndex;                              // 0xBFD0
    ULONG m_unknownBFD4;                                // 0xBFD4: always 0
    _WWAN_RADIO m_radio;                                // 0xBFD8
    WNF_CELL_MODEM_CONFIG_TYPE m_modemConfig;           // 0xBFDC
    CWwanModem *m_modem;                                // 0xC058
    std::wstring m_deviceId;                            // 0xC060
    std::wstring m_deviceIdCdma;                        // 0xC080
    std::wstring m_serviceProviderName;                 // 0xC0A0
    std::wstring m_phoneNumber;                         // 0xC0C0
    WNF_CELL_IMSI_TYPE m_imsi;                          // 0xC0E0
    WNF_CELL_CAN_CONFIGURATION_TYPE m_canConfiguration; // 0xC124
    WWAN_SIGNAL_STATE m_signal;                         // 0xC198
    WNF_CELL_REGISTRATION_STATUS_DETAILS_TYPE m_registrationDetails;    // 0xC1A8
    _WWAN_REGISTRATION_STATE m_registrationState;       // 0xC384
    ULONG m_canState;                                   // 0xC454: CANSTATES
    bool m_isPinEnabled;                                // 0xC458
    std::unique_ptr<wwan::WnfSubscribeHelper> m_canConfigChange;            // 0xC460
    std::unique_ptr<wwan::WnfSubscribeHelper> m_canConfigurationSetChange;  // 0xC468
    WNF_CELL_CAN_CONFIG_TYPE m_canWnfTable;             // 0xC470
    WNF_CELL_PERSO_STATUS_TYPE m_persoStatus;           // 0xC538
    WNF_CELL_SLOT_CONFIG_TYPE m_slotWnfTable;           // 0xC540
    std::unique_ptr<wwan::WnfSubscribeHelper> m_slotStatusChange;           // 0xC560
    std::unique_ptr<wwan::WnfSubscribeHelper> m_slotStatusDetailsChange;    // 0xC568
    std::unique_ptr<wwan::WnfSubscribeHelper> m_pinStateChange;             // 0xC570
    WNF_CELL_UICC_STATUS_TYPE m_slotStatus;             // 0xC578
    WNF_CELL_UICC_PIN_STATE_DETAILS_TYPE m_pinState;    // 0xC57C
    WNF_CELL_PREFERRED_LANGUAGES_TYPE m_languages;      // 0xC588
    WNF_CELL_OPERATOR_LIST_TYPE m_operators;            // 0xC598: never filled
    std::unique_ptr<wwan::WnfSubscribeHelper> m_registrationDetailsChange;  // 0xD068
    std::unique_ptr<wwan::WnfSubscribeHelper> m_signalStrengthChange;       // 0xD070
    std::unique_ptr<wwan::WnfSubscribeHelper> m_configuredLinesChange;      // 0xD078
    std::unique_ptr<wwan::WnfSubscribeHelper> m_canStateChange;             // 0xD080
    std::unique_ptr<wwan::WnfSubscribeHelper> m_imsiChange;                 // 0xD088
    std::unique_ptr<wwan::WnfSubscribeHelper> m_phoneNumberChange;          // 0xD090
    std::unique_ptr<wwan::WnfSubscribeHelper> m_deviceInfoChange;           // 0xD098
    std::unique_ptr<wwan::WnfSubscribeHelper> m_persoStatusChange;          // 0xD0A0
    std::unique_ptr<wwan::WnfSubscribeHelper> m_operatorsChange;            // 0xD0A8
    std::unique_ptr<wwan::WnfSubscribeHelper> m_languagesChange;            // 0xD0B0
    std::unique_ptr<wwan::WnfSubscribeHelper> m_shellReadyChange;           // 0xD0B8
    BOOL m_isShellReady;                                // 0xD0C0
    std::unique_ptr<wwan::WnfSubscribeHelper> m_productReadyChange;         // 0xD0C8
    BOOL m_isProductReady;                              // 0xD0D0
    std::unique_ptr<wwan::WnfSubscribeHelper> m_lockStateChange;            // 0xD0D8
    BOOL m_isDeviceLocked;                              // 0xD0E0
    BOOL m_isSimSecurityUxPending;                      // 0xD0E4: the card may need a PIN
    std::unique_ptr<WWAN_DESTINATION> m_notificationDestination;            // 0xD0E8
    std::list<ULONG> m_additionalInfoRequests;          // 0xD0F0
    bool m_isSlotStatusReceived;                        // 0xD100
    bool m_isImsiReceived;                              // 0xD101
    bool m_isSlotDetailsReceived;                       // 0xD102
    bool m_unknownD103;                                 // 0xD103: only cleared
    bool m_isLanguagesReceived;                         // 0xD104
    ExecRilUiccLineInfo m_lineInfo[2];                  // 0xD108
    ULONG m_efStatus;                                   // 0xD188
    bool m_isEfInfoPartial;                             // 0xD18C
    bool m_isCardInfoReceived;                          // 0xD18D
    RILUICCCARDINFO m_cardInfo;                         // 0xD190
    ULONG m_cardInfoRequestId;                          // 0xD2F0
    BOOL m_isPSRegistrationStatusWanted;                // 0xD2F4
};
