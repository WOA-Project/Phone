/*++

Module Name:

    WwanAsyncCellularCommand.cpp

Abstract:

    The answers of the modem to the commands of CWwanExecutorRil, as
    notifications of the WWAN service.

--*/

#include "pch.h"
#include "WwanAsyncCellularCommand.h"
#include "WwanExecutor.h"
#include "WwanEvents.h"
#include "Telemetry.h"

//
// The countries whose networks have codes of three digits, a bit for each MCC.
//
const BYTE WwanAsyncCellularCommand::NetworkCodeLengthTable[125] =
{
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0xC0, 0x03, 0x00, 0x44, 0x04, 0x05, 0x51, 0x61, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x04, 0x10, 0x00, 0x40, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00
};

WwanAsyncCellularCommand::WwanAsyncCellularCommand(
    ASYNCCELLULARCMDTYPE type, const void *input, ULONG64 inputSize, ULONG requestId, REFGUID interfaceId) :
    AsyncCellularCommand(type),
    m_requestId(requestId),
    m_interfaceId(interfaceId),
    m_modemIndex((ULONG)-1),
    m_executorIndex((ULONG)-1)
{
    //
    // The input outlives the caller. A copy of bytes is enough also for the
    // structures with strings, whose text is short enough to be stored inside.
    //
    if (inputSize != 0 && input != nullptr)
    {
        m_input = WwanMemAlloc((ULONG)inputSize);
        memcpy_s(m_input, inputSize, input, inputSize);
        m_inputSize = inputSize;
    }
    CWwanManager::GetModemExecIndexFromInterface(m_interfaceId, &m_modemIndex, &m_executorIndex);
}

WwanAsyncCellularCommand::~WwanAsyncCellularCommand()
{
    if (m_input != nullptr)
    {
        WwanMemFree(m_input);
    }
}

void WwanAsyncCellularCommand::SendResult(
    ULONG notification, const void *header, ULONG headerSize, const void *data, ULONG dataSize) const
{
    WwanNhNotificationDispatcherWithHeader(
        WWAN_NOTIFICATION_SOURCE_INTERFACE, notification, m_interfaceId, headerSize, header, dataSize, data);
}

void WwanAsyncCellularCommand::WriteUiccEvent(const EVENT_DESCRIPTOR& descriptor) const
{
    if (!WwanEventEnabled(descriptor))
    {
        return;
    }

    ULONG type = m_type;
    EVENT_DATA_DESCRIPTOR data[5];
    EventDataDescCreate(&data[0], &m_interfaceId, sizeof(m_interfaceId));
    EventDataDescCreate(&data[1], &m_modemIndex, sizeof(m_modemIndex));
    EventDataDescCreate(&data[2], &m_executorIndex, sizeof(m_executorIndex));
    EventDataDescCreate(&data[3], &m_requestId, sizeof(m_requestId));
    EventDataDescCreate(&data[4], &type, sizeof(type));
    WwanEventWrite(descriptor, data, ARRAYSIZE(data));
}

