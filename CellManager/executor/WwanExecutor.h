/*++

Module Name:

    WwanExecutor.h

Abstract:

    The part of the WWAN service of build 18908 that the executor for phone
    modems is built on: the base class of the executors, the modem they belong
    to, the subscriptions to state notifications and the interface to
    everything that is still in the WWAN service, IWwanExecutorSink.

--*/

#pragma once

#include <list>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <wrl/client.h>

#include "RoamingFilter.h"
#include "WwanEvents.h"
#include "WwanTypes.h"

class CWwanExecutor;
class WwanTimerWrapper;
struct ISimPinExperience;

//
// Who gets a message inside the service.
//
enum WwanMessageDispatchDestination : int       // names ours
{
    WwanDestinationInterface = 2,
    WwanDestinationInterfaceManager = 4,
    WwanDestinationUiccTimer = 9,
    WwanDestinationSarTimer = 12,
    WwanDestinationPinTimer = 13,
    WwanDestinationAdditionalInterface = 32
};

//
// The notifications of the executor, without those of its commands to the modem
// that nobody but the client gets. Names ours.
//
enum WWAN_NOTIFICATION_CODE : ULONG
{
    // For the interface manager: the description of the interface.
    WwanNotificationInterfaceArrival = 0x00,
    WwanNotificationInterfaceRemoval = 0x01,

    WwanNotificationRegistered = 0x06,          // _WWAN_REGISTRATION_STATE
    WwanNotificationNotRegistered = 0x07,       // _WWAN_REGISTRATION_STATE
    WwanNotificationSubscriberInfo = 0x12,      // WWAN_SUBSCRIBER_INFORMATION
    WwanNotificationPinState = 0x13,            // WWAN_PIN_STATE_NOTIFICATION
    WwanNotificationPinResult = 0x17,           // WWAN_PIN_RESULT_NOTIFICATION
    WwanNotificationSignalState = 0x19,         // WWAN_SIGNAL_STATE
    WwanNotificationRadioState = 0x1C,          // _WWAN_RADIO_STATE
    WwanNotificationInterfaceObject = 0x2C,     // WWAN_INTERFACE_OBJECT
    WwanNotificationUiccBindings = 0x43,        // WWAN_UICC_BINDINGS
    WwanNotificationUiccCardInfo = 0x44,        // WWAN_INTF_OP_INFO, RILUICCCARDINFO
    WwanNotificationUiccFile = 0x45,            // WWAN_INTF_OP_INFO, content
    WwanNotificationModemReset = 0x46,          // BOOL
    WwanNotificationShellReady = 0x4D,
    WwanNotificationUiccAdditionalInfo = 0x58,  // WWAN_INTF_OP_INFO, WWAN_UICC_ADDITIONAL_INFO
    WwanNotificationPcoStatus = 0x63,           // WWAN_PCO_STATUS_NOTIFICATION

    // Results of the modem that go through the executor.
    WwanNotificationUnlockPinResult = 0x66,     // WWAN_INTF_OP_INFO
    WwanNotificationEnablePinResult = 0x67,     // WWAN_INTF_OP_INFO, also for disable
    WwanNotificationChangePinResult = 0x68,     // WWAN_INTF_OP_INFO
    WwanNotificationPinLockState = 0x69,        // WWAN_INTF_OP_INFO, RILUICCLOCKSTATE
    WwanNotificationPersoResult = 0x6A,         // WWAN_INTF_OP_INFO, RILPERSODEACTIVATIONSTATE
    WwanNotificationPin2Input = 0x6B,           // WWAN_PIN2_INPUT_NOTIFICATION
    WwanNotificationSimSecurityAppLaunched = 0x6C,  // WWAN_INTF_OP_INFO
    WwanNotificationExecutorConfigReset = 0x6E  // WWAN_INTF_OP_INFO
};

