/*++

Module Name:

    WwanExecutorRil.cpp

Abstract:

    Life of the executor of a phone modem, and where the states of CellManager,
    the events of the miniport and the results of the modem go.

--*/

#include "pch.h"
#include "CellService.h"
#include "WwanExecutorRil.h"

//
// The shell of the phone can show something. The name of the state is not known.
//
static const WNF_STATE_NAME WNF_SHELL_READY = { 0xA3BC3875, 0x418A063E };

namespace
{
//
// Commands of the device service for the suspension of data.
//
const ULONG DataSuspensionCommand = 0xBEEF1001;
const ULONG DataSuspensionResponse = 0xCEEF1001;
const ULONG DataSuspensionEvent = 0xDEEF1001;

struct DATA_SUSPENSION_EVENT                    // in WWAN_EVENT.Data
{
    BYTE unknown00[16];
    ULONG Command;                              // 0x10
    ULONG PayloadSize;                          // 0x14
    ULONG State;                                // 0x18: 0 = data is suspended
};
static_assert(sizeof(DATA_SUSPENSION_EVENT) == 0x1C, "DATA_SUSPENSION_EVENT");

bool IsState(const WNF_STATE_NAME& left, const WNF_STATE_NAME& right)
{
    return memcmp(&left, &right, sizeof(left)) == 0;
}

PCWSTR NameOrDefault(const RILOPERATORNAMES& names, DWORD param, PCWSTR name)
{
    return ((names.dwParams & param) != 0) ? name : L"(noavail)";
}

void ReportDataSuspension(ULONG executorIndex, ULONG state)
{
    CellService *cellService = CellService::GetServiceInstance();
    if (cellService != nullptr)
    {
        cellService->OnDataSuspensionChanged(executorIndex, state == 0);
    }
}
}

const WCHAR CWwanExecutorRil::sc_szExecutorDescription[] = L"Mobile Broadband Adapter (RIL)";

CWwanExecutorRil::CWwanExecutorRil(
    CWwanModem *modem,
    const GUID& interfaceId,
    const GUID& modemId,
    ULONG modemIndex,
    ULONG executorIndex,
    const _WWAN_DRIVER_CAPS& driverCaps,
    const _WWAN_DEVICE_CAPS& deviceCaps,
    _WWAN_INTERFACE_TYPE interfaceType,
    const ModemOptionalFeatures& optionalFeatures) :
    CWwanExecutor(
        interfaceId, modemIndex, executorIndex, driverCaps, deviceCaps, interfaceType, optionalFeatures),
    m_modemId(modemId),
    m_executorIndex(executorIndex),
    m_unknownBFD4(0),
    m_radio(WwanRadioOff),
    m_modemConfig{},
    m_modem(modem),
    m_imsi{},
    m_canConfiguration{},
    m_signal{},
    m_registrationDetails{},
    m_registrationState{},
    m_canState(0),
    m_isPinEnabled(false),
    m_canWnfTable{},
    m_persoStatus{},
    m_slotWnfTable{},
    m_slotStatus{},
    m_pinState{ RIL_UICCKEYREF_NEV, 0, 0 },
    m_languages{},
    m_operators{},
    m_isShellReady(FALSE),
    m_isProductReady(FALSE),
    m_isDeviceLocked(TRUE),
    m_isSimSecurityUxPending(FALSE),
    m_isSlotStatusReceived(false),
    m_isImsiReceived(false),
    m_isSlotDetailsReceived(false),
    m_unknownD103(false),
    m_isLanguagesReceived(false),
    m_efStatus(0),
    m_isEfInfoPartial(false),
    m_isCardInfoReceived(false),
    m_cardInfo{},
    m_cardInfoRequestId(0),
    m_isPSRegistrationStatusWanted(FALSE)
{
    CELL_ASSERT(m_modem != nullptr);

    m_notificationDestination = std::make_unique<WWAN_DESTINATION>();
    m_notificationDestination->Destination = WwanDestinationInterface;
    m_notificationDestination->InterfaceGuid = interfaceId;

    resetUiccEFInfo(true);
}

CWwanExecutorRil::~CWwanExecutorRil()
{
    m_additionalInfoRequests.clear();
    WwanNhNotificationDispatcherWithHeader(
        WwanDestinationInterfaceManager, WwanNotificationInterfaceRemoval, m_interfaceId, 0, nullptr,
        sizeof(sc_szExecutorDescription), sc_szExecutorDescription);
}