void WwanAsyncCellularCommand::Succeeded(void * const data, ULONG64 dataSize)
{
    ULONG notification;

    switch (m_type)
    {
    case GetVoiceDomain:
    {
        WWAN_OP_RESULT result = {m_requestId, WWAN_STATUS_FAILURE, 0};
        const RILREGSTATUSINFO *registrations = static_cast<const RILREGSTATUSINFO *>(data);

        //
        // The loop looks at the first registration every time; the others do
        // not count.
        //
        for (ULONG i = 0; i < dataSize / sizeof(RILREGSTATUSINFO); i++)
        {
            if ((registrations[0].dwParams & RIL_PARAM_REGSI_VOICEDOMAIN) == 0)
            {
                continue;
            }
            switch (registrations[0].dwVoiceDomain)
            {
            case RIL_VOICE_DOMAIN_3GPP:
                result.Value = 1;
                break;
            case RIL_VOICE_DOMAIN_3GPP2:
                result.Value = 2;
                break;
            case RIL_VOICE_DOMAIN_IMS:
                result.Value = 3;
                break;
            default:
                result.Value = 0;
                break;
            }
            result.Status = ERROR_SUCCESS;
            if (result.Value != 0)
            {
                break;
            }
        }
        SendResult(62, nullptr, 0, &result, sizeof(result));
        break;
    }

    case GetImsCapabilities:
    {
        WWAN_OP_RESULT result = {m_requestId, WWAN_STATUS_FAILURE, 0};
        if (dataSize == sizeof(RILDMCONFIGINFOVALUE))
        {
            const RILDMCONFIGINFOVALUE *value = static_cast<const RILDMCONFIGINFOVALUE *>(data);
            if (value->dwType == RIL_DMCV_TYPE_DWORD)
            {
                if ((value->dwValue & 0x2) != 0)
                {
                    result.Value |= 0x1;
                }
                if ((value->dwValue & RIL_IMS_NW_ENABLED_FLAG_VIDEO) != 0)
                {
                    result.Value |= 0x2;
                }
                if ((value->dwValue & RIL_IMS_NW_ENABLED_FLAG_EAB) != 0)
                {
                    result.Value |= 0x4;
                }
            }
            result.Status = ERROR_SUCCESS;
        }
        SendResult(63, nullptr, 0, &result, sizeof(result));
        break;
    }

    case GetUiccCardInfo:
    case GetUiccRecordStatus:
    case ReadUiccFile:
    case ReadUiccFileOfLine:
    {
        if (m_type == GetUiccCardInfo)
        {
            notification = 68;
        }
        else if (m_type == GetUiccRecordStatus)
        {
            notification = 71;
        }
        else
        {
            notification = 69;
        }
        WWAN_INTF_OP_INFO header = {m_requestId, ERROR_SUCCESS, sizeof(header), dataSize};
        SendResult(notification, &header, sizeof(header), data, (ULONG)dataSize);
        WriteUiccEvent(WwanUICCAsyncCallback);
        break;
    }

    case GetPositionInfo:
    {
        _WWAN_CELL_INFO_LIST *list = nullptr;
        ULONG listSize = 0;

        if (data != nullptr)
        {
            const RILPOSITIONINFO_V2& position = *static_cast<const RILPOSITIONINFO_V2 *>(data);
            std::vector<_WWAN_CELL_INFO> cells;

            ULONG total =
                ((position.dwSystemType & RIL_SYSTEMTYPE_TDSCDMA) != 0) +
                ((position.dwSystemType & RIL_SYSTEMTYPE_LTE) != 0) +
                ((position.dwSystemType & RIL_SYSTEMTYPE_UMTS) != 0) +
                ((position.dwSystemType & RIL_SYSTEMTYPE_GSM) != 0) +
                position.dwCntC2KMRL + position.dwCntEUTRAMRL + position.dwCntTDSCDMAMRL +
                position.dwCntUMTSMRL + position.dwCntGSMNMR;
            if (total != 0)
            {
                cells.reserve(total);
            }

            if ((position.dwSystemType & RIL_SYSTEMTYPE_GSM) != 0)
            {
                FillCellInfo(position.stGSMServingCellInfo, cells);
            }
            if ((position.dwSystemType & RIL_SYSTEMTYPE_UMTS) != 0)
            {
                FillCellInfo(position.stUMTSServingCellInfo, cells);
            }
            if ((position.dwSystemType & RIL_SYSTEMTYPE_TDSCDMA) != 0)
            {
                FillCellInfo(position.stTDSCDMAServingCellInfo, cells);
            }
            if ((position.dwSystemType & RIL_SYSTEMTYPE_LTE) != 0)
            {
                FillCellInfo(position.stLTEServingCellInfo, cells);
            }
            if (position.dwCntC2KMRL != 0)
            {
                FillCellInfo(position.rc2kMRL, position.dwCntC2KMRL, cells);
            }
            if (position.dwCntEUTRAMRL != 0)
            {
                FillCellInfo(position.reMRL, position.dwCntEUTRAMRL, cells);
            }
            if (position.dwCntTDSCDMAMRL != 0)
            {
                FillCellInfo(position.rtMRL, position.dwCntTDSCDMAMRL, cells);
            }
            if (position.dwCntUMTSMRL != 0)
            {
                FillCellInfo(position.ruMRL, position.dwCntUMTSMRL, cells);
            }
            if (position.dwCntGSMNMR != 0)
            {
                FillCellInfo(position.rgNMR, position.dwCntGSMNMR, cells);
            }

            ULONG count = (ULONG)cells.size();
            ULONG size = sizeof(_WWAN_CELL_INFO_LIST) + (count != 0 ? sizeof(_WWAN_CELL_INFO) * (count - 1) : 0);
            _WWAN_CELL_INFO_LIST *memory = static_cast<_WWAN_CELL_INFO_LIST *>(WwanMemAlloc(size));
            if (memory != nullptr)
            {
                memset(memory, 0, size);
                memory->Count = count;
                memcpy(memory->Cells, cells.data(), sizeof(_WWAN_CELL_INFO) * count);
                list = memory;
                listSize = size;
            }
        }

        //
        // Without data or memory the result is a success without cells.
        //
        WWAN_INTF_OP_INFO header = {m_requestId, ERROR_SUCCESS, sizeof(header), listSize};
        SendResult(98, &header, sizeof(header), list, listSize);
        if (list != nullptr)
        {
            WwanMemFree(list);
        }
        break;
    }

    case SetImsRoaming:
    case ReloadMultivariantSettings:
    case PSRegistrationStatus:
        break;

    case ResetExecutorConfig:
    {
        WWAN_INTF_OP_INFO header = {m_requestId, ERROR_SUCCESS, sizeof(header), 0};
        SendResult(110, nullptr, 0, &header, sizeof(header));
        break;
    }

    case ResetModem:
    {
        WWAN_INTF_OP_INFO header = {m_requestId, ERROR_SUCCESS, 0, 0};
        SendResult(65, nullptr, 0, &header, sizeof(header));
        break;
    }

    case SoftSwap:
    {
        WWAN_OP_RESULT result;
        result.RequestId = m_requestId;
        result.Status = WWAN_STATUS_FAILURE;
        if (data != nullptr)
        {
            result.Status = ERROR_SUCCESS;
            result.Value = *static_cast<const ULONG *>(data);
        }
        SendResult(64, nullptr, 0, &result, sizeof(result));
        break;
    }

    case VendorSpecific:
    {
        WWAN_INTF_OP_INFO header = {m_requestId, ERROR_SUCCESS, sizeof(header), dataSize};
        SendResult(66, &header, sizeof(header), data, (ULONG)dataSize);
        break;
    }

    case UnlockPin:
    case EnablePin:
    case DisablePin:
    case ChangePin:
    {
        notification = 102;
        if (m_type == EnablePin || m_type == DisablePin)
        {
            notification = 103;
        }
        else if (m_type == ChangePin)
        {
            notification = 104;
        }
        WWAN_INTF_OP_INFO header = {m_requestId, ERROR_SUCCESS, sizeof(header), 0};
        SendResult(notification, nullptr, 0, &header, sizeof(header));
        break;
    }

    case GetPinLockState:
    {
        WWAN_INTF_OP_INFO header = {m_requestId, ERROR_SUCCESS, sizeof(header), 0};
        SendResult(105, &header, sizeof(header), data, sizeof(RILUICCLOCKSTATE));
        break;
    }

    case ModemLogging:
    case EnableModemFilters:
    case DisableModemFilters:
    case StartModemLogs:
    case StopModemLogs:
    case DrainModemLogs:
    {
        WWAN_INTF_OP_INFO header = {m_requestId, ERROR_SUCCESS, sizeof(header), 0};
        SendResult(109, nullptr, 0, &header, sizeof(header));
        break;
    }

    case DeactivatePerso:
    {
        WWAN_INTF_OP_INFO header = {m_requestId, ERROR_SUCCESS, sizeof(header), 0};
        SendResult(106, &header, sizeof(header), data, sizeof(RILPERSODEACTIVATIONSTATE));
        break;
    }

    default:
    {
        ULONG64 sequenceNumber = NextTelemetrySequenceNumber();
        TraceLoggingWrite(
            g_hCellTelemetryProvider,
            "UnexpectedAsyncCellularCmd",
            TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE),
            TraceLoggingUInt64(sequenceNumber, "SeqN"),
            TraceLoggingString("Succeeded", "Status"),
            TraceLoggingGuid(m_interfaceId, "InterfaceGuid"),
            TraceLoggingUInt32(m_modemIndex, "ModemIndex"),
            TraceLoggingUInt32(m_executorIndex, "ExecutorIndex"),
            TraceLoggingUInt32(m_type, "CommandType"));
        MicrosoftTelemetryAssertTriggeredNoArgs();
        break;
    }
    }
}