//
// Operations of SetInformation that the executor does itself. Names ours.
//
const WWAN_INTF_OPCODE WWAN_INTF_OPCODE_SIM_PIN = (WWAN_INTF_OPCODE)0x00;
const WWAN_INTF_OPCODE WWAN_INTF_OPCODE_RADIO_STATE = (WWAN_INTF_OPCODE)0x01;
const WWAN_INTF_OPCODE WWAN_INTF_OPCODE_PREFERRED_PROVIDERS = (WWAN_INTF_OPCODE)0x02;
const WWAN_INTF_OPCODE WWAN_INTF_OPCODE_VENDOR_SPECIFIC = (WWAN_INTF_OPCODE)0x06;
const WWAN_INTF_OPCODE WWAN_INTF_OPCODE_SOFTSWAP = (WWAN_INTF_OPCODE)0x15;
const WWAN_INTF_OPCODE WWAN_INTF_OPCODE_RESET_MODEM = (WWAN_INTF_OPCODE)0x16;

//
// Events of the miniport that WwanTypes.h does not have.
//
const WWAN_EVENT_CODE WwanEventCodeReadyInfo = (WWAN_EVENT_CODE)2;

//
// Requests to the miniport.
//
const ULONG WwanRequestCodeRegisterState = 9;
const ULONG WwanRequestCodePcoStatus = 0x3E;

struct WWAN_DESTINATION                         // name ours
{
    ULONG Destination;                          // 0x00
    GUID InterfaceGuid;                         // 0x04
};
static_assert(sizeof(WWAN_DESTINATION) == 0x14, "WWAN_DESTINATION");

//
// The state of a connection. Only the beginning, the rest is not known here.
//
struct _WWAN_CONNECTION_ISTREAM_DATA
{
    ULONG unknown00;                            // 0x00
    BYTE ConnectionState[24];                   // 0x04
    ULONG Status;                               // 0x1C
};
static_assert(FIELD_OFFSET(_WWAN_CONNECTION_ISTREAM_DATA, Status) == 0x1C, "_WWAN_CONNECTION_ISTREAM_DATA");

//
// Everything an executor needs from the outside. An integration implements it
// and gives it to CWwanManager::SetExecutorSink before it creates the first
// modem. Return values are Windows error codes unless stated otherwise.
//
// The executor has no lock. As in the WWAN service, one thread has to make the
// calls that change it: CWwanManager::OnWnfNotification, OnNdisNotification,
// OnWwanNotification and the requests of the clients. The answers of the modem
// (WwanAsyncCellularCommand) come on other threads; they only use
// SendNotification.
//
class IWwanExecutorSink
{
public:
    virtual ~IWwanExecutorSink() = default;

    //
    // A message to the clients of the service. The header, if any, precedes the
    // data. The memory is only valid during the call.
    //
    // The executor is a client itself: a message for WwanDestinationInterface
    // has to go into the queue of the thread above, too, and from there to
    // OnWwanNotification of the executor with this interface. Without that no
    // PIN operation and no query of the files of the card gets its result. The
    // executor needs the codes 0x44, 0x45, 0x66 to 0x6A and 0x6C.
    //
    virtual void SendNotification(
        ULONG destination,
        ULONG notificationCode,
        const GUID& interfaceId,
        ULONG headerSize,
        const void *header,
        ULONG dataSize,
        const void *data) = 0;

    //
    // Puts a WNF change into the queue, from where it goes to
    // CWwanManager::OnWnfNotification with the same values. The data has to be
    // copied.
    //
    virtual ULONG QueueWnfMessage(
        const GUID& target, WNF_STATE_NAME stateName, const void *data, ULONG dataSize) = 0;

    //
    // A request to the miniport, code is one of WwanRequestCode. The answer comes
    // back through OnNdisNotification of the executor, with the handle of the
    // request as TransactionHandle. A timeout of -1 is the default one.
    //
    virtual ULONG SendRequest(
        const GUID& interfaceId,
        ULONG code,
        WWAN_SETQUERY_TYPE type,
        const WWAN_REQUEST_CONTEXT& context,
        ULONG dataSize,
        const void *data,
        ULONGLONG *requestHandle,
        int timeout) = 0;

