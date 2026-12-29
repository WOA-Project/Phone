/*++

Module Name:

    WwanExecutorRilState.cpp

Abstract:

    What the clients of the WWAN service get to see of a phone modem: the card,
    the home operator, the registration, the signal, the radio and the object with
    all of it.

--*/

#include "pch.h"
#include "Telemetry.h"
#include "WwanExecutorRil.h"

#ifndef MICROSOFT_KEYWORD_TELEMETRY
#define MICROSOFT_KEYWORD_TELEMETRY 0x0000200000000000
#endif

namespace
{
WCHAR HexDigit(BYTE value)
{
    return (WCHAR)((value < 10) ? (L'0' + value) : (L'A' + value - 10));
}

bool IsRegistered(_WWAN_REGISTER_STATE state)
{
    return (state == WwanRegisterStateHome) || (state == WwanRegisterStateRoaming) ||
        (state == WwanRegisterStatePartner);
}

bool IsRegistered(const RILREGSTATUSINFO& status)
{
    return ((status.dwParams & RIL_PARAM_REGSI_REGSTATUS) != 0) &&
        ((status.dwRegStatus == RIL_REGSTAT_HOME) || (status.dwRegStatus == RIL_REGSTAT_ROAMING) ||
         (status.dwRegStatus == RIL_REGSTAT_ROAMING_DOMESTIC));
}
}

void CWwanExecutorRil::notify(ULONG notificationCode, ULONG dataSize, const void *data) const
{
    WwanNhNotificationDispatcherWithHeader(
        m_notificationDestination->Destination, notificationCode, m_notificationDestination->InterfaceGuid, 0, nullptr,
        dataSize, data);
}

//
// Card
//

//
// Returns false as long as the card is ready but its IMSI has not come yet.
//
bool CWwanExecutorRil::computeReadyInfo(_WWAN_READY_INFO& readyInfo)
{
    readyInfo = {};

    if (m_modem->GetPowerState() == MODEM_POWER_OFF)
    {
        readyInfo.ReadyState = WwanReadyStateOff;
    }

    switch (m_slotStatus)
    {
    case WNF_CELL_UICC_STATUS_NOT_AVAILABLE:
        //
        // An embedded card without a profile looks like no card to the RIL.
        //
        readyInfo.ReadyState = (m_miniportReadyInfo.ReadyState == WwanReadyStateNoEsimProfile)
            ? WwanReadyStateNoEsimProfile : WwanReadyStateSimNotInserted;
        break;
    case WNF_CELL_UICC_STATUS_UNKNOWN:
        readyInfo.ReadyState = WwanReadyStateBadSim;
        break;
    case WNF_CELL_UICC_STATUS_PIN_VERIFIED:
    case WNF_CELL_UICC_STATUS_NO_PIN:
        readyInfo.ReadyState = WwanReadyStateInitialized;
        break;
    case WNF_CELL_UICC_STATUS_PIN_REQUIRED:
    case WNF_CELL_UICC_STATUS_PUK_REQUIRED:
    case WNF_CELL_UICC_STATUS_PUK_BLOCKED:
        readyInfo.ReadyState = WwanReadyStateDeviceLocked;
        break;
    default:
        break;
    }

    bool isComplete = (readyInfo.ReadyState != WwanReadyStateInitialized);
    if ((readyInfo.ReadyState == WwanReadyStateInitialized) || (readyInfo.ReadyState == WwanReadyStateDeviceLocked))
    {
        readyInfo.EmergencyMode = (readyInfo.ReadyState != WwanReadyStateInitialized);
        if (m_canConfiguration.cLines != 0)
        {
            //
            // The digits are stored in pairs, the first one in the low half.
            //
            for (ULONG i = 0; i < ARRAYSIZE(m_canConfiguration.UiccId); i++)
            {
                readyInfo.SimIccId[2 * i + 1] = HexDigit(m_canConfiguration.UiccId[i] >> 4);
                readyInfo.SimIccId[2 * i] = HexDigit(m_canConfiguration.UiccId[i] & 0xF);
            }
            readyInfo.SimIccId[2 * ARRAYSIZE(m_canConfiguration.UiccId)] = L'\0';

            if (m_imsi.cImsi != 0)
            {
                StringCchCopyW(readyInfo.SubscriberId, ARRAYSIZE(readyInfo.SubscriberId), m_imsi.wszImsi[0]);
                isComplete = true;
            }
        }
        readyInfo.unknown52 = 0;
        readyInfo.TelephoneNumberCount = m_phoneNumber.empty() ? 0 : 1;
    }
    return isComplete;
}