void WwanAsyncCellularCommand::Failed(HRESULT)
{
    WWAN_INTF_OP_INFO header = {m_requestId, WWAN_STATUS_FAILURE, sizeof(header), 0};
    WWAN_OP_RESULT result = {m_requestId, WWAN_STATUS_FAILURE, 0};
    ULONG notification;

    switch (m_type)
    {
    case GetVoiceDomain:
        SendResult(62, nullptr, 0, &result, sizeof(result));
        break;

    case GetImsCapabilities:
        SendResult(63, nullptr, 0, &result, sizeof(result));
        break;

    case GetUiccCardInfo:
    case GetUiccRecordStatus:
    case ReadUiccFile:
    case ReadUiccFileOfLine:
        if (m_type == GetUiccCardInfo)
        {
            notification = 68;
        }
        else if (m_type == GetUiccRecordStatus)
        {
            notification = 71;
        }
        else
        {
            notification = 69;
        }
        SendResult(notification, nullptr, 0, &header, sizeof(header));
        WriteUiccEvent(WwanUICCAsyncCallbackError);
        break;

    case GetPositionInfo:
        SendResult(98, nullptr, 0, &header, sizeof(header));
        break;

    case SetImsRoaming:
    case ReloadMultivariantSettings:
    case PSRegistrationStatus:
        //
        // Nobody waits for these.
        //
        WriteUiccEvent(NoNotiAsyncCellularCmdCallbackFailed);
        break;

    case ResetExecutorConfig:
        SendResult(110, nullptr, 0, &header, sizeof(header));
        break;

    case ResetModem:
        SendResult(65, nullptr, 0, &header, sizeof(header));
        break;

    case SoftSwap:
        SendResult(64, nullptr, 0, &result, sizeof(result));
        break;

    case VendorSpecific:
        SendResult(66, nullptr, 0, &header, sizeof(header));
        break;

    case UnlockPin:
    case EnablePin:
    case DisablePin:
    case ChangePin:
    case GetPinLockState:
        notification = 102;
        if (m_type == EnablePin || m_type == DisablePin)
        {
            notification = 103;
        }
        else if (m_type == ChangePin)
        {
            notification = 104;
        }
        else if (m_type == GetPinLockState)
        {
            notification = 105;
        }
        SendResult(notification, nullptr, 0, &header, sizeof(header));
        break;

    case ModemLogging:
    case EnableModemFilters:
    case DisableModemFilters:
    case StartModemLogs:
    case StopModemLogs:
    case DrainModemLogs:
        SendResult(109, nullptr, 0, &header, sizeof(header));
        break;

    case DeactivatePerso:
        SendResult(106, nullptr, 0, &header, sizeof(header));
        break;

    default:
    {
        ULONG64 sequenceNumber = NextTelemetrySequenceNumber();
        TraceLoggingWrite(
            g_hCellTelemetryProvider,
            "UnexpectedAsyncCellularCmd",
            TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE),
            TraceLoggingUInt64(sequenceNumber, "SeqN"),
            TraceLoggingString("Failed", "Status"),
            TraceLoggingGuid(m_interfaceId, "InterfaceGuid"),
            TraceLoggingUInt32(m_modemIndex, "ModemIndex"),
            TraceLoggingUInt32(m_executorIndex, "ExecutorIndex"),
            TraceLoggingUInt32(m_type, "CommandType"));
        MicrosoftTelemetryAssertTriggeredNoArgs();
        break;
    }
    }
}

