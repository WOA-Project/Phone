/*++

Module Name:

    WwanRilConverter.cpp

Abstract:

    From the types of the WWAN service to those of the RIL.

--*/

#include "pch.h"
#include "WwanExecutorRil.h"

RILUICCKEYREF WwanRilConverter::_WwanPintoRilKeyRef(_WWAN_PIN_TYPE pinType)
{
    switch (pinType)
    {
    case WwanPinTypeCustom:
    case WwanPinTypePin1:
    case WwanPinTypePuk1:
        return RIL_UICCKEYREF_PIN1;
    case WwanPinTypePin2:
    case WwanPinTypePuk2:
        return RIL_UICCKEYREF_PIN2;
    default:
        return RIL_UICCKEYREF_NEV;
    }
}

RILREGSTATUSINFO WwanRilConverter::_WwanRegistrationStateToRilRegStatusInfo(
    const _WWAN_REGISTRATION_STATE *registrationState,
    ULONG executorIndex,
    const _WWAN_PACKET_SERVICE& packetService)
{
    RILREGSTATUSINFO status = {};

    status.cbSize = sizeof(status);
    status.dwParams = RIL_PARAM_REGSI_EXECUTOR | RIL_PARAM_REGSI_REGSTATUS | RIL_PARAM_REGSI_ACCESSTECHNOLOGY |
        RIL_PARAM_REGSI_CURRENTOPERATOR | RIL_PARAM_REGSI_NETWORKCODE;
    status.dwExecutor = executorIndex;

    switch (registrationState->RegisterState)
    {
    case WwanRegisterStateDeregistered:
        status.dwRegStatus = RIL_REGSTAT_UNREGISTERED;
        break;
    case WwanRegisterStateSearching:
        status.dwRegStatus = RIL_REGSTAT_ATTEMPTING;
        break;
    case WwanRegisterStateHome:
        status.dwRegStatus = RIL_REGSTAT_HOME;
        break;
    case WwanRegisterStateRoaming:
        status.dwRegStatus = RIL_REGSTAT_ROAMING;
        break;
    case WwanRegisterStatePartner:
        status.dwRegStatus = RIL_REGSTAT_ROAMING_DOMESTIC;
        break;
    case WwanRegisterStateDenied:
        status.dwRegStatus = RIL_REGSTAT_DENIED;
        break;
    default:
        status.dwRegStatus = RIL_REGSTAT_UNKNOWN;
        break;
    }

    //
    // The state does not tell the technology, only its family.
    //
    status.ratAccessTechnology.cbSize = sizeof(status.ratAccessTechnology);
    status.ratAccessTechnology.dwParams = RIL_PARAM_ACCTECH_SYSTEMTYPE;
    if (registrationState->CurrentCellularClass == WwanCellularClassGsm)
    {
        status.ratAccessTechnology.dwSystemType = RIL_SYSTEMTYPE_3GPP;
    }
    else if (registrationState->CurrentCellularClass == WwanCellularClassCdma)
    {
        status.ratAccessTechnology.dwSystemType = RIL_SYSTEMTYPE_CDMA;
    }

    //
    // The id of a CDMA network is its SID, that of the others MCC and MNC.
    //
    if ((registrationState->CurrentCellularClass == WwanCellularClassCdma) ||
        ((registrationState->CurrentCellularClass == WwanCellularClassGsm) &&
         ((packetService.CurrentDataClass & WWAN_DATA_CLASS_CDMA_MASK) != 0)))
    {
        DWORD sid = 0;
        if (swscanf_s(registrationState->ProviderId, L"%5d", (int *)&sid) == 1)
        {
            status.rncNetworkCode.cbSize = sizeof(status.rncNetworkCode);
            status.rncNetworkCode.dwParams = RIL_PARAM_NETWORKCODE_SID;
            status.rncNetworkCode.dwSID = sid;
        }
        else
        {
            WwanLog::Error(
                "WwanRilConverter::_WwanRegistrationStateToRilRegStatusInfo", nullptr, L"Abnormal Sid Length");
        }
    }
    else if (registrationState->CurrentCellularClass == WwanCellularClassGsm)
    {
        DWORD mcc = 0;
        DWORD mnc = 0;
        size_t length = wcsnlen(registrationState->ProviderId, WWAN_PROVIDERID_LEN);
        if ((length >= 4) && (length <= 6) &&
            (swscanf_s(registrationState->ProviderId, L"%3d%d", (int *)&mcc, (int *)&mnc) == 2))
        {
            status.rncNetworkCode.cbSize = sizeof(status.rncNetworkCode);
            status.rncNetworkCode.dwParams = RIL_PARAM_NETWORKCODE_MCC | RIL_PARAM_NETWORKCODE_MNC;
            status.rncNetworkCode.dwMCC = mcc;
            status.rncNetworkCode.dwMNC = mnc;
        }
        else
        {
            WwanLog::Error(
                "WwanRilConverter::_WwanRegistrationStateToRilRegStatusInfo", nullptr, L"Abnormal MCC/MNC Length");
        }
    }

    StringCchCopyW(
        status.ronCurrentOperator.wszLongName, ARRAYSIZE(status.ronCurrentOperator.wszLongName),
        registrationState->ProviderName);
    status.ronCurrentOperator.dwParams = RIL_PARAM_ON_LONGNAME;
    return status;
}