    //
    // The context of a request that is still in flight. extra is a number the
    // service keeps for some requests about connections, 0 for all others.
    // false: no such request.
    //
    virtual bool GetRequestContext(ULONGLONG requestHandle, WWAN_REQUEST_CONTEXT *context, ULONG *extra) = 0;

    //
    // Puts the end of a timer into the queue, from where it goes to
    // OnTimerExpiration of the executor with the same values.
    //
    virtual ULONG QueueTimeExpiredEvent(const GUID& interfaceId, ULONG destination, ULONG timerId) = 0;

    //
    // Data connections, as the miniport last reported them. The memory of the
    // connection object is from WwanMemAlloc.
    //
    virtual void GetPacketService(const GUID& interfaceId, _WWAN_PACKET_SERVICE& packetService) = 0;
    virtual ULONG GetConnectionObject(
        const GUID& interfaceId, ULONG *size, _WWAN_CONNECTION_ISTREAM_DATA **object) = 0;
    virtual bool IsActivated(const GUID& interfaceId) = 0;
    virtual bool IsDataActive(const GUID& interfaceId) = 0;

    //
    // What the data part got from CellManager.
    //
    virtual void OnCanConfigurationChange(
        const GUID& interfaceId, const WNF_CELL_CAN_CONFIGURATION_TYPE *configuration) = 0;
    virtual void OnCanImsiChange(const GUID& interfaceId, const WNF_CELL_IMSI_TYPE *imsi) = 0;
    virtual void OnCanRegistrationChange(
        const GUID& interfaceId, const WNF_CELL_REGISTRATION_STATUS_DETAILS_TYPE *details) = 0;

    //
    // The provisioning has done a part of its work. turn has one number, with
    // details three: turn, result and sequence number. Returns true when the
    // settings of the operator are complete.
    //
    // The service did so for every turn without details. With details it did
    // so for turn 7, if it had started the provisioning itself and the sequence
    // number was not older than its own.
    //
    virtual bool OnMVProvTurnComplete(const GUID& interfaceId, bool hasDetails, const ULONG *turn) = 0;

    //
    // The setting of the operator for IMS in other networks, from the profiles.
    // false: not known, the modem keeps its own.
    //
    virtual bool GetImsRoaming(const GUID& interfaceId, ULONG *imsRoaming) = 0;
};

void WwanNhNotificationDispatcherWithHeader(
    ULONG destination,
    ULONG notificationCode,
    const GUID& interfaceId,
    ULONG headerSize,
    const void *header,
    ULONG dataSize,
    const void *data);

//
// Text events of level verbose. Only the executor writes them.
//
void WwanLogVerbose(PCSTR function, const GUID *interfaceId, PCWSTR format, ...);

//
// The results of CellManager as Windows error code and as status of the service.
//
inline ULONG WwanErrorFromHResult(HRESULT hr)
{
    if (SUCCEEDED(hr))
    {
        return ERROR_SUCCESS;
    }
    return (HRESULT_FACILITY(hr) == FACILITY_WIN32) ? HRESULT_CODE(hr) : (ULONG)hr;
}

inline ULONG WwanStatusFromHResult(HRESULT hr)
{
    if (SUCCEEDED(hr))
    {
        return ERROR_SUCCESS;
    }
    return (hr == E_ABORT) ? WWAN_STATUS_TIMEOUT : WWAN_STATUS_FAILURE;
}

namespace wwan
{

//
// A subscription. Every change goes to the executor or modem with the GUID as
// a message.
//
class WnfSubscribeHelper
{
public:
    WnfSubscribeHelper(const GUID& target, WNF_STATE_NAME stateName);
    ~WnfSubscribeHelper();

    WnfSubscribeHelper(const WnfSubscribeHelper&) = delete;
    WnfSubscribeHelper& operator=(const WnfSubscribeHelper&) = delete;