void WwanAsyncCellularCommand::FillCellInfo(const RILPOSITIONINFOGSM& serving, std::vector<_WWAN_CELL_INFO>& cells)
{
    _WWAN_CELL_INFO cell = {};
    cell.Params = WwanCellInfoCellType | WwanCellInfoServing;
    cell.CellType = RIL_SYSTEMTYPE_GSM;
    cell.Serving = TRUE;

    const DWORD providerMask = RIL_PARAM_POSITION_GSM_MCC | RIL_PARAM_POSITION_GSM_MNC;
    if ((serving.dwParams & providerMask) == providerMask)
    {
        FillProviderId(serving.dwMobileCountryCode, serving.dwMobileNetworkCode, cell);
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_GSM_LAC) != 0)
    {
        cell.Params |= WwanCellInfoAreaCode;
        cell.AreaCode = serving.dwLocationAreaCode;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_GSM_CELLID) != 0)
    {
        cell.Params |= WwanCellInfoCellId;
        cell.CellId = serving.dwCellID;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_GSM_TA) != 0)
    {
        cell.Params |= WwanCellInfoTimingAdvance;
        cell.TimingAdvance = serving.dwTimingAdvance;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_GSM_ARFCN) != 0)
    {
        cell.Params |= WwanCellInfoChannel;
        cell.Channel = serving.dwARFCN;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_GSM_BSID) != 0)
    {
        cell.Params |= WwanCellInfoBaseStationId;
        cell.BaseStationId = serving.dwBaseStationID;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_GSM_RXLEVEL) != 0)
    {
        cell.Params |= WwanCellInfoSignal;
        cell.Signal = serving.dwRxLevel;
    }
    cells.push_back(cell);
}