//
// Configuration. The modem tells the names of the CANs, a CAN those of its
// states, and the card in the CAN those of its slot.
//
ULONG CWwanExecutorRil::Subscribe(
    std::unique_ptr<wwan::WnfSubscribeHelper>& subscription, const WNF_STATE_NAME& stateName)
{
    subscription = std::make_unique<wwan::WnfSubscribeHelper>(m_interfaceId, stateName);
    return subscription->Start();
}

void CWwanExecutorRil::Initialize(const void *data, ULONG dataSize)
{
    WwanLog::Info(
        "CWwanExecutorRil::Initialize", &m_interfaceId,
        L"cData %d sizeof WNF_CELL_MODEM_CONFIG_TYPE %d pData 0x%x fInitialized %d.", dataSize,
        (ULONG)sizeof(WNF_CELL_MODEM_CONFIG_TYPE), (ULONG)(ULONG_PTR)data, m_isInitialized);

    CELL_ASSERT(dataSize == sizeof(WNF_CELL_MODEM_CONFIG_TYPE));
    if ((data == nullptr) || (dataSize < sizeof(WNF_CELL_MODEM_CONFIG_TYPE)))
    {
        MicrosoftTelemetryAssertTriggeredNoArgs();
        return;
    }

    m_modemConfig = *static_cast<const WNF_CELL_MODEM_CONFIG_TYPE *>(data);
    Subscribe(m_canConfigurationSetChange, m_modemConfig.CanConfigurationSetComplete);
    Subscribe(m_shellReadyChange, WNF_SHELL_READY);
    Subscribe(m_productReadyChange, WNF_CSHL_PRODUCT_READY);
    Subscribe(m_lockStateChange, WNF_SHEL_LOCKSTATE);

    if (!m_isInitialized)
    {
        WwanNhNotificationDispatcherWithHeader(
            WwanDestinationInterfaceManager, WwanNotificationInterfaceArrival, m_interfaceId, 0, nullptr,
            sizeof(sc_szExecutorDescription), sc_szExecutorDescription);
    }
    m_isInitialized = true;
}

void CWwanExecutorRil::onCanConfigurationSetComplete()
{
    WwanLog::Info(
        "CWwanExecutorRil::onCanConfigurationSetComplete", nullptr, L"onCanConfigurationSetComplete");
    Subscribe(m_canConfigChange, m_modemConfig.CanConfig[m_executorIndex]);
}

void CWwanExecutorRil::onCanWnfsTable(const WNF_CELL_CAN_CONFIG_TYPE *canConfig)
{
    m_canWnfTable = *canConfig;
    WwanLog::Info(
        "CWwanExecutorRil::onCanWnfsTable", nullptr, L"start subscribing to the wfns in m_canWnfTable");

    Subscribe(m_deviceInfoChange, m_canWnfTable.DeviceInfo);
    Subscribe(m_configuredLinesChange, m_canWnfTable.ConfiguredLines);
    Subscribe(m_registrationDetailsChange, m_canWnfTable.RegistrationStatusDetails);
    Subscribe(m_signalStrengthChange, m_canWnfTable.SignalStrengthDetails);
    Subscribe(m_canStateChange, m_canWnfTable.CanState);
    Subscribe(m_phoneNumberChange, m_canWnfTable.PhoneNumber);
    Subscribe(m_operatorsChange, m_canWnfTable.AvailableOperators);
    Subscribe(m_persoStatusChange, m_canWnfTable.PersoStatus);
}