    bool HasStateName(WNF_STATE_NAME stateName) const;
    ULONG Start();
    ULONG Stop();

private:
    static NTSTATUS NTAPI _WnfNotificationCallback(
        WNF_STATE_NAME stateName,
        WNF_CHANGE_STAMP changeStamp,
        PWNF_TYPE_ID typeId,
        PVOID context,
        const void *buffer,
        ULONG length);

    static VOID NTAPI _UnsubscribeCompleted(PVOID context);

    CRITICAL_SECTION m_lock;                    // 0x00
    WNF_STATE_NAME m_stateName;                 // 0x28
    PVOID m_subscription;                       // 0x30
    HANDLE m_unsubscribed;                      // 0x38
    GUID m_target;                              // 0x40
};

}

class CWnfNotifiable
{
public:
    virtual void OnWnfNotification(const GUID& target, WNF_STATE_NAME stateName, const void *data, ULONG dataSize) = 0;

protected:
    ~CWnfNotifiable() = default;
};

//
// What the parts of an executor share.
//
class CWwanInterface
{
public:
    const GUID& GetInterfaceId() const
    {
        return m_interfaceId;
    }

    _WWAN_INTERFACE_TYPE GetInterfaceType() const
    {
        return m_interfaceType;
    }

    static ULONG SendRequest(
        const GUID& interfaceId,
        ULONG code,
        WWAN_SETQUERY_TYPE type,
        const void *data,
        ULONG dataSize,
        ULONG api,
        ULONG *requestId,
        ULONGLONG sourceHandle,
        ULONGLONG *requestHandle,
        BOOL log,
        int timeout);

protected:
    CWwanInterface(
        const GUID& interfaceId,
        _WWAN_INTERFACE_TYPE interfaceType,
        const _WWAN_DRIVER_CAPS& driverCaps,
        const _WWAN_DEVICE_CAPS& deviceCaps);
    ~CWwanInterface();

    // Offsets from the GUID.
    GUID m_interfaceId;                                 // 0x00
    _WWAN_DRIVER_CAPS m_driverCaps;                     // 0x10
    _WWAN_READY_INFO m_miniportReadyInfo;               // 0x20: the last one the miniport reported
    _WWAN_INTERFACE_TYPE m_interfaceType;               // 0x90
    std::unique_ptr<WWAN_DESTINATION> m_destination;    // 0x98
    std::unique_ptr<_WWAN_DEVICE_CAPS> m_deviceCaps;    // 0xA0
    std::unique_ptr<CRoamingFilter> m_roamingFilter;    // 0xA8
    std::shared_ptr<CellManager::CSettings> m_settings; // 0xB0: always empty
};

//
// How far an operation on the PIN of the card is. Tells whether the app that
// asks for the PIN may start, and goes to the telemetry.
//
struct WwanPinOperationState
{
    ULONG AppRequestState;                      // 0x08
    ULONG SimSecurityState;                     // 0x0C
    ULONG ModemState;                           // 0x10
    ULONG UserActionState;                      // 0x14
};

enum WWAN_PIN_OPERATION_STATE : ULONG           // names ours
{
    WwanPinOperationStateNone = 0,
    WwanPinOperationStateAppRequested = 1,
    WwanPinOperationStateModemPin = 4,
    WwanPinOperationStateModemPuk = 6,
    WwanPinOperationStateModemEnablement = 10,
    WwanPinOperationStateAppLaunching = 11,
    WwanPinOperationStateAppLaunched = 12,
    WwanPinOperationStateUserOther = 13,
    WwanPinOperationStateAppFailed = 14,
    WwanPinOperationStateUserEnter = 15,
    WwanPinOperationStateUserEntered = 16,
    WwanPinOperationStateUserChange = 17,
    WwanPinOperationStateUserEnablement = 19,
    WwanPinOperationStateUserEnabled = 22
};