ULONG CWwanExecutorRil::convertToSubscriberInfo(
    const _WWAN_READY_INFO *readyInfo, WWAN_SUBSCRIBER_INFORMATION **info, ULONG *size)
{
    const ULONG numberCount = (readyInfo->TelephoneNumberCount != 0) ? 1 : 0;
    const ULONG infoSize = FIELD_OFFSET(WWAN_SUBSCRIBER_INFORMATION, TelephoneNumbers) +
        numberCount * sizeof(WCHAR) * WWAN_TN_LEN;

    CELL_ASSERT(*info == nullptr);
    *info = static_cast<WWAN_SUBSCRIBER_INFORMATION *>(WwanMemAlloc(infoSize));
    if (*info == nullptr)
    {
        WwanLog::Error(
            "CWwanExecutorRil::convertToSubscriberInfo", nullptr, L"- allocation failed. Aborting...");
        return ERROR_OUTOFMEMORY;
    }
    memset(*info, 0, infoSize);

    (*info)->ReadyState = readyInfo->ReadyState;
    (*info)->EmergencyMode = readyInfo->EmergencyMode;

    //
    // An ICCID with other characters than letters and digits is left out.
    //
    ULONG length = 0;
    while ((length < WWAN_SIMICCID_LEN) && (readyInfo->SimIccId[length] != L'\0') &&
        iswalnum(readyInfo->SimIccId[length]))
    {
        length++;
    }
    if ((length == WWAN_SIMICCID_LEN) || (readyInfo->SimIccId[length] == L'\0'))
    {
        StringCchCopyW((*info)->SimIccId, ARRAYSIZE((*info)->SimIccId), readyInfo->SimIccId);
    }

    StringCchCopyW((*info)->SubscriberId, ARRAYSIZE((*info)->SubscriberId), readyInfo->SubscriberId);
    (*info)->unknown52 = readyInfo->unknown52;
    (*info)->TelephoneNumberCount = numberCount;
    if (numberCount != 0)
    {
        //
        // A number of the full length has no end.
        //
        memcpy(
            (*info)->TelephoneNumbers[0], m_phoneNumber.c_str(),
            min(m_phoneNumber.size(), (size_t)WWAN_TN_LEN) * sizeof(WCHAR));
    }
    *size = infoSize;
    return ERROR_SUCCESS;
}

//
// Tells the clients about the card, if everything about it is known. Returns
// that.
//
bool CWwanExecutorRil::sendSubscriberInfo(PCSTR errorFunction)
{
    _WWAN_READY_INFO readyInfo;
    if (!computeReadyInfo(readyInfo))
    {
        return false;
    }

    WWAN_SUBSCRIBER_INFORMATION *info = nullptr;
    ULONG size = 0;
    if (convertToSubscriberInfo(&readyInfo, &info, &size) == ERROR_SUCCESS)
    {
        CELL_ASSERT(info != nullptr);
        notify(WwanNotificationSubscriberInfo, size, info);
        WwanMemFree(info);
    }
    else if (errorFunction != nullptr)
    {
        WwanLog::Error(errorFunction, nullptr, L"convertToSubscriberInfo failed");
    }
    return true;
}

ULONG CWwanExecutorRil::GetSubsInfo(WWAN_SUBSCRIBER_INFORMATION **info, ULONG *size)
{
    _WWAN_READY_INFO readyInfo;
    computeReadyInfo(readyInfo);
    *size = 0;
    if (info == nullptr)
    {
        return ERROR_INVALID_PARAMETER;
    }
    return convertToSubscriberInfo(&readyInfo, info, size);
}

ULONG CWwanExecutorRil::GetReadyInfo(_WWAN_READY_INFO& readyInfo)
{
    computeReadyInfo(readyInfo);
    return ERROR_SUCCESS;
}

ULONG CWwanExecutorRil::GetUiccBindings(WWAN_UICC_BINDINGS& bindings)
{
    if (m_canConfiguration.cLines != 0)
    {
        bindings.SlotIndex = m_canConfiguration.dwSlotIndex;
        memcpy(bindings.IccId, m_canConfiguration.UiccId, sizeof(bindings.IccId));
    }
    else
    {
        bindings.SlotIndex = (ULONG)-1;
    }
    return ERROR_SUCCESS;
}