void WwanAsyncCellularCommand::FillCellInfo(const RILPOSITIONINFOUMTS& serving, std::vector<_WWAN_CELL_INFO>& cells)
{
    _WWAN_CELL_INFO cell = {};
    cell.Params = WwanCellInfoCellType | WwanCellInfoServing;
    cell.CellType = RIL_SYSTEMTYPE_UMTS;
    cell.Serving = TRUE;

    const DWORD providerMask = RIL_PARAM_POSITION_UMTS_MCC | RIL_PARAM_POSITION_UMTS_MNC;
    if ((serving.dwParams & providerMask) == providerMask)
    {
        FillProviderId(serving.dwMobileCountryCode, serving.dwMobileNetworkCode, cell);
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_UMTS_LAC) != 0)
    {
        cell.Params |= WwanCellInfoAreaCode;
        cell.AreaCode = serving.dwLocationAreaCode;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_UMTS_CELLID) != 0)
    {
        cell.Params |= WwanCellInfoCellId;
        cell.CellId = serving.dwCellID;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_UMTS_FREQINFO_UL) != 0)
    {
        cell.Params |= WwanCellInfoFrequencyUL;
        cell.FrequencyUL = serving.dwFrequencyInfoUL;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_UMTS_FREQINFO_DL) != 0)
    {
        cell.Params |= WwanCellInfoFrequencyDL;
        cell.FrequencyDL = serving.dwFrequencyInfoDL;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_UMTS_FREQINFO_NT) != 0)
    {
        cell.Params |= WwanCellInfoFrequencyNT;
        cell.FrequencyNT = serving.dwFrequencyInfoNT;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_UMTS_UARFCN) != 0)
    {
        cell.Params |= WwanCellInfoChannel;
        cell.Channel = serving.dwUARFCN;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_UMTS_PRIMARY_SC) != 0)
    {
        cell.Params |= WwanCellInfoPrimaryScramblingCode;
        cell.PrimaryScramblingCode = serving.dwPrimaryScramblingCode;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_UMTS_RSCP) != 0)
    {
        cell.Params |= WwanCellInfoSignal;
        cell.Signal = serving.dwRSCP;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_UMTS_ECNO) != 0)
    {
        cell.Params |= WwanCellInfoEcno;
        cell.Ecno = serving.dwECNO;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_UMTS_PATHLOSS) != 0)
    {
        cell.Params |= WwanCellInfoPathLoss;
        cell.PathLoss = serving.dwPathLoss;
    }
    cells.push_back(cell);
}

void WwanAsyncCellularCommand::FillCellInfo(const RILPOSITIONINFOTDSCDMA& serving, std::vector<_WWAN_CELL_INFO>& cells)
{
    _WWAN_CELL_INFO cell = {};
    cell.Params = WwanCellInfoCellType | WwanCellInfoServing;
    cell.CellType = RIL_SYSTEMTYPE_TDSCDMA;
    cell.Serving = TRUE;

    const DWORD providerMask = RIL_PARAM_POSITION_TDSCDMA_MCC | RIL_PARAM_POSITION_TDSCDMA_MNC;
    if ((serving.dwParams & providerMask) == providerMask)
    {
        FillProviderId(serving.dwMobileCountryCode, serving.dwMobileNetworkCode, cell);
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_TDSCDMA_LAC) != 0)
    {
        cell.Params |= WwanCellInfoAreaCode;
        cell.AreaCode = serving.dwLocationAreaCode;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_TDSCDMA_CELLID) != 0)
    {
        cell.Params |= WwanCellInfoCellId;
        cell.CellId = serving.dwCellID;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_TDSCDMA_UARFCN) != 0)
    {
        cell.Params |= WwanCellInfoChannel;
        cell.Channel = serving.dwUARFCN;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_TDSCDMA_CELLPARAM) != 0)
    {
        cell.Params |= WwanCellInfoCellParameterId;
        cell.CellParameterId = serving.dwCellParameterID;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_TDSCDMA_TA) != 0)
    {
        cell.Params |= WwanCellInfoTimingAdvance;
        cell.TimingAdvance = serving.dwTimingAdvance;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_TDSCDMA_RSCP) != 0)
    {
        cell.Params |= WwanCellInfoSignal;
        cell.Signal = serving.dwRSCP;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_TDSCDMA_PATHLOSS) != 0)
    {
        cell.Params |= WwanCellInfoPathLoss;
        cell.PathLoss = serving.dwPathLoss;
    }
    cells.push_back(cell);
}