//
// The operations on the PIN that wait for their result.
//
class CWwanPinCommon : public CWwanInterface
{
public:
    struct _PIN_REQUEST_METADATA
    {
        bool FromModem;                         // 0x00: the modem has not answered yet
        ULONG RequestId;                        // 0x04
        ULONG FollowUpRequestId;                // 0x08: of the query of the state after a failure
        _WWAN_PIN_TYPE PinType;                 // 0x0C
        _WWAN_PIN_OPERATION PinOperation;       // 0x10
    };
    static_assert(sizeof(_PIN_REQUEST_METADATA) == 0x14, "_PIN_REQUEST_METADATA");

    //
    // isFollowUp: the id is that of the query of the state.
    //
    bool GetRequestMetadata(const ULONG& requestId, const bool& isFollowUp, _PIN_REQUEST_METADATA& metadata) const;
    void RemoveRequest(const ULONG& requestId, const bool& isFollowUp);

    void OnTimerExpiration(ULONG destination, const GUID *interfaceId, ULONG timerId);

protected:
    CWwanPinCommon(
        const GUID& interfaceId,
        _WWAN_INTERFACE_TYPE interfaceType,
        const _WWAN_DRIVER_CAPS& driverCaps,
        const _WWAN_DEVICE_CAPS& deviceCaps);
    ~CWwanPinCommon();

    ULONG TryLaunchSIMSecurityUX(
        const _WWAN_PIN_ACTION *pinAction, const _WWAN_PIN_INFO *pinInfo, ULONG64 sourceHandle, ULONG *requestId);
    bool IsPinStateReadyForSimSecurityAppLaunch(const _WWAN_PIN_INFO *pinInfo);
    void UpdateOnSIMSecurityAppStateChange(ULONG state);

    //
    // The app runs, or did not start.
    //
    void UpdateOnSIMSecurityAppStateChange(const WWAN_INTF_OP_INFO *result);

    std::list<_PIN_REQUEST_METADATA> m_pinRequests;             // 0x10
    std::shared_ptr<WwanTimerWrapper> m_simSecurityTimer;       // 0x20, there the object itself
    Microsoft::WRL::ComPtr<ISimPinExperience> m_simPinExperience;       // 0x98

private:
    struct SIM_SECURITY_LAUNCH;
    class LaunchTask;

    static ULONG CreateAppArguments(
        const GUID& interfaceId, const _WWAN_PIN_ACTION *pinAction, std::wstring& arguments);
    static ULONG LaunchSIMSecurityAppInternal(const SIM_SECURITY_LAUNCH& launch);
    static bool IsRequest(const _PIN_REQUEST_METADATA& request, ULONG requestId, bool isFollowUp);
};