void CWwanExecutorRil::onImsiInfo(const WNF_CELL_IMSI_TYPE *imsi)
{
    m_imsi = *imsi;
    m_isImsiReceived = true;
    if (m_isSlotDetailsReceived)
    {
        Sink().OnCanImsiChange(m_interfaceId, imsi);
    }
    WwanLog::Info(
        "CWwanExecutorRil::onImsiInfo", nullptr, L" cImsi %d at UICC #%d (slot status %d)", m_imsi.cImsi,
        m_canConfiguration.dwSlotIndex, m_slotStatus);

    reloadMVSetting();
    if (sendSubscriberInfo(nullptr))
    {
        GetUiccInfo(&m_cardInfoRequestId);
    }
}

//
// Device
//
void CWwanExecutorRil::onDeviceInfo(const WNF_CELL_DEVICE_INFO_TYPE *deviceInfo)
{
    m_deviceId = deviceInfo->wszSerialNumberGW;
    m_deviceIdCdma = deviceInfo->wszSerialNumberCdma;
    StringCchCopyW(m_deviceCaps->DeviceId, ARRAYSIZE(m_deviceCaps->DeviceId), m_deviceId.c_str());
}

ULONG CWwanExecutorRil::GetRadioId(PWSTR radioId, ULONG length)
{
    return WwanErrorFromHResult(StringCchCopyW(radioId, length, m_deviceId.c_str()));
}

//
// Radio. The hardware switch is always on.
//
ULONG CWwanExecutorRil::GetRadioState(_WWAN_RADIO_STATE *radioState)
{
    radioState->HwRadioState = WwanRadioOn;
    radioState->SwRadioState = (m_modem->GetPowerState() != MODEM_POWER_OFF) ? WwanRadioOn : WwanRadioOff;
    return ERROR_SUCCESS;
}

ULONG CWwanExecutorRil::GetRadioInfo(_WWAN_RADIO_MODE *radioMode)
{
    *radioMode = WwanRadioModeNormal;
    return ERROR_SUCCESS;
}

//
// The state that is sent is that of the modem, not the one of the parameter.
//
void CWwanExecutorRil::OnModemPowerStateChangedNotification(_WWAN_RADIO radio)
{
    m_radio = radio;

    _WWAN_RADIO_STATE radioState;
    radioState.HwRadioState = WwanRadioOn;
    radioState.SwRadioState = (m_modem->GetPowerState() != MODEM_POWER_OFF) ? WwanRadioOn : WwanRadioOff;
    notify(WwanNotificationRadioState, sizeof(radioState), &radioState);
}

//
// Signal
//
void CWwanExecutorRil::onSignalStrengthDetails(const WNF_CELL_SIGNAL_STRENGTH_DETAILS_TYPE *details)
{
    if (details->cSignalQuality != 0)
    {
        const RILSIGNALQUALITY& quality = details->SignalQuality[0];

        //
        // From dBm to the numbers of AT+CSQ.
        //
        int rssi;
        if (quality.nSignalStrength < -113)
        {
            rssi = 0;
        }
        else if (quality.nSignalStrength <= -51)
        {
            rssi = (quality.nSignalStrength + 113) / 2;
        }
        else
        {
            rssi = 31;
        }

        if (abs((int)m_signal.Rssi - rssi) > 20)
        {
            ULONG64 sequenceNumber = NextTelemetrySequenceNumber();
            TraceLoggingWrite(
                g_hCellTelemetryProvider,
                "RILSignalStrength",
                TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE),
                TraceLoggingKeyword(MICROSOFT_KEYWORD_TELEMETRY),
                TraceLoggingUInt64(sequenceNumber, "SeqN"),
                TraceLoggingInt32(rssi, "SignalStrength"),
                TraceLoggingInt32(quality.nNumSignalBars, "SignalBars"),
                TraceLoggingInt32(quality.nSNRStrength, "ErrorRate"));
        }

        m_signal.Rssi = rssi;
        m_signal.ErrorRate = quality.nSNRStrength;
        m_signal.unknown08[0] = 0;
        m_signal.unknown08[1] = 0;
    }
    notify(WwanNotificationSignalState, sizeof(m_signal), &m_signal);
}