//
// Another card, or none.
//
void CWwanExecutorRil::onCanConfiguration(const WNF_CELL_CAN_CONFIGURATION_TYPE *configuration)
{
    m_canConfiguration = *configuration;

    if (m_canConfiguration.dwSlotIndex < CELL_MAX_SLOTS)
    {
        ULONG size = 0;
        HRESULT hr = WnfRepository::_ReadValue(
            m_modemConfig.SlotConfig[m_canConfiguration.dwSlotIndex], &m_slotWnfTable, sizeof(m_slotWnfTable), size,
            nullptr);
        if (FAILED(hr) || (size != sizeof(m_slotWnfTable)))
        {
            WwanLog::Error(
                "CWwanExecutorRil::onCanConfiguration", nullptr,
                L"Error reading slot config table. hr = [0x08%x], bytesRead = [%d]", hr, size);
            return;
        }

        if (m_canConfiguration.cLines != 0)
        {
            ULONG error = Subscribe(m_slotStatusChange, m_slotWnfTable.UiccStatus);
            if ((error & 0x80000000) != 0)
            {
                WwanLog::Error(
                    "CWwanExecutorRil::onCanConfiguration", nullptr,
                    L"Error trying to subscribe to slot state hr = [0x08%x]", error);
                MicrosoftTelemetryAssertTriggeredNoArgs();
            }
            Subscribe(m_pinStateChange, m_slotWnfTable.UiccPinState);
        }
        else
        {
            //
            // The clients hear nothing of the state of a card without lines.
            //
            WNF_CELL_UICC_STATUS_TYPE slotStatus = {};
            size = 0;
            hr = WnfRepository::_ReadValue(
                m_slotWnfTable.UiccStatus, &slotStatus, sizeof(slotStatus), size, nullptr);
            if (SUCCEEDED(hr) && (size == sizeof(slotStatus)))
            {
                m_slotStatus = slotStatus;
                if (slotStatus == WNF_CELL_UICC_STATUS_PIN_VERIFIED)
                {
                    m_isPinEnabled = true;
                }
                else if (slotStatus == WNF_CELL_UICC_STATUS_NO_PIN)
                {
                    m_isPinEnabled = false;
                }
            }
            else
            {
                WwanLog::Error(
                    "CWwanExecutorRil::onCanConfiguration", nullptr,
                    L"Error trying to read the slot state hr = [0x08%x]", hr);
            }
        }

        m_isCardInfoReceived = false;
        m_isLanguagesReceived = false;
        m_unknownD103 = false;
        m_isSlotDetailsReceived = false;
        m_isImsiReceived = false;
        m_isSlotStatusReceived = false;
        resetUiccEFInfo(false);
    }

    WwanLog::Info(
        "CWwanExecutorRil::onCanConfiguration", nullptr, L"cLines =[%d], dwSlotAffinity = [%d]",
        configuration->cLines, configuration->dwSlotIndex);
    Sink().OnCanConfigurationChange(m_interfaceId, configuration);

    WwanLog::Info(
        "CWwanDataExecutorState::OnCanRegChange", nullptr, L" nNumberOfRegistrations %d.",
        m_registrationDetails.cStatus);
    for (ULONG i = 0; i < m_registrationDetails.cStatus; i++)
    {
        WwanLog::Info(
            "CWwanDataExecutorState::OnCanRegChange", nullptr, L"OnCanRegChange: reg#%d, reg statue 0x%x", i,
            m_registrationDetails.Status[i].dwRegStatus);
    }
    Sink().OnCanRegistrationChange(m_interfaceId, &m_registrationDetails);

    WWAN_UICC_BINDINGS bindings = {};
    GetUiccBindings(bindings);
    notify(WwanNotificationUiccBindings, sizeof(bindings), &bindings);
}

//
// Card
//
void CWwanExecutorRil::onSlotStatus(const WNF_CELL_UICC_STATUS_TYPE *slotStatus)
{
    m_slotStatus = *slotStatus;
    if (m_slotStatus == WNF_CELL_UICC_STATUS_PIN_VERIFIED)
    {
        m_isPinEnabled = true;
    }
    else if (m_slotStatus == WNF_CELL_UICC_STATUS_NO_PIN)
    {
        m_isPinEnabled = false;
    }
    WwanLog::Info("CWwanExecutorRil::onSlotStatus", nullptr, L" SlotStatus %d", m_slotStatus);
    m_isSlotStatusReceived = true;

    if ((m_slotStatus == WNF_CELL_UICC_STATUS_PIN_VERIFIED) || (m_slotStatus == WNF_CELL_UICC_STATUS_NO_PIN))
    {
        Subscribe(m_slotStatusDetailsChange, m_slotWnfTable.UiccStatusDetails);
        Subscribe(m_imsiChange, m_canWnfTable.Imsi);
        Subscribe(m_languagesChange, m_slotWnfTable.PreferredLanguages);
    }
    else
    {
        m_isSimSecurityUxPending = TRUE;
        LaunchSIMSecurityUX();
    }

    WwanLog::Info(
        "CWwanExecutorRil::onSlotStatus", nullptr, L" UICC #%d slot status %d ", m_canConfiguration.dwSlotIndex,
        m_slotStatus);
    sendSubscriberInfo("CWwanExecutorRil::onSlotStatus");
}