//
// An interface of the WWAN service. The calls of the clients arrive in the
// virtual functions; most return at once with the id of a request whose result
// comes as a notification.
//
class CWwanExecutor :
    public CWnfNotifiable,
    public CWwanPinCommon
{
public:
    void getCellularVoiceCanGuid(GUID& canId) const;

    virtual ~CWwanExecutor();

    virtual ULONG SetInformation(
        const GUID *interfaceId,
        WWAN_INTF_OPCODE opcode,
        ULONG dataSize,
        const BYTE *data,
        ULONG64 sourceHandle,
        ULONG *requestId,
        ULONG *reasonCode);
    virtual void Initialize(const void *data, ULONG dataSize) = 0;
    virtual ULONG Scan(ULONG *requestId, ULONG *reasonCode, ULONG flags) = 0;
    virtual ULONG Register(
        _WWAN_REGISTER_MODE mode, PCWSTR providerId, ULONG dataClass, ULONG *requestId, ULONG *reasonCode) = 0;

    //
    // Device services.
    //
    virtual ULONG QueryDeviceServiceInterfaces(void *context) = 0;
    virtual ULONG EnumerateDeviceServices(
        ULONG count, _WWAN_DEVICE_SERVICE_INFO *services, _WWAN_INTERFACE_DEVICE_SERVICES_INFO *info, void *context) = 0;
    virtual ULONG OpenDeviceServiceCommandSession(void *context, const GUID *deviceService, ULONG *sessionId) = 0;
    virtual ULONG CloseDeviceServiceCommandSession(void *context, const GUID *deviceService, ULONG *requestId) = 0;
    virtual ULONG CloseAllDeviceServiceCommandSessions(void *context, ULONG *requestId) = 0;
    virtual ULONG SendDeviceServiceCommand(
        void *context, const GUID *deviceService, WWAN_SETQUERY_TYPE type, ULONG command, ULONG dataSize,
        const BYTE *data, ULONG *requestId) = 0;
    virtual ULONG QueryDeviceServiceSupportedCommands(void *context, const GUID *deviceService, ULONG *requestId) = 0;
    virtual ULONG AllocateDeviceServiceDataSession(const GUID *deviceService, ULONG *sessionId) = 0;
    virtual ULONG DeallocateDeviceServiceDataSession(ULONG sessionId) = 0;
    virtual ULONG OpenDeviceServiceDataSession(ULONG sessionId, ULONG *requestId) = 0;
    virtual ULONG CloseDeviceServiceDataSession(ULONG sessionId, ULONG *requestId) = 0;
    virtual ULONG WriteDeviceServiceSessionData(
        ULONG sessionId, ULONG dataSize, const BYTE *data, ULONG *requestId) = 0;
    virtual ULONG ChangeDeviceServiceSubscribeEvents(
        void *context, WWAN_API_TYPE api, const GUID *deviceService, ULONG *requestId) = 0;
    virtual ULONG ValidateDeviceServiceAccess(const GUID *deviceService, void *context) = 0;

    //
    // Firmware of several operators.
    //
    virtual BOOL IsDSFirmwareIDPresent() = 0;
    virtual BOOL MultiCarrierHandleDeviceRebootRemoval() = 0;
    virtual ULONG MultiCarrierPreRebootHandling() = 0;
    virtual BOOL MultiCarrierHandleDeviceRebootArrival() = 0;
    virtual ULONG MultiCarrierPostRebootHandling() = 0;

    virtual ULONG DoSimPinOperation(
        _WWAN_PIN_ACTION *pinAction, ULONG64 sourceHandle, ULONG *requestId, ULONG *reasonCode) = 0;
    virtual ULONG DoRadioState(_WWAN_RADIO radio, ULONG *requestId, ULONG *reasonCode) = 0;
    virtual ULONG DoSetPreferredProviders(
        WWAN_PREFERRED_PROVIDER_LIST *providers, ULONG size, ULONG *requestId, ULONG *reasonCode) = 0;
    virtual ULONG DoVendorSpecific(
        _WWAN_VENDOR_SPECIFIC *data, ULONG dataSize, ULONG *requestId, ULONG *reasonCode) = 0;
    virtual ULONG DoSetHomeProvider(_WWAN_PROVIDER2 *provider, ULONG *requestId) = 0;
    virtual ULONG DoSoftswap(ULONG dataSize, const BYTE *data, ULONG *requestId, ULONG *reasonCode) = 0;
    virtual ULONG DoResetModem(ULONG dataSize, const BYTE *data, ULONG *requestId, ULONG *reasonCode) = 0;

    virtual ULONG GetWwanInterfaceObject(
        const GUID *interfaceId, WWAN_INTERFACE_OBJECT **object, ULONG *size, const WWAN_EVENT *event) = 0;
    virtual ULONG GetConnectionObject(const GUID *interfaceId, _WWAN_CONNECTION_ISTREAM_DATA **object) = 0;
    virtual ULONG RequestPinState(ULONG *requestId) = 0;
    virtual ULONG GetPinState(_WWAN_PIN_INFO **pinInfo) = 0;
    virtual ULONG GetRadioState(_WWAN_RADIO_STATE *radioState) = 0;
    virtual ULONG GetRadioInfo(_WWAN_RADIO_MODE *radioMode) = 0;
    virtual ULONG GetSubsInfo(WWAN_SUBSCRIBER_INFORMATION **info, ULONG *size) = 0;
    virtual ULONG GetVoiceDomain(ULONG *requestId) = 0;
    virtual ULONG GetImsCapabilities(ULONG *requestId) = 0;
    virtual ULONG GetUiccInfo(ULONG *requestId) = 0;
    virtual ULONG GetUiccAdditionalInfo(ULONG *requestId) = 0;
    virtual ULONG GetUiccFile(ULONG *requestId, WWAN_UICCFILE_DESCRIPTION *description) = 0;
    virtual ULONG GetModemConfigMode(_WWAN_MODEM_CONFIG_MODE *mode) = 0;
    virtual ULONG GetCellInformation(ULONG *requestId) = 0;
    virtual ULONG GetPcoData(ULONG *requestId) = 0;

    //
    // Events of the miniport and messages of the service. In the service they
    // went on to the parts for connections, SAR and card slots; the caller has to
    // see to that now.
    //
    virtual void OnNdisNotification(const WWAN_EVENT *event, const GUID *interfaceId);
    virtual void OnWwanNotification(const _L2_NOTIFICATION_DATA *notification) = 0;

    virtual ULONG GetReadyInfo(_WWAN_READY_INFO& readyInfo) = 0;
    virtual ULONG GetRegistrationState(_WWAN_REGISTRATION_STATE& registrationState) = 0;
    virtual ULONG GetHomeProvider(_WWAN_PROVIDER& provider) = 0;
    virtual ULONG GetRadioId(PWSTR radioId, ULONG length) = 0;
    virtual ULONG GetInterfaceState(const GUID *interfaceId, WWAN_INTERFACE_STATE& interfaceState) = 0;
    virtual ULONG GetUiccBindings(WWAN_UICC_BINDINGS& bindings) = 0;
    virtual ULONG GetUiccRecordStatus(ULONG *requestId, WWAN_UICCFILE_DESCRIPTION *description) = 0;

    virtual ULONG SmsSend(_WWAN_SMS_FORMAT format, ULONG size, const BYTE *message, ULONG *requestId) = 0;
    virtual ULONG SmsRead(_WWAN_SMS_READ *read, ULONG *requestId) = 0;
    virtual ULONG SmsDelete(_WWAN_SMS_FILTER *filter, ULONG *requestId) = 0;
    virtual ULONG SmsSetConfiguration(_WWAN_SET_SMS_CONFIGURATION *configuration, ULONG *requestId) = 0;
    virtual ULONG GetUssdRequestOwnership(const _WWAN_USSD_REQUEST *request, WWAN_SESSION_OWNERSHIP *ownership) = 0;
    virtual ULONG RequestUssd(const _WWAN_USSD_REQUEST *request) = 0;

    virtual void OnModemPowerStateChangedNotification(_WWAN_RADIO radio) = 0;
    virtual ULONG WwanModemLoggingAction(
        WWAN_MODEM_OPCODE opcode, ULONG dataSize, const ULONG *data, ULONG *requestId, ULONG *reasonCode) = 0;
    virtual ULONG Preshutdown(ULONG *requestId) = 0;

    //
    // Prepares the modem for the card in another slot. In the service this
    // preceded the request for the slots (UICC slot mapping) to the miniport,
    // which had to wait for WwanNotificationExecutorConfigReset.
    //
    virtual ULONG ResetExecutorConfig(ULONG *requestId) = 0;

    ULONG GetExecutorIndex() const
    {
        return m_dataExecutorIndex;
    }

    WwanPinOperationState& GetPinOperationState()
    {
        return m_pinOperationState;
    }

protected:
    CWwanExecutor(
        const GUID& interfaceId,
        ULONG modemIndex,
        ULONG executorIndex,
        const _WWAN_DRIVER_CAPS& driverCaps,
        const _WWAN_DEVICE_CAPS& deviceCaps,
        _WWAN_INTERFACE_TYPE interfaceType,
        const ModemOptionalFeatures& optionalFeatures);

    //
    // Tells the clients all that is known about the interface.
    //
    void SendIStreamNotification(const GUID *interfaceId, const WWAN_EVENT *event);
    void _InitApiObject(WWAN_INTERFACE_OBJECT *object, const WWAN_EVENT *event);

    void ETW_UICCOperationResult(const ULONG *requestId, PCSTR operation, ULONG status);
    static bool shallWeProcessDSNotification(const WWAN_EVENT *event);
    ULONG UpdatePinOperationStateOnRquest(const _WWAN_PIN_OPERATION& operation, const int& launchApp);

    static IWwanExecutorSink& Sink()
    {
        return *CWwanManager::GetExecutorSink();
    }

    // Offsets in the executor.
    ULONG m_dataModemIndex;                             // 0x3168
    ULONG m_dataExecutorIndex;                          // 0x316C
    ModemOptionalFeatures m_optionalFeatures;           // 0x31D0
    WwanPinOperationState m_pinOperationState;          // 0x9BC8
    bool m_isInitialized;                               // 0xBFA0

private:
    std::unique_ptr<wwan::WnfSubscribeHelper> m_provisioningComplete;   // 0xBFB0
};