//
// Home operator
//
void CWwanExecutorRil::computeHomeProvider(_WWAN_PROVIDER& provider)
{
    provider = {};
    if (!m_serviceProviderName.empty())
    {
        StringCchCopyW(provider.ProviderName, ARRAYSIZE(provider.ProviderName), m_serviceProviderName.c_str());
    }

    WNF_CELL_HOME_OPERATOR_INFO_TYPE homeOperators;
    ULONG size = 0;
    HRESULT hr = WnfRepository::_ReadValue(
        m_canWnfTable.HomeOperator, &homeOperators, sizeof(homeOperators), size, nullptr);
    if (SUCCEEDED(hr) && (size != 0))
    {
        const RILNETWORKCODE& networkCode = homeOperators.Operators[0];

        StringCchPrintfW(
            provider.ProviderId, ARRAYSIZE(provider.ProviderId), L"%03d%03d", networkCode.dwMCC, networkCode.dwMNC);

        //
        // The IMSI tells whether the network code has two or three digits.
        //
        if ((m_imsi.cImsi != 0) &&
            (wcsncmp(m_imsi.wszImsi[0], provider.ProviderId, wcslen(provider.ProviderId)) != 0))
        {
            StringCchPrintfW(
                provider.ProviderId, ARRAYSIZE(provider.ProviderId), L"%03d%02d", networkCode.dwMCC,
                networkCode.dwMNC);
        }
    }
}

ULONG CWwanExecutorRil::GetHomeProvider(_WWAN_PROVIDER& provider)
{
    computeHomeProvider(provider);
    return ERROR_SUCCESS;
}

//
// Registration
//
ULONG CWwanExecutorRil::GetRegistrationState(_WWAN_REGISTRATION_STATE& registrationState)
{
    registrationState = m_registrationState;
    return ERROR_SUCCESS;
}

