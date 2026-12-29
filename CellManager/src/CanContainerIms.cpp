/*++

Module Name:

    CanContainerIms.cpp

Abstract:

    IMS as the radio reports it, and SMS that nobody else takes.

--*/

#include "pch.h"
#include "CanContainer.h"
#include "CellularModemContainer.h"
#include "Telemetry.h"

HRESULT CCanContainer::OnIMSStatusChanged(RILIMSSTATUS_V4 *status, ICan *can)
{
    UNREFERENCED_PARAMETER(can);

    if (States().m_imsStatus == nullptr)
    {
        return S_OK;
    }

    WNF_CELL_IMS_STATUS_TYPE imsStatus = {};
    if ((status->dwParams & RIL_PARAM_IMSSTATUS_AVAILABLESERVICES) != 0)
    {
        imsStatus.dwAvailableServices = status->dwAvailableServices;
        imsStatus.dwParams |= RIL_PARAM_IMSSTATUS_AVAILABLESERVICES;
    }
    if ((status->dwParams & RIL_PARAM_IMSSTATUS_SYSTEMTYPE) != 0)
    {
        imsStatus.dwIMSSystemType = status->dwIMSSystemType;
        imsStatus.dwParams |= RIL_PARAM_IMSSTATUS_SYSTEMTYPE;

        //
        // Emergency calls over Wi-Fi may not know where the user is.
        //
        if (status->dwIMSSystemType == RIL_IMSSYSTEMTYPE_WIFI)
        {
            ULONG showWarning = 0;
            CellManager::CSettings::_GetRegistryCellUxMVSettingDWORD(
                States().m_imsi->m_Data.wszImsi[0], L"ShowWifiCallingEmergencyCallWarning", &showWarning);
            if (showWarning != 0)
            {
                ULONG showArd = 1;
                if (PersistentRegPathGetDWORD(
                        REG_ROOT_PATH_CELLMANAGER_STATE,
                        nullptr,
                        L"ShowWifiCallingEmergencyCallWarningARD",
                        &showArd) != ERROR_SUCCESS)
                {
                    showArd = 1;
                }
                if (showArd != 0)
                {
                    m_modemContainer->EmbeddedDispatch_WifiCallingEmergencyCallWarningARD();
                }
            }
        }
    }

    const RILREGSTATUSINFO& regStatus = m_rawRegStatus[m_canIndex];
    ULONG64 sequenceNumber = NextTelemetrySequenceNumber();
    TraceLoggingWrite(
        g_hCellTelemetryProvider,
        "IMSStatusChanged",
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE),
        TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES),
        TraceLoggingUInt64(sequenceNumber, "SeqN"),
        TraceLoggingUInt32(m_canIndex, "ExecutorIndex"),
        TraceLoggingHexUInt32(regStatus.dwSystemCaps, "BmskSystemCaps"),
        TraceLoggingWideString(regStatus.ronCurrentOperator.wszShortName, "CurrentOperatorShortName"),
        TraceLoggingWideString(regStatus.ronCurrentOperator.wszNumName, "CurrentOperatorNumName"),
        TraceLoggingUInt32(regStatus.dwRegStatus, "RawRILRegState"),
        TraceLoggingUInt32(regStatus.ratAccessTechnology.dwSystemType, "RawRILSystemType"),
        TraceLoggingUInt32(m_rawSignalQuality[m_canIndex].nNumSignalBars, "RILSignalBars"),
        TraceLoggingUInt32(regStatus.dwRegRejectReason, "RegRejectReason"),
        TraceLoggingUInt32(regStatus.dwVoiceDomain, "VoiceDomain"),
        TraceLoggingUInt32(m_currentDataRoamingSetting, "DataRoamingState"),
        TraceLoggingHexUInt32(status->dwParams, "BmskValidParams"),
        TraceLoggingUInt32(status->hUiccApp, "hUiccApp"),
        TraceLoggingUInt32(status->dwIMSSystemType, "IMSSystemType"),
        TraceLoggingHexUInt32(status->dwAvailableServices, "BmskIMSAvailableServices"),
        TraceLoggingWideString(status->wszServingDomain, "IMSServingDomain"),
        TraceLoggingUInt32(status->dwSMSSupportedFormat, "IMSSMSSupportedFormat"));

    States().m_imsStatus->Publish(imsStatus);
    return S_OK;
}