//
// A modem and its interfaces.
//
struct GuidLessThan
{
    bool operator()(const GUID& left, const GUID& right) const
    {
        return memcmp(&left, &right, sizeof(GUID)) < 0;
    }
};

class CWwanModem : public CWnfNotifiable
{
public:
    CWwanModem(const GUID& modemId, ULONG modemIndex, const _WWAN_DRIVER_CAPS& driverCaps);
    virtual ~CWwanModem();

    //
    // Creates the executor of an interface. An interface of another type than
    // 2, 3 and 5 has the executor for modems that the miniport controls, which
    // the service still has; this returns nothing for it.
    //
    std::shared_ptr<CWwanExecutor> AddExecutor(
        const GUID& interfaceId,
        ULONG executorIndex,
        const _WWAN_DEVICE_CAPS& deviceCaps,
        _WWAN_INTERFACE_TYPE interfaceType,
        const ModemOptionalFeatures& optionalFeatures);
    void RemoveExecutor(const GUID& interfaceId);

    void OnWnfNotification(const GUID& target, WNF_STATE_NAME stateName, const void *data, ULONG dataSize) override;

    //
    // The CAN of an interface went on or off. With several interfaces the modem
    // stays on as long as one of them is.
    //
    void OnExecutorPowerStateChange(const GUID& interfaceId, const _WWAN_RADIO& radio);