//
// The state comes from the miniport. CellManager knows the operator better, and
// the settings of the operator decide what is roaming.
//
void CWwanExecutorRil::onWwanRegStateChanged(_WWAN_REGISTRATION_STATE *registrationState)
{
    if (IsRegistered(registrationState->RegisterState))
    {
        //
        // A miniport of type 2 or 3 from version 2.151 on has the right id.
        //
        const bool isRil2Or3 =
            (m_interfaceType == WwanInterfaceTypeRil2) || (m_interfaceType == WwanInterfaceTypeRil3);
        const bool isNewDriver =
            (m_driverCaps.Major > 2) || ((m_driverCaps.Major == 2) && (m_driverCaps.Minor >= 0x97));

        if (!isRil2Or3 || !isNewDriver)
        {
            const DWORD needed =
                RIL_PARAM_REGSI_REGSTATUS | RIL_PARAM_REGSI_CURRENTOPERATOR | RIL_PARAM_REGSI_NETWORKCODE;

            for (int i = (int)m_registrationDetails.cStatus - 1; i >= 0; i--)
            {
                const RILREGSTATUSINFO& status = m_registrationDetails.Status[i];
                if (((status.dwParams & needed) != needed) || !IsRegistered(status))
                {
                    continue;
                }

                if (((status.ronCurrentOperator.dwParams & RIL_PARAM_ON_NUMNAME) != 0) &&
                    (wcslen(status.ronCurrentOperator.wszNumName) >= 5))
                {
                    WwanLogVerbose(
                        "CWwanExecutorRil::onWwanRegStateChanged", nullptr,
                        L": Will be using NumName reported via RIL as provider ID. Existing  provider ID = %s",
                        registrationState->ProviderId);
                    StringCchCopyW(
                        registrationState->ProviderId, ARRAYSIZE(registrationState->ProviderId),
                        status.ronCurrentOperator.wszNumName);
                }
                else
                {
                    //
                    // A network code below 10 gets a space here.
                    //
                    WwanLogVerbose(
                        "CWwanExecutorRil::onWwanRegStateChanged", nullptr,
                        L": Will be constructing providerID using MCC,MNC. Existing provider ID = %s",
                        registrationState->ProviderId);
                    StringCchPrintfW(
                        registrationState->ProviderId, ARRAYSIZE(registrationState->ProviderId), L"%03d%2d",
                        status.rncNetworkCode.dwMCC, status.rncNetworkCode.dwMNC);
                }
                WwanLog::Info(
                    "CWwanExecutorRil::onWwanRegStateChanged", nullptr,
                    L"Overwriting providerID from RIL. New provider ID = %s", registrationState->ProviderId);
                break;
            }
        }
    }

    if (IsRegistered(registrationState->RegisterState))
    {
        const RILREGSTATUSINFO& status = m_registrationDetails.Status[0];
        if (IsRegistered(status) && ((status.dwParams & RIL_PARAM_REGSI_CURRENTOPERATOR) != 0) &&
            ((status.ronCurrentOperator.dwParams & RIL_PARAM_ON_LONGNAME) != 0))
        {
            StringCchCopyW(
                registrationState->ProviderName, ARRAYSIZE(registrationState->ProviderName),
                status.ronCurrentOperator.wszLongName);
        }
    }

    _WWAN_PACKET_SERVICE packetService = {};
    Sink().GetPacketService(m_interfaceId, packetService);
    RILREGSTATUSINFO status = WwanRilConverter::_WwanRegistrationStateToRilRegStatusInfo(
        registrationState, m_executorIndex, packetService);

    bool isFiltered = false;
    if (IsRegistered(status) && m_roamingFilter->HasImsi())
    {
        if (((status.dwParams & RIL_PARAM_REGSI_ACCESSTECHNOLOGY) != 0) &&
            ((status.ratAccessTechnology.dwParams & RIL_PARAM_ACCTECH_SYSTEMTYPE) != 0) &&
            ((status.ratAccessTechnology.dwSystemType & RIL_SYSTEMTYPE_CDMA) != 0))
        {
            m_roamingFilter->MapSidtoMccFor3GPP2(status);
        }

        if (m_roamingFilter->IsEnabled())
        {
            m_roamingFilter->GetRoamingClass(&status, status.dwRegStatus);

            _WWAN_REGISTER_STATE newState;
            switch (status.dwRegStatus)
            {
            case RIL_REGSTAT_UNREGISTERED:
                newState = WwanRegisterStateDeregistered;
                break;
            case RIL_REGSTAT_HOME:
                newState = WwanRegisterStateHome;
                break;
            case RIL_REGSTAT_ATTEMPTING:
                newState = WwanRegisterStateSearching;
                break;
            case RIL_REGSTAT_DENIED:
                newState = WwanRegisterStateDenied;
                break;
            case RIL_REGSTAT_ROAMING:
                newState = WwanRegisterStateRoaming;
                break;
            case RIL_REGSTAT_ROAMING_DOMESTIC:
                newState = WwanRegisterStatePartner;
                break;
            default:
                newState = WwanRegisterStateNone;
                break;
            }
            WwanLog::Info(
                "CWwanExecutorRil::onWwanRegStateChanged", nullptr,
                L" Changed mbb reg status from %d to %d based on roaaming filter", registrationState->RegisterState,
                newState);
            registrationState->RegisterState = newState;
            isFiltered = true;
        }
    }
    if (!isFiltered)
    {
        WwanLog::Info(
            "CWwanExecutorRil::onWwanRegStateChanged", nullptr,
            L"RunRoamingFilter likely failed because imsi has not been fetched yet!");
    }

    m_registrationState = *registrationState;
    notify(
        IsRegistered(m_registrationState.RegisterState) ? WwanNotificationRegistered : WwanNotificationNotRegistered,
        sizeof(m_registrationState), &m_registrationState);
    if (m_isPSRegistrationStatusWanted)
    {
        SendPSRegStatus();
    }
}

void CWwanExecutorRil::SetRegisterPSRegistrationStatus(ULONG dataSize, const BYTE *data)
{
    if (dataSize == sizeof(BOOL))
    {
        m_isPSRegistrationStatusWanted = *reinterpret_cast<const BOOL *>(data);
        WwanLog::Info(
            "CWwanExecutorRil::SetRegisterPSRegistrationStatus", nullptr, L" RegisterWwanRegistrationStatus %d",
            m_isPSRegistrationStatusWanted);
        if (m_isPSRegistrationStatusWanted)
        {
            SendPSRegStatus();
        }
    }
    else
    {
        WwanLog::Error(
            "CWwanExecutorRil::SetRegisterPSRegistrationStatus", nullptr,
            L"incorrect input data size (expected %d, actual %d)", (ULONG)sizeof(BOOL), dataSize);
    }
}