void WwanAsyncCellularCommand::FillCellInfo(const RILPOSITIONINFOLTE& serving, std::vector<_WWAN_CELL_INFO>& cells)
{
    _WWAN_CELL_INFO cell = {};
    cell.Params = WwanCellInfoCellType | WwanCellInfoServing;
    cell.CellType = RIL_SYSTEMTYPE_LTE;
    cell.Serving = TRUE;

    const DWORD providerMask = RIL_PARAM_POSITION_LTE_MCC | RIL_PARAM_POSITION_LTE_MNC;
    if ((serving.dwParams & providerMask) == providerMask)
    {
        FillProviderId(serving.dwMobileCountryCode, serving.dwMobileNetworkCode, cell);
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_LTE_CELLID) != 0)
    {
        cell.Params |= WwanCellInfoCellId;
        cell.CellId = serving.dwCellID;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_LTE_EARFCN) != 0)
    {
        cell.Params |= WwanCellInfoChannel;
        cell.Channel = serving.dwEARFCN;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_LTE_PHYSCELLID) != 0)
    {
        cell.Params |= WwanCellInfoPhysicalCellId;
        cell.PhysicalCellId = serving.dwPhysCellID;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_LTE_TAC) != 0)
    {
        cell.Params |= WwanCellInfoAreaCode;
        cell.AreaCode = serving.dwTAC;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_LTE_RSRP) != 0)
    {
        cell.Params |= WwanCellInfoSignal;
        cell.Signal = serving.dwRSRP;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_LTE_RSRQ) != 0)
    {
        cell.Params |= WwanCellInfoRsrq;
        cell.Rsrq = serving.dwRSRQ;
    }
    if ((serving.dwParams & RIL_PARAM_POSITION_LTE_TA) != 0)
    {
        cell.Params |= WwanCellInfoTimingAdvance;
        cell.TimingAdvance = serving.dwTimingAdvance;
    }
    cells.push_back(cell);
}

void WwanAsyncCellularCommand::FillCellInfo(
    const RILGSMNMR * const neighbors, ULONG count, std::vector<_WWAN_CELL_INFO>& cells)
{
    for (ULONG i = 0; i < count; i++)
    {
        const RILGSMNMR& neighbor = neighbors[i];
        _WWAN_CELL_INFO cell = {};
        cell.Params = WwanCellInfoCellType | WwanCellInfoServing;
        cell.CellType = RIL_SYSTEMTYPE_GSM;

        const DWORD providerMask = RIL_PARAM_GSMNMR_MCC | RIL_PARAM_GSMNMR_MNC;
        if ((neighbor.dwParams & providerMask) == providerMask)
        {
            FillProviderId(neighbor.dwMobileCountryCode, neighbor.dwMobileNetworkCode, cell);
        }
        if ((neighbor.dwParams & RIL_PARAM_GSMNMR_LAC) != 0)
        {
            cell.Params |= WwanCellInfoAreaCode;
            cell.AreaCode = neighbor.dwLocationAreaCode;
        }
        if ((neighbor.dwParams & RIL_PARAM_GSMNMR_CELLID) != 0)
        {
            cell.Params |= WwanCellInfoCellId;
            cell.CellId = neighbor.dwCellID;
        }
        if ((neighbor.dwParams & RIL_PARAM_GSMNMR_ARFCN) != 0)
        {
            cell.Params |= WwanCellInfoChannel;
            cell.Channel = neighbor.dwARFCN;
        }
        if ((neighbor.dwParams & RIL_PARAM_GSMNMR_BSID) != 0)
        {
            cell.Params |= WwanCellInfoBaseStationId;
            cell.BaseStationId = neighbor.dwBaseStationID;
        }
        if ((neighbor.dwParams & RIL_PARAM_GSMNMR_RXLEVEL) != 0)
        {
            cell.Params |= WwanCellInfoSignal;
            cell.Signal = neighbor.dwRxLevel;
        }
        if (neighbor.dwParams != 0)
        {
            cells.push_back(cell);
        }
    }
}

void WwanAsyncCellularCommand::FillCellInfo(
    const RILUMTSMRL * const neighbors, ULONG count, std::vector<_WWAN_CELL_INFO>& cells)
{
    for (ULONG i = 0; i < count; i++)
    {
        const RILUMTSMRL& neighbor = neighbors[i];
        _WWAN_CELL_INFO cell = {};
        cell.Params = WwanCellInfoCellType | WwanCellInfoServing;
        cell.CellType = RIL_SYSTEMTYPE_UMTS;

        const DWORD providerMask = RIL_PARAM_UMTSMRL_MCC | RIL_PARAM_UMTSMRL_MNC;
        if ((neighbor.dwParams & providerMask) == providerMask)
        {
            FillProviderId(neighbor.dwMobileCountryCode, neighbor.dwMobileNetworkCode, cell);
        }
        if ((neighbor.dwParams & RIL_PARAM_UMTSMRL_LAC) != 0)
        {
            cell.Params |= WwanCellInfoAreaCode;
            cell.AreaCode = neighbor.dwLocationAreaCode;
        }
        if ((neighbor.dwParams & RIL_PARAM_UMTSMRL_CELLID) != 0)
        {
            cell.Params |= WwanCellInfoCellId;
            cell.CellId = neighbor.dwCellID;
        }
        if ((neighbor.dwParams & RIL_PARAM_UMTSMRL_UARFCN) != 0)
        {
            cell.Params |= WwanCellInfoChannel;
            cell.Channel = neighbor.dwUARFCN;
        }
        if ((neighbor.dwParams & RIL_PARAM_UMTSMRL_PRIMARY_SC) != 0)
        {
            cell.Params |= WwanCellInfoPrimaryScramblingCode;
            cell.PrimaryScramblingCode = neighbor.dwPrimaryScramblingCode;
        }
        if ((neighbor.dwParams & RIL_PARAM_UMTSMRL_RSCP) != 0)
        {
            cell.Params |= WwanCellInfoSignal;
            cell.Signal = neighbor.dwRSCP;
        }
        if ((neighbor.dwParams & RIL_PARAM_UMTSMRL_ECNO) != 0)
        {
            cell.Params |= WwanCellInfoEcno;
            cell.Ecno = neighbor.dwECNO;
        }
        if ((neighbor.dwParams & RIL_PARAM_UMTSMRL_PATHLOSS) != 0)
        {
            cell.Params |= WwanCellInfoPathLoss;
            cell.PathLoss = neighbor.dwPathLoss;
        }
        if (neighbor.dwParams != 0)
        {
            cells.push_back(cell);
        }
    }
}