    MODEMPOWERSTATE GetPowerState() const
    {
        return m_powerState;
    }

private:
    bool IsModemConfig(WNF_STATE_NAME stateName, ULONG dataSize) const;
    void onSystemConfigPublished(const WNF_CELL_SYSTEM_CONFIG_TYPE *systemConfig);
    void onModemConfigPublished(const WNF_CELL_MODEM_CONFIG_TYPE *modemConfig);
    void onModemPower(MODEMPOWERSTATE powerState);
    void initialize();

    GUID m_modemId;                                     // 0x08
    ULONG m_modemIndex;                                 // 0x18
    std::unique_ptr<wwan::WnfSubscribeHelper> m_systemConfig;   // 0x20
    WNF_CELL_MODEM_CONFIG_TYPE m_modemConfig;           // 0x28
    bool m_isInitialized;                               // 0xA0
    _WWAN_DRIVER_CAPS m_driverCaps;                     // 0xA4
    std::map<GUID, std::shared_ptr<CWwanExecutor>, GuidLessThan> m_executors;   // 0xB0
    std::unique_ptr<wwan::WnfSubscribeHelper> m_powerStateChange;       // 0xC0
    std::unique_ptr<wwan::WnfSubscribeHelper> m_radioTypeChange;        // 0xC8
    std::unique_ptr<wwan::WnfSubscribeHelper> m_resetStateChange;       // 0xD0
    std::vector<std::unique_ptr<wwan::WnfSubscribeHelper>> m_modemConfigs;  // 0xE0
    MODEMPOWERSTATE m_powerState;                       // 0xF8
    ULONG m_radioType;                                  // 0xFC
    ULONG m_resetState;                                 // 0x100
};