void CWwanExecutorRil::SendPSRegStatus()
{
    _WWAN_PACKET_SERVICE packetService = {};
    Sink().GetPacketService(m_interfaceId, packetService);
    RILREGSTATUSINFO status = WwanRilConverter::_WwanRegistrationStateToRilRegStatusInfo(
        &m_registrationState, m_executorIndex, packetService);

    GUID voiceCanId;
    getCellularVoiceCanGuid(voiceCanId);

    ULONG requestId = 0;
    ULONG reasonCode = 0;
    ULONG error = AsyncCellularCommandHelper(
        sizeof(status), reinterpret_cast<const BYTE *>(&status), &requestId, &reasonCode,
        AsyncCellularCommand::PSRegistrationStatus, voiceCanId);
    WwanLog::Info(
        "CWwanExecutorRil::SendPSRegStatus", nullptr,
        L"sending RILREGSTATUSINFO:result[%x] wwanStatus[%x], requestid[%d]", error, reasonCode, requestId);
}

//
// Interface
//
void CWwanExecutorRil::computeInterfaceState(const GUID& interfaceId, WWAN_INTERFACE_STATE& interfaceState)
{
    interfaceState = WwanInterfaceStateNotReady;

    switch (m_slotStatus)
    {
    case WNF_CELL_UICC_STATUS_PIN_VERIFIED:
    case WNF_CELL_UICC_STATUS_NO_PIN:
        if (!IsRegistered(m_registrationState.RegisterState))
        {
            interfaceState = WwanInterfaceStateDeregistered;
        }
        else
        {
            _WWAN_PACKET_SERVICE packetService = {};
            Sink().GetPacketService(m_interfaceId, packetService);
            switch (packetService.PacketServiceState)
            {
            case WwanPacketServiceStateAttaching:
                interfaceState = WwanInterfaceStateAttaching;
                break;
            case WwanPacketServiceStateAttached:
                interfaceState = Sink().IsActivated(interfaceId)
                    ? WwanInterfaceStateActivated : WwanInterfaceStateAttached;
                break;
            case WwanPacketServiceStateDetaching:
                interfaceState = WwanInterfaceStateDetaching;
                break;
            default:
                interfaceState = WwanInterfaceStateRegistered;
                break;
            }
        }
        break;
    case WNF_CELL_UICC_STATUS_PIN_REQUIRED:
    case WNF_CELL_UICC_STATUS_PUK_REQUIRED:
    case WNF_CELL_UICC_STATUS_PUK_BLOCKED:
        interfaceState = WwanInterfaceStateDeviceLocked;
        break;
    default:
        break;
    }
}

ULONG CWwanExecutorRil::GetInterfaceState(const GUID *interfaceId, WWAN_INTERFACE_STATE& interfaceState)
{
    computeInterfaceState((interfaceId != nullptr) ? *interfaceId : m_interfaceId, interfaceState);
    return ERROR_SUCCESS;
}

ULONG CWwanExecutorRil::GetConnectionObject(const GUID *interfaceId, _WWAN_CONNECTION_ISTREAM_DATA **object)
{
    ULONG size = 0;
    return Sink().GetConnectionObject(*interfaceId, &size, object);
}