HRESULT CCanContainer::OnIMSFailureChanged(RILIMSFAILURE *failure, ICan *can)
{
    UNREFERENCED_PARAMETER(can);

    if (failure == nullptr)
    {
        return S_OK;
    }

    const RILREGSTATUSINFO& regStatus = m_rawRegStatus[m_canIndex];
    ULONG64 sequenceNumber = NextTelemetrySequenceNumber();
    TraceLoggingWrite(
        g_hCellTelemetryProvider,
        "IMSFailure",
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE),
        TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES),
        TraceLoggingUInt64(sequenceNumber, "SeqN"),
        TraceLoggingUInt32(m_canIndex, "ExecutorIndex"),
        TraceLoggingHexUInt32(regStatus.dwSystemCaps, "BmskSystemCaps"),
        TraceLoggingWideString(regStatus.ronCurrentOperator.wszShortName, "CurrentOperatorShortName"),
        TraceLoggingWideString(regStatus.ronCurrentOperator.wszNumName, "CurrentOperatorNumName"),
        TraceLoggingUInt32(regStatus.dwRegStatus, "RawRILRegState"),
        TraceLoggingUInt32(regStatus.ratAccessTechnology.dwSystemType, "RawRILSystemType"),
        TraceLoggingUInt32(m_rawSignalQuality[m_canIndex].nNumSignalBars, "RILSignalBars"),
        TraceLoggingUInt32(regStatus.dwRegRejectReason, "RegRejectReason"),
        TraceLoggingUInt32(regStatus.dwVoiceDomain, "VoiceDomain"),
        TraceLoggingUInt32(m_currentDataRoamingSetting, "DataRoamingState"),
        TraceLoggingHexUInt32(failure->dwParams, "BmskValidParams"),
        TraceLoggingUInt32(failure->dwErrorCode, "SIPErrorCode"),
        TraceLoggingUInt32(failure->dwMessageType, "SIPMessageType"),
        TraceLoggingUInt32(failure->dwMessageSubType, "SIPMessageSubType"),
        TraceLoggingWideString(failure->wszErrorString, "SIPErrorString"));
    return S_OK;
}

HRESULT CCanContainer::RegisterForSmsModelChanges()
{
    if (m_can != nullptr)
    {
        m_can->RegisterForSmsModelChanges(this);
    }
    return S_OK;
}

HRESULT CCanContainer::OnSmsModelAdded(ISmsModel *model, ICan *can)
{
    UNREFERENCED_PARAMETER(can);

    CComPtr<ISmsAppProvider> provider;
    HRESULT hr = model->QueryService(SID_PROVIDERMODEL, __uuidof(ISmsAppProvider), (void **)&provider);
    if (SUCCEEDED(hr))
    {
        hr = provider->RegisterForIncomingMessages(this, 0, nullptr, nullptr, 0);
        if (SUCCEEDED(hr))
        {
            m_smsProviders[model] = provider;
        }
    }
    return hr;
}

HRESULT CCanContainer::OnSmsModelRemoved(ISmsModel *model, ICan *can)
{
    UNREFERENCED_PARAMETER(can);

    if (m_smsProviders.find(model) != m_smsProviders.end())
    {
        m_smsProviders[model]->UnregisterForIncomingMessages();
        m_smsProviders.erase(model);
    }
    return S_OK;
}

HRESULT CCanContainer::OnSmsModelFetchDone(ICan *can)
{
    UNREFERENCED_PARAMETER(can);

    return S_OK;
}

//
// Without acknowledgement the network would send the message again and again.
//
HRESULT CCanContainer::HandleNewMessage(ISmsMessage *message, LONG64 context)
{
    UNREFERENCED_PARAMETER(context);

    if (message != nullptr)
    {
        ((ISmsTextMessage *)message)->Acknowledge();
    }
    return S_OK;
}