void WwanAsyncCellularCommand::FillCellInfo(
    const RILTDSCDMAMRL * const neighbors, ULONG count, std::vector<_WWAN_CELL_INFO>& cells)
{
    for (ULONG i = 0; i < count; i++)
    {
        const RILTDSCDMAMRL& neighbor = neighbors[i];
        _WWAN_CELL_INFO cell = {};
        cell.Params = WwanCellInfoCellType | WwanCellInfoServing;
        cell.CellType = RIL_SYSTEMTYPE_TDSCDMA;

        const DWORD providerMask = RIL_PARAM_TDSCDMAMRL_MCC | RIL_PARAM_TDSCDMAMRL_MNC;
        if ((neighbor.dwParams & providerMask) == providerMask)
        {
            FillProviderId(neighbor.dwMobileCountryCode, neighbor.dwMobileNetworkCode, cell);
        }
        if ((neighbor.dwParams & RIL_PARAM_TDSCDMAMRL_LAC) != 0)
        {
            cell.Params |= WwanCellInfoAreaCode;
            cell.AreaCode = neighbor.dwLocationAreaCode;
        }
        if ((neighbor.dwParams & RIL_PARAM_TDSCDMAMRL_CELLID) != 0)
        {
            cell.Params |= WwanCellInfoCellId;
            cell.CellId = neighbor.dwCellID;
        }
        if ((neighbor.dwParams & RIL_PARAM_TDSCDMAMRL_UARFCN) != 0)
        {
            cell.Params |= WwanCellInfoChannel;
            cell.Channel = neighbor.dwUARFCN;
        }
        if ((neighbor.dwParams & RIL_PARAM_TDSCDMAMRL_CELLPARAM) != 0)
        {
            cell.Params |= WwanCellInfoCellParameterId;
            cell.CellParameterId = neighbor.dwCellParameterID;
        }
        if ((neighbor.dwParams & RIL_PARAM_TDSCDMAMRL_RSCP) != 0)
        {
            cell.Params |= WwanCellInfoSignal;
            cell.Signal = neighbor.dwRSCP;
        }
        if ((neighbor.dwParams & RIL_PARAM_TDSCDMAMRL_PATHLOSS) != 0)
        {
            cell.Params |= WwanCellInfoPathLoss;
            cell.PathLoss = neighbor.dwPathLoss;
        }
        if (neighbor.dwParams != 0)
        {
            cells.push_back(cell);
        }
    }
}

void WwanAsyncCellularCommand::FillCellInfo(
    const RILEUTRAMRL * const neighbors, ULONG count, std::vector<_WWAN_CELL_INFO>& cells)
{
    for (ULONG i = 0; i < count; i++)
    {
        const RILEUTRAMRL& neighbor = neighbors[i];
        _WWAN_CELL_INFO cell = {};
        cell.Params = WwanCellInfoCellType | WwanCellInfoServing;
        cell.CellType = RIL_SYSTEMTYPE_LTE;

        const DWORD providerMask = RIL_PARAM_EUTRAMRL_MCC | RIL_PARAM_EUTRAMRL_MNC;
        if ((neighbor.dwParams & providerMask) == providerMask)
        {
            FillProviderId(neighbor.dwMobileCountryCode, neighbor.dwMobileNetworkCode, cell);
        }
        if ((neighbor.dwParams & RIL_PARAM_EUTRAMRL_CELLID) != 0)
        {
            cell.Params |= WwanCellInfoCellId;
            cell.CellId = neighbor.dwCellID;
        }
        if ((neighbor.dwParams & RIL_PARAM_EUTRAMRL_EARFCN) != 0)
        {
            cell.Params |= WwanCellInfoChannel;
            cell.Channel = neighbor.dwEARFCN;
        }
        if ((neighbor.dwParams & RIL_PARAM_EUTRAMRL_PHYSCELLID) != 0)
        {
            cell.Params |= WwanCellInfoPhysicalCellId;
            cell.PhysicalCellId = neighbor.dwPhysCellID;
        }
        if ((neighbor.dwParams & RIL_PARAM_EUTRAMRL_TAC) != 0)
        {
            cell.Params |= WwanCellInfoAreaCode;
            cell.AreaCode = neighbor.dwTAC;
        }
        if ((neighbor.dwParams & RIL_PARAM_EUTRAMRL_RSRP) != 0)
        {
            cell.Params |= WwanCellInfoSignal;
            cell.Signal = neighbor.dwRSRP;
        }
        if ((neighbor.dwParams & RIL_PARAM_EUTRAMRL_RSRQ) != 0)
        {
            cell.Params |= WwanCellInfoRsrq;
            cell.Rsrq = neighbor.dwRSRQ;
        }
        if (neighbor.dwParams != 0)
        {
            cells.push_back(cell);
        }
    }
}