WWAN_INTERFACE_OBJECT *CWwanExecutorRil::createInterfaceObject(const GUID& interfaceId, ULONG size)
{
    WWAN_INTERFACE_OBJECT *object = static_cast<WWAN_INTERFACE_OBJECT *>(WwanMemAlloc(size));
    if (object == nullptr)
    {
        return nullptr;
    }
    memset(object, 0, size);

    object->HeaderSize = FIELD_OFFSET(WWAN_INTERFACE_OBJECT, TelephoneNumber);
    object->TotalSize = size;
    object->InterfaceGuid = interfaceId;
    StringCchCopyW(object->Description, ARRAYSIZE(object->Description), L"Mobile Broadband Adapter");
    object->DriverCaps = m_driverCaps;
    object->DeviceCaps = *m_deviceCaps;

    computeReadyInfo(object->ReadyInfo);
    object->PukRequired = (m_slotStatus == WNF_CELL_UICC_STATUS_PUK_REQUIRED);
    GetRadioState(&object->RadioState);

    object->PinMode = m_isPinEnabled ? 1 : 2;
    object->unknown41C = 1;
    object->PinFormat = 1;
    object->PinLengthMax = WWAN_PIN_LEN;

    object->Signal = m_signal;
    computeHomeProvider(object->HomeProvider);
    object->VisibleProvidersTime = (ULONG)m_operators.TickCount;
    object->unknown564 = 2;
    GetRegistrationState(object->RegistrationState);
    Sink().GetPacketService(m_interfaceId, object->PacketService);

    _WWAN_CONNECTION_ISTREAM_DATA *connection = nullptr;
    ULONG connectionSize = 0;
    ULONG error = Sink().GetConnectionObject(interfaceId, &connectionSize, &connection);
    if (error != ERROR_SUCCESS)
    {
        object->ConnectionStatus = error;
    }
    else
    {
        CELL_ASSERT(connection != nullptr);
        memcpy(object->ConnectionState, connection->ConnectionState, sizeof(object->ConnectionState));
        object->ConnectionStatus = connection->Status;
        WwanMemFree(connection);
    }
    computeInterfaceState(interfaceId, object->InterfaceState);

    _WWAN_PIN_INFO *pinInfo = nullptr;
    if (GetPinState(&pinInfo) == ERROR_SUCCESS)
    {
        object->PinInfo = *pinInfo;
    }
    if (pinInfo != nullptr)
    {
        WwanMemFree(pinInfo);
    }

    if ((interfaceId != GUID_NULL) && (interfaceId != m_interfaceId))
    {
        object->IsAdditionalInterface = TRUE;
        object->ParentInterfaceGuid = m_interfaceId;
    }
    object->unknown7AC = 1;
    object->Request.unknown10 = 1;

    //
    // At home, the network can tell what the card does not.
    //
    if ((object->RegistrationState.RegisterState == WwanRegisterStateHome) &&
        (object->RegistrationState.ProviderName[0] != L'\0') && (object->HomeProvider.ProviderName[0] == L'\0'))
    {
        StringCchCopyW(
            object->HomeProvider.ProviderId, ARRAYSIZE(object->HomeProvider.ProviderId),
            object->RegistrationState.ProviderId);
        StringCchCopyW(
            object->HomeProvider.ProviderName, ARRAYSIZE(object->HomeProvider.ProviderName),
            object->RegistrationState.ProviderName);
        object->HomeProvider.ProviderState = WWAN_PROVIDER_STATE_HOME;
        object->HomeProvider.DataClass = 0;
    }

    object->IsDataActive = Sink().IsDataActive(m_interfaceId);
    getCellularVoiceCanGuid(object->VoiceCanGuid);
    return object;
}

ULONG CWwanExecutorRil::GetWwanInterfaceObject(
    const GUID *interfaceId, WWAN_INTERFACE_OBJECT **object, ULONG *size, const WWAN_EVENT *event)
{
    if ((object == nullptr) || (size == nullptr))
    {
        return ERROR_INVALID_PARAMETER;
    }

    //
    // There is room for the operators found, but nothing fills it.
    //
    ULONG objectSize = sizeof(WWAN_INTERFACE_OBJECT);
    if (SUCCEEDED(m_operators.hrScan))
    {
        objectSize += (80 * m_operators.cOperators + 63) & ~63u;
    }

    WWAN_INTERFACE_OBJECT *newObject = createInterfaceObject(
        (interfaceId != nullptr) ? *interfaceId : m_interfaceId, objectSize);
    if (newObject == nullptr)
    {
        MicrosoftTelemetryAssertTriggeredNoArgs();
        return ERROR_OUTOFMEMORY;
    }

    StringCchCopyW(newObject->TelephoneNumber, ARRAYSIZE(newObject->TelephoneNumber), m_phoneNumber.c_str());
    newObject->TelephoneNumbersOffset = FIELD_OFFSET(WWAN_INTERFACE_OBJECT, TelephoneNumber);

    if (event != nullptr)
    {
        _InitApiObject(newObject, event);
        if ((event->Code == WwanEventCodeAuthResponse) && (event->Type == WwanEventTypeResponse) &&
            (event->SetQueryType == WwanQuery))
        {
            newObject->AuthStatus = event->Status;
            if ((event->Status == ERROR_SUCCESS) || (event->Status == WWAN_STATUS_AUTH_SYNC_FAILURE))
            {
                memcpy(newObject->AuthResponse, event->Data, sizeof(newObject->AuthResponse));
            }
            else
            {
                WwanLog::Error(
                    "CWwanExecutorRil::GetWwanInterfaceObject", interfaceId,
                    L"WwanEventCodeAuthResponse failed uStatus 0x%x", event->Status);
            }
        }
    }

    *object = newObject;
    *size = objectSize;
    return ERROR_SUCCESS;
}