void CWwanExecutorRil::onSlotStatusDetails(const WNF_CELL_UICC_STATUS_DETAILS_TYPE *details)
{
    m_serviceProviderName = details->BaseFriendlyName;

    const bool wasReceived = m_isSlotDetailsReceived;
    m_isSlotDetailsReceived = true;
    if (!wasReceived && m_isImsiReceived)
    {
        Sink().OnCanImsiChange(m_interfaceId, &m_imsi);
    }
    WwanLog::Info(
        "CWwanExecutorRil::onSlotStatusDetails", nullptr,
        L" ServiceProviderName [%s] FriendlyName [%s] at UICC #%d slot", details->BaseFriendlyName,
        details->FriendlyName, m_canConfiguration.dwSlotIndex);
}

void CWwanExecutorRil::onSlotPreferredLanguages(const WNF_CELL_PREFERRED_LANGUAGES_TYPE *languages)
{
    m_languages = *languages;
    m_isLanguagesReceived = true;
    WwanLog::Info(
        "CWwanExecutorRil::onSlotPreferredLanguages", nullptr, L" cLangguages %d at UICC #%d slot",
        m_languages.LanguageCount, m_canConfiguration.dwSlotIndex);
}

//
// Network. The clients hear of the registration from the miniport; this one
// completes it.
//
void CWwanExecutorRil::onRegStatDetails(const WNF_CELL_REGISTRATION_STATUS_DETAILS_TYPE *details)
{
    m_registrationDetails = *details;

    const RILREGSTATUSINFO& status = details->Status[0];
    if (((status.dwParams & RIL_PARAM_REGSI_REGSTATUS) != 0) &&
        ((status.dwRegStatus == RIL_REGSTAT_HOME) || (status.dwRegStatus == RIL_REGSTAT_ROAMING) ||
         (status.dwRegStatus == RIL_REGSTAT_ROAMING_DOMESTIC)))
    {
        if ((status.dwParams & RIL_PARAM_REGSI_CURRENTOPERATOR) != 0)
        {
            const RILOPERATORNAMES& names = status.ronCurrentOperator;
            WwanLog::Info(
                "CWwanExecutorRil::onRegStatDetails", nullptr,
                L" current operator long name [%s] short name [%s] num name [%s]",
                NameOrDefault(names, RIL_PARAM_ON_LONGNAME, names.wszLongName),
                NameOrDefault(names, RIL_PARAM_ON_SHORTNAME, names.wszShortName),
                NameOrDefault(names, RIL_PARAM_ON_NUMNAME, names.wszNumName));
        }
        else
        {
            WwanLog::Warning(
                "CWwanExecutorRil::onRegStatDetails", nullptr,
                L"registered but no current operator info (NumberOfRegistrations %d regStat.dwParams 0x%x",
                details->cStatus, status.dwParams);
        }
    }
}

//
// The settings of the operator are there, or another card: what is roaming may
// change, so the registration is asked for again.
//
void CWwanExecutorRil::reloadMVSetting()
{
    if ((m_imsi.cImsi == 0) || (m_imsi.wszImsi[0][0] == L'\0'))
    {
        WwanLog::Info(
            "CWwanExecutorRil::reloadMVSetting", nullptr, L"MVProviComplete callback while Imsi Unpublished!");
        return;
    }

    WNF_CELL_HOME_OPERATOR_INFO_TYPE homeOperators;
    ULONG size = 0;
    HRESULT hr = WnfRepository::_ReadValue(
        m_canWnfTable.HomeOperator, &homeOperators, sizeof(homeOperators), size, nullptr);
    if (SUCCEEDED(hr) && (size != 0))
    {
        const ULONG index = (homeOperators.cOperators != 0) ? (homeOperators.cOperators - 1) : 0;
        m_roamingFilter->Reinitialize(
            homeOperators.Operators[index].dwMCC, homeOperators.Operators[index].dwMNC, m_imsi.wszImsi[0]);
        SendRequest(
            m_interfaceId, WwanRequestCodeRegisterState, WwanQuery, nullptr, 0, 0, nullptr, 0, nullptr, FALSE, -1);
    }
}