//
// The list of CDMA cells also has the serving one.
//
void WwanAsyncCellularCommand::FillCellInfo(
    const RILC2KMRL * const neighbors, ULONG count, std::vector<_WWAN_CELL_INFO>& cells)
{
    for (ULONG i = 0; i < count; i++)
    {
        const RILC2KMRL& neighbor = neighbors[i];
        _WWAN_CELL_INFO cell = {};
        cell.Params = WwanCellInfoCellType;
        cell.CellType = RIL_SYSTEMTYPE_1XRTT;

        if ((neighbor.dwParams & RIL_PARAM_C2KMRL_SERVING) != 0)
        {
            cell.Params |= WwanCellInfoServing;
            cell.Serving = neighbor.fServing == TRUE;
        }
        if ((neighbor.dwParams & RIL_PARAM_C2KMRL_SID) != 0)
        {
            cell.Params |= WwanCellInfoSystemId;
            cell.SystemId = neighbor.dwSID;
        }
        if ((neighbor.dwParams & RIL_PARAM_C2KMRL_NID) != 0)
        {
            cell.Params |= WwanCellInfoNetworkId;
            cell.NetworkId = neighbor.dwNID;
        }
        if ((neighbor.dwParams & RIL_PARAM_C2KMRL_BSID) != 0)
        {
            cell.Params |= WwanCellInfoBaseStationId;
            cell.BaseStationId = neighbor.dwBaseStationID;
        }
        if ((neighbor.dwParams & RIL_PARAM_C2KMRL_BASELAT) != 0)
        {
            cell.Params |= WwanCellInfoBaseLatitude;
            cell.BaseLatitude = neighbor.dwBaseLat;
        }
        if ((neighbor.dwParams & RIL_PARAM_C2KMRL_BASELONG) != 0)
        {
            cell.Params |= WwanCellInfoBaseLongitude;
            cell.BaseLongitude = neighbor.dwBaseLong;
        }
        if ((neighbor.dwParams & RIL_PARAM_C2KMRL_REFPN) != 0)
        {
            cell.Params |= WwanCellInfoChannel;
            cell.Channel = neighbor.dwRefPN;
        }
        if ((neighbor.dwParams & RIL_PARAM_C2KMRL_GPSSECONDS) != 0)
        {
            cell.Params |= WwanCellInfoGpsSeconds;
            cell.GpsSeconds = neighbor.dwGPSSeconds;
        }
        if ((neighbor.dwParams & RIL_PARAM_C2KMRL_PILOTSTRENGTH) != 0)
        {
            cell.Params |= WwanCellInfoSignal;
            cell.Signal = neighbor.dwPilotStrength;
        }
        if (neighbor.dwParams != 0)
        {
            cells.push_back(cell);
        }
    }
}

void WwanAsyncCellularCommand::FillProviderId(
    ULONG mobileCountryCode, ULONG mobileNetworkCode, _WWAN_CELL_INFO& cell)
{
    if (mobileCountryCode < 1000 && mobileNetworkCode < 1000)
    {
        cell.Params |= WwanCellInfoProviderId;
        if ((NetworkCodeLengthTable[mobileCountryCode >> 3] & (1 << (mobileCountryCode & 7))) != 0)
        {
            StringCchPrintfW(
                cell.ProviderId, ARRAYSIZE(cell.ProviderId), L"%03d%03d", mobileCountryCode, mobileNetworkCode);
        }
        else
        {
            StringCchPrintfW(
                cell.ProviderId, ARRAYSIZE(cell.ProviderId), L"%03d%02d", mobileCountryCode, mobileNetworkCode);
        }
    }
}