//
// States
//
void CWwanExecutorRil::OnWnfNotification(
    const GUID& target, WNF_STATE_NAME stateName, const void *data, ULONG dataSize)
{
    if (target != m_interfaceId)
    {
        WwanLog::Info(
            "CWwanExecutorRil::OnWnfNotification", nullptr, L"Wnf notification has wrong destination GUID!");
        MicrosoftTelemetryAssertTriggeredNoArgs();
        return;
    }
    if (data == nullptr)
    {
        WwanLog::Info("CWwanExecutorRil::OnWnfNotification", nullptr, L"Wnf notification had a null buffer!");
        MicrosoftTelemetryAssertTriggeredNoArgs();
        return;
    }

    bool isSizeValid = true;
    if (IsState(stateName, m_modemConfig.CanConfig[m_executorIndex]))
    {
        WwanLog::Info(
            "CWwanExecutorRil::OnWnfNotification", nullptr, L"Wnf WNF_CELL_CAN_CONFIG_TYPE cBuffer %d sizeof %d",
            dataSize, (ULONG)sizeof(WNF_CELL_CAN_CONFIG_TYPE));
        isSizeValid = (dataSize == sizeof(WNF_CELL_CAN_CONFIG_TYPE));
        if (isSizeValid)
        {
            onCanWnfsTable(static_cast<const WNF_CELL_CAN_CONFIG_TYPE *>(data));
        }
    }
    else if (IsState(stateName, m_canWnfTable.ConfiguredLines))
    {
        isSizeValid = (dataSize == sizeof(WNF_CELL_CAN_CONFIGURATION_TYPE));
        if (isSizeValid)
        {
            onCanConfiguration(static_cast<const WNF_CELL_CAN_CONFIGURATION_TYPE *>(data));
        }
    }
    else if (IsState(stateName, m_canWnfTable.DeviceInfo))
    {
        isSizeValid = (dataSize == sizeof(WNF_CELL_DEVICE_INFO_TYPE));
        if (isSizeValid)
        {
            onDeviceInfo(static_cast<const WNF_CELL_DEVICE_INFO_TYPE *>(data));
        }
    }
    else if (IsState(stateName, m_canWnfTable.Imsi))
    {
        isSizeValid = (dataSize == sizeof(WNF_CELL_IMSI_TYPE));
        if (isSizeValid)
        {
            onImsiInfo(static_cast<const WNF_CELL_IMSI_TYPE *>(data));
        }
    }
    else if (IsState(stateName, m_canWnfTable.RegistrationStatusDetails))
    {
        isSizeValid = (dataSize == sizeof(WNF_CELL_REGISTRATION_STATUS_DETAILS_TYPE));
        if (isSizeValid)
        {
            onRegStatDetails(static_cast<const WNF_CELL_REGISTRATION_STATUS_DETAILS_TYPE *>(data));
        }
    }
    else if (IsState(stateName, m_canWnfTable.SignalStrengthDetails))
    {
        isSizeValid = (dataSize == sizeof(WNF_CELL_SIGNAL_STRENGTH_DETAILS_TYPE));
        if (isSizeValid)
        {
            onSignalStrengthDetails(static_cast<const WNF_CELL_SIGNAL_STRENGTH_DETAILS_TYPE *>(data));
        }
    }
    else if (IsState(stateName, m_canWnfTable.PhoneNumber))
    {
        isSizeValid = (dataSize == sizeof(WNF_CELL_PHONE_NUMBER_TYPE));
        if (isSizeValid)
        {
            m_phoneNumber = static_cast<const WNF_CELL_PHONE_NUMBER_TYPE *>(data)->wszNumber;
        }
    }
    else if (IsState(stateName, m_slotWnfTable.UiccStatus))
    {
        isSizeValid = (dataSize == sizeof(WNF_CELL_UICC_STATUS_TYPE));
        if (isSizeValid)
        {
            onSlotStatus(static_cast<const WNF_CELL_UICC_STATUS_TYPE *>(data));
        }
    }
    else if (IsState(stateName, m_canWnfTable.CanState))
    {
        isSizeValid = (dataSize == sizeof(ULONG));
        if (isSizeValid)
        {
            m_canState = *static_cast<const ULONG *>(data);
            if ((m_canState == CAN_STATE_IDLE) || (m_canState == CAN_STATE_OFF))
            {
                const _WWAN_RADIO radio = (m_canState == CAN_STATE_IDLE) ? WwanRadioOn : WwanRadioOff;
                OnModemPowerStateChangedNotification(radio);
                m_modem->OnExecutorPowerStateChange(m_interfaceId, radio);
            }
        }
    }
    else if (IsState(stateName, m_canWnfTable.AvailableOperators))
    {
        isSizeValid = (dataSize == sizeof(WNF_CELL_OPERATOR_LIST_TYPE));
    }
    else if (IsState(stateName, m_canWnfTable.PersoStatus))
    {
        isSizeValid = (dataSize == sizeof(WNF_CELL_PERSO_STATUS_TYPE));
        if (isSizeValid)
        {
            m_persoStatus = *static_cast<const WNF_CELL_PERSO_STATUS_TYPE *>(data);
            if (m_persoStatus.dwState == WNF_CELL_PERSO_STATE_LOCKED)
            {
                m_isSimSecurityUxPending = TRUE;
            }
        }
    }
    else if (IsState(stateName, m_slotWnfTable.UiccStatusDetails))
    {
        isSizeValid = (dataSize == sizeof(WNF_CELL_UICC_STATUS_DETAILS_TYPE));
        if (isSizeValid)
        {
            onSlotStatusDetails(static_cast<const WNF_CELL_UICC_STATUS_DETAILS_TYPE *>(data));
        }
    }
    else if (IsState(stateName, m_slotWnfTable.PreferredLanguages))
    {
        isSizeValid = (dataSize == sizeof(WNF_CELL_PREFERRED_LANGUAGES_TYPE));
        if (isSizeValid)
        {
            onSlotPreferredLanguages(static_cast<const WNF_CELL_PREFERRED_LANGUAGES_TYPE *>(data));
        }
    }
    else if (IsState(stateName, m_slotWnfTable.UiccPinState))
    {
        isSizeValid = (dataSize == sizeof(WNF_CELL_UICC_PIN_STATE_DETAILS_TYPE));
        if (isSizeValid)
        {
            m_pinState = *static_cast<const WNF_CELL_UICC_PIN_STATE_DETAILS_TYPE *>(data);
        }
    }
    else if (IsState(stateName, WNF_PROV_TURN_COMPLETE))
    {
        if (dataSize < sizeof(ULONG))
        {
            WwanLog::Error(
                "CWwanExecutorRil::OnWnfNotification", nullptr, L": WNF_PROV_TURN_COMPLETE data size %d is invalid",
                dataSize);
        }
        else if (Sink().OnMVProvTurnComplete(
            m_interfaceId, dataSize >= 3 * sizeof(ULONG), static_cast<const ULONG *>(data)))
        {
            ULONG imsRoaming = 0;
            ULONG reasonCode = 0;
            GUID voiceCanId;

            reloadMVSetting();
            getCellularVoiceCanGuid(voiceCanId);
            AsyncCellularCommandHelper(
                0, nullptr, nullptr, nullptr, AsyncCellularCommand::ReloadMultivariantSettings, voiceCanId);
            if (Sink().GetImsRoaming(m_interfaceId, &imsRoaming))
            {
                AsyncCellularCommandHelper(
                    sizeof(imsRoaming), reinterpret_cast<const BYTE *>(&imsRoaming), nullptr, &reasonCode,
                    AsyncCellularCommand::SetImsRoaming, voiceCanId);
            }
            if ((reasonCode & 0x80000000) != 0)
            {
                WwanLog::Error(
                    "CWwanExecutorRil::OnWnfNotification", nullptr,
                    L": AsyncCellularCommandHelper failed with status 0x%x", reasonCode);
            }
        }
    }
    else if (IsState(stateName, m_modemConfig.CanConfigurationSetComplete))
    {
        onCanConfigurationSetComplete();
    }
    else if (IsState(stateName, WNF_SHELL_READY))
    {
        isSizeValid = (dataSize == sizeof(ULONG));
        if (isSizeValid && !m_isShellReady && (*static_cast<const ULONG *>(data) != 0))
        {
            WwanLog::Info("CWwanExecutorRil::OnWnfNotification", nullptr, L"Shell is ready.");
            m_isShellReady = TRUE;
            notify(WwanNotificationShellReady, 0, nullptr);
        }
    }
    else if (IsState(stateName, WNF_CSHL_PRODUCT_READY))
    {
        isSizeValid = (dataSize == sizeof(ULONG));
        if (isSizeValid && !m_isProductReady && (*static_cast<const ULONG *>(data) == 1))
        {
            WwanLog::Info("CWwanExecutorRil::OnWnfNotification", nullptr, L"CShell is ready.");
            m_isProductReady = TRUE;
            notify(WwanNotificationShellReady, 0, nullptr);
            LaunchSIMSecurityUX();
        }
    }
    else if (IsState(stateName, WNF_SHEL_LOCKSTATE))
    {
        isSizeValid = (dataSize == sizeof(ULONG));
        if (isSizeValid)
        {
            const ULONG lockState = *static_cast<const ULONG *>(data);
            WwanLog::Info(
                "CWwanExecutorRil::OnWnfNotification", nullptr, L"DEVICE_LOCKSTATE state changed %d.", lockState);
            m_isDeviceLocked = lockState & 1;
            if (!m_isDeviceLocked)
            {
                LaunchSIMSecurityUX();
            }
        }
    }
    else
    {
        isSizeValid = false;
    }

    if (!isSizeValid)
    {
        MicrosoftTelemetryAssertTriggeredNoArgs();
    }
}

//
// The caller gets an error for the registration of data, too: the base does not
// know it. It works nevertheless.
//
ULONG CWwanExecutorRil::SetInformation(
    const GUID *interfaceId, WWAN_INTF_OPCODE opcode, ULONG dataSize, const BYTE *data, ULONG64 sourceHandle,
    ULONG *requestId, ULONG *reasonCode)
{
    if (opcode == WWAN_INTF_OPCODE_PS_REGISTRATION_STATUS)
    {
        SetRegisterPSRegistrationStatus(dataSize, data);
    }
    return CWwanExecutor::SetInformation(
        interfaceId, opcode, dataSize, data, sourceHandle, requestId, reasonCode);
}

//
// Results of the modem.
//
void CWwanExecutorRil::OnWwanNotification(const _L2_NOTIFICATION_DATA *notification)
{
    if (notification->NotificationSource != WWAN_NOTIFICATION_SOURCE_INTERFACE)
    {
        return;
    }

    const WWAN_INTF_OP_INFO *result = static_cast<const WWAN_INTF_OP_INFO *>(notification->Data);
    const ULONG code = notification->NotificationCode;

    switch (code)
    {
    case WwanNotificationUiccCardInfo:
    case WwanNotificationUiccFile:
        if ((result == nullptr) || (notification->DataSize < sizeof(*result)))
        {
            WwanLog::Error(
                "CWwanExecutorRil::OnWwanNotification", nullptr,
                L"pNotification->pData 0x%p is NULL or size %d too small for event %u", result,
                notification->DataSize, code);
        }
        else if ((result->DataSize > notification->DataSize - sizeof(*result)) ||
            (result->DataOffset != sizeof(*result)) || (result->RequestId == 0))
        {
            WwanLog::Error(
                "CWwanExecutorRil::OnWwanNotification", nullptr,
                L"invalid WWAN_INTF_OP_INFO in event %u: total size %d size in OP_INFO %d Offset in OP_INFO %d "
                L"ulRequestId 0x%x ",
                code, notification->DataSize, (ULONG)result->DataSize, result->DataOffset, result->RequestId);
        }
        else if (code == WwanNotificationUiccFile)
        {
            handleUiccReadRsp(result);
        }
        else
        {
            handleUiccCardInfoRsp(result);
        }
        break;
    case WwanNotificationUnlockPinResult:
    case WwanNotificationEnablePinResult:
    case WwanNotificationChangePinResult:
        onUiccPinResultFromModem(code, result);
        break;
    case WwanNotificationPinLockState:
        //
        // A failure has no state behind the header.
        //
        onUiccPinStateResultFromModem(
            result, (notification->DataSize >= sizeof(*result) + sizeof(RILUICCLOCKSTATE))
                ? reinterpret_cast<const RILUICCLOCKSTATE *>(result + 1) : nullptr);
        break;
    case WwanNotificationPersoResult:
        onPersoResultFromModem(
            result, (notification->DataSize >= sizeof(*result) + sizeof(RILPERSODEACTIVATIONSTATE))
                ? reinterpret_cast<const RILPERSODEACTIVATIONSTATE *>(result + 1) : nullptr);
        break;
    case WwanNotificationSimSecurityAppLaunched:
        UpdateOnSIMSecurityAppStateChange(result);
        break;
    default:
        break;
    }
}

//
// Events of the miniport.
//
void CWwanExecutorRil::OnNdisNotification(const WWAN_EVENT *event, const GUID *interfaceId)
{
    const DATA_SUSPENSION_EVENT *suspension = reinterpret_cast<const DATA_SUSPENSION_EVENT *>(event->Data);

    switch (event->Code)
    {
    case WwanEventCodeRegisterState:
        //
        // The answer changes on its way to the clients, so it is worked on in a copy.
        //
        {
            _WWAN_REGISTRATION_STATE registrationState =
                *reinterpret_cast<const _WWAN_REGISTRATION_STATE *>(event->Data + 8);
            onWwanRegStateChanged(&registrationState);
        }
        break;

    case WwanEventCodeAuthResponse:
        WwanLog::Info("CWwanExecutorRil::OnNdisNotification", interfaceId, L"WwanEventCodeAuthResponse ");
        SendIStreamNotification(interfaceId, event);
        break;

    case WwanEventCodeDeviceServiceResponse:
        if (shallWeProcessDSNotification(event) && (event->Status == ERROR_SUCCESS) &&
            ((suspension->Command == DataSuspensionCommand) || (suspension->Command == DataSuspensionResponse)))
        {
            ReportDataSuspension(m_dataExecutorIndex, suspension->State);
            WwanLog::Info(
                "CWwanExecutorRil::OnNdisNotification", interfaceId,
                L"(executorId = %d)--> DataSuspension DSResponse PLSize %d State %d is passed to CellManager",
                m_dataExecutorIndex, suspension->PayloadSize, suspension->State);
        }
        break;

    case WwanEventCodeDeviceServiceEvent:
        if (shallWeProcessDSNotification(event) &&
            ((suspension->Command == DataSuspensionCommand) || (suspension->Command == DataSuspensionEvent)))
        {
            ReportDataSuspension(m_dataExecutorIndex, suspension->State);
            WwanLog::Info(
                "CWwanExecutorRil::OnNdisNotification", interfaceId,
                L"(executorId = %d)--> DataSuspension DSEvent PLSize %d State %d is passed to CellManager",
                m_dataExecutorIndex, suspension->PayloadSize, suspension->State);
        }
        break;

    case WwanEventCodePcoStatus:
    {
        WWAN_PCO_STATUS_NOTIFICATION pcoStatus = {};
        if (event->DataSize != sizeof(pcoStatus.Data))
        {
            WwanLog::Error(
                "CWwanExecutorRil::OnNdisNotification", nullptr,
                L"Invalid data buffer (size: 0x%x) for PCO status response, expected: 0x%x", event->DataSize,
                (ULONG)sizeof(pcoStatus.Data));
            return;
        }

        pcoStatus.Header.Status = event->Status;
        pcoStatus.Header.DataOffset = sizeof(pcoStatus.Header);
        pcoStatus.Header.DataSize = sizeof(pcoStatus.Data);
        if (event->Type == WwanEventTypeResponse)
        {
            WWAN_REQUEST_CONTEXT context = {};
            ULONG extra = 0;
            if (!Sink().GetRequestContext(event->TransactionHandle, &context, &extra))
            {
                WwanLog::Error("CWwanExecutorRil::OnNdisNotification", nullptr, L"Unexpected response");
                return;
            }
            pcoStatus.Header.RequestId = context.RequestId;
        }
        else if (event->Type != WwanEventTypeIndication)
        {
            WwanLog::Error("CWwanExecutorRil::OnNdisNotification", nullptr, L"Invalid event type");
            return;
        }
        memcpy(pcoStatus.Data, event->Data, sizeof(pcoStatus.Data));
        notify(WwanNotificationPcoStatus, sizeof(pcoStatus), &pcoStatus);
        break;
    }

    default:
        break;
    }

    CWwanExecutor::OnNdisNotification(event, interfaceId);
}
