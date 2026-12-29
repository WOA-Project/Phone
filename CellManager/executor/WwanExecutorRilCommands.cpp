/*++

Module Name:

    WwanExecutorRilCommands.cpp

Abstract:

    What the clients of the WWAN service ask of a phone modem: search and choice
    of an operator, power, and the requests that the modem container of
    CellManager answers later.

--*/

#include "pch.h"
#include "CellService.h"
#include "WwanAsyncCellularCommand.h"
#include "WwanExecutorRil.h"

namespace
{
const ULONG PcoServiceCapability = 0x80;        // in OptionalServiceCaps
const ULONG WwanApiPcoData = 0x22;

enum WWAN_DATA_CLASS_VALUE : ULONG              // values of wwan.h
{
    WWAN_DATA_CLASS_GPRS = 0x1,
    WWAN_DATA_CLASS_EDGE = 0x2,
    WWAN_DATA_CLASS_UMTS = 0x4,
    WWAN_DATA_CLASS_HSDPA = 0x8,
    WWAN_DATA_CLASS_HSUPA = 0x10,
    WWAN_DATA_CLASS_LTE = 0x20,
    WWAN_DATA_CLASS_1XRTT = 0x10000,
    WWAN_DATA_CLASS_1XEVDO = 0x20000,
    WWAN_DATA_CLASS_1XEVDO_REVA = 0x40000,
    WWAN_DATA_CLASS_1XEVDV = 0x80000,
    WWAN_DATA_CLASS_3XRTT = 0x100000,
    WWAN_DATA_CLASS_1XEVDO_REVB = 0x200000,
    WWAN_DATA_CLASS_UMB = 0x400000,
    WWAN_DATA_CLASS_CUSTOM = 0x80000000
};

ULONG SystemTypesFromDataClass(ULONG dataClass)
{
    switch (dataClass)
    {
    case WWAN_DATA_CLASS_GPRS:
    case WWAN_DATA_CLASS_EDGE:
        return RIL_SYSTEMTYPE_GSM;
    case WWAN_DATA_CLASS_UMTS:
    case WWAN_DATA_CLASS_HSDPA:
    case WWAN_DATA_CLASS_HSUPA:
        return RIL_SYSTEMTYPE_UMTS;
    case WWAN_DATA_CLASS_LTE:
        return RIL_SYSTEMTYPE_LTE;
    case WWAN_DATA_CLASS_1XRTT:
    case WWAN_DATA_CLASS_3XRTT:
        return RIL_SYSTEMTYPE_1XRTT;
    case WWAN_DATA_CLASS_1XEVDO:
    case WWAN_DATA_CLASS_1XEVDO_REVA:
    case WWAN_DATA_CLASS_1XEVDV:
    case WWAN_DATA_CLASS_1XEVDO_REVB:
        return RIL_SYSTEMTYPE_EVDO;
    case WWAN_DATA_CLASS_UMB:
    case WWAN_DATA_CLASS_CUSTOM:
        return RIL_SYSTEMTYPE_TDSCDMA;
    default:
        return RIL_SYSTEMTYPE_NONE;
    }
}
}

//
// The operators found do not come as a notification: CellManager publishes them
// in the AvailableOperators state of the CAN.
//
ULONG CWwanExecutorRil::Scan(ULONG *requestId, ULONG *reasonCode, ULONG)
{
    *requestId = 0;
    *reasonCode = 0;

    HRESULT hr = CellService::GetServiceInstance()->ScanForAvailableOperators(
        m_modemId, m_interfaceId, RIL_SYSTEMTYPE_ALL);
    if (FAILED(hr))
    {
        *reasonCode = WwanStatusFromHResult(hr);
    }
    return WwanErrorFromHResult(hr);
}

//
// The choice is saved, so it holds after a restart, too.
//
ULONG CWwanExecutorRil::Register(
    _WWAN_REGISTER_MODE mode, PCWSTR providerId, ULONG dataClass, ULONG *requestId, ULONG *reasonCode)
{
    //
    // CellManager does without cbSize.
    //
    RILSYSTEMSELECTIONPREFS_V2 preferences = {};
    preferences.dwExecutor = m_executorIndex;
    preferences.dwParams = RIL_PARAM_SSP_EXECUTOR | RIL_PARAM_SSP_SYSTEMTYPES | RIL_PARAM_SSP_MODE;
    if (mode == WwanRegisterModeManual)
    {
        preferences.dwMode = RIL_OPSELMODE_MANUAL;
        StringCchCopyW(preferences.plmnInfo.wszLongName, ARRAYSIZE(preferences.plmnInfo.wszLongName), providerId);
        preferences.plmnInfo.dwParams = RIL_PARAM_ON_LONGNAME;
        preferences.dwParams |= RIL_PARAM_SSP_PLMNINFO;
    }
    else
    {
        preferences.dwMode = RIL_OPSELMODE_AUTOMATIC;
    }
    preferences.dwSystemTypes = SystemTypesFromDataClass(dataClass);

    GUID voiceCanId;
    getCellularVoiceCanGuid(voiceCanId);

    HRESULT hr = CellService::GetServiceInstance()->SaveRegistrationPreferences(
        m_modemId, voiceCanId, &preferences, RIL_SSSPFLAG_ALL);
    if (FAILED(hr))
    {
        *reasonCode = WwanStatusFromHResult(hr);
    }
    else
    {
        *reasonCode = 0;
        *requestId = 0;
    }
    return WwanErrorFromHResult(hr);
}

ULONG CWwanExecutorRil::DoRadioState(_WWAN_RADIO radio, ULONG *requestId, ULONG *reasonCode)
{
    *reasonCode = 0;
    if (requestId != nullptr)
    {
        *requestId = 0;
    }

    HRESULT hr = CellService::GetServiceInstance()->SetPowerState(
        m_modemId, (radio == WwanRadioOn) ? MODEM_POWER_ON : MODEM_POWER_OFF, PowerStateChangeReason_UserChoice);
    if (FAILED(hr))
    {
        *reasonCode = WwanStatusFromHResult(hr);
    }
    return WwanErrorFromHResult(hr);
}

//
// Hands a request to CellManager. Its result comes as a notification with the
// id. A command that CellManager does not take is lost.
//
ULONG CWwanExecutorRil::AsyncCellularCommandHelper(
    ULONG inputSize,
    const BYTE *input,
    ULONG *requestId,
    ULONG *reasonCode,
    AsyncCellularCommand::ASYNCCELLULARCMDTYPE type,
    const GUID& canId)
{
    ULONG error = ERROR_OUTOFMEMORY;

    if (requestId != nullptr)
    {
        *requestId = CWwanManager::GetNextRequestId();
    }

    WwanAsyncCellularCommand *command = new (std::nothrow) WwanAsyncCellularCommand(
        type, input, inputSize, (requestId != nullptr) ? *requestId : 0, m_interfaceId);
    if (command != nullptr)
    {
        HRESULT hr = HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
        CellService *cellService = CellService::GetServiceInstance();
        if (cellService != nullptr)
        {
            hr = cellService->EnqueueAsyncCellularCommand(m_modemId, canId, command);
        }
        error = WwanErrorFromHResult(hr);
    }

    if (reasonCode != nullptr)
    {
        *reasonCode = (error != ERROR_SUCCESS) ? WWAN_STATUS_FAILURE : ERROR_SUCCESS;
    }
    WwanLog::Info(
        "CWwanExecutorRil::AsyncCellularCommandHelper", nullptr, L"CellManager async command %d cause 0x%x", type,
        error);
    return error;
}

ULONG CWwanExecutorRil::DoVendorSpecific(
    _WWAN_VENDOR_SPECIFIC *data, ULONG, ULONG *requestId, ULONG *reasonCode)
{
    if (data == nullptr)
    {
        return ERROR_INVALID_PARAMETER;
    }
    return AsyncCellularCommandHelper(
        data->DataSize, (data->DataSize != 0) ? data->Data : nullptr, requestId, reasonCode,
        AsyncCellularCommand::VendorSpecific, GUID_NULL);
}

ULONG CWwanExecutorRil::DoSoftswap(ULONG dataSize, const BYTE *data, ULONG *requestId, ULONG *reasonCode)
{
    if ((dataSize != sizeof(ULONG)) || (data == nullptr))
    {
        return ERROR_INVALID_PARAMETER;
    }
    return AsyncCellularCommandHelper(
        dataSize, data, requestId, reasonCode, AsyncCellularCommand::SoftSwap, GUID_NULL);
}

ULONG CWwanExecutorRil::DoResetModem(ULONG dataSize, const BYTE *data, ULONG *requestId, ULONG *reasonCode)
{
    if ((dataSize != sizeof(ULONG)) || (data == nullptr))
    {
        return ERROR_INVALID_PARAMETER;
    }
    return AsyncCellularCommandHelper(
        dataSize, data, requestId, reasonCode, AsyncCellularCommand::ResetModem, GUID_NULL);
}

ULONG CWwanExecutorRil::WwanModemLoggingAction(
    WWAN_MODEM_OPCODE opcode, ULONG dataSize, const ULONG *data, ULONG *requestId, ULONG *reasonCode)
{
    GUID voiceCanId;
    getCellularVoiceCanGuid(voiceCanId);

    AsyncCellularCommand::ASYNCCELLULARCMDTYPE type;
    switch (opcode)
    {
    case WwanModemOpcodeLogging:
        type = AsyncCellularCommand::ModemLogging;
        break;
    case WwanModemOpcodeEnableFilters:
        type = AsyncCellularCommand::EnableModemFilters;
        break;
    case WwanModemOpcodeDisableFilters:
        type = AsyncCellularCommand::DisableModemFilters;
        break;
    case WwanModemOpcodeStartLogs:
        type = AsyncCellularCommand::StartModemLogs;
        break;
    case WwanModemOpcodeStopLogs:
        type = AsyncCellularCommand::StopModemLogs;
        break;
    case WwanModemOpcodeDrainLogs:
        type = AsyncCellularCommand::DrainModemLogs;
        break;
    default:
        *reasonCode = 0xC0040020;
        return *reasonCode;
    }

    AsyncCellularCommandHelper(
        dataSize, reinterpret_cast<const BYTE *>(data), requestId, reasonCode, type, voiceCanId);
    return *reasonCode;
}

ULONG CWwanExecutorRil::GetVoiceDomain(ULONG *requestId)
{
    GUID voiceCanId;
    getCellularVoiceCanGuid(voiceCanId);
    return AsyncCellularCommandHelper(
        0, nullptr, requestId, nullptr, AsyncCellularCommand::GetVoiceDomain, voiceCanId);
}

ULONG CWwanExecutorRil::GetImsCapabilities(ULONG *requestId)
{
    GUID voiceCanId;
    getCellularVoiceCanGuid(voiceCanId);
    return AsyncCellularCommandHelper(
        0, nullptr, requestId, nullptr, AsyncCellularCommand::GetImsCapabilities, voiceCanId);
}

ULONG CWwanExecutorRil::GetCellInformation(ULONG *requestId)
{
    GUID voiceCanId;
    getCellularVoiceCanGuid(voiceCanId);
    return AsyncCellularCommandHelper(
        0, nullptr, requestId, nullptr, AsyncCellularCommand::GetPositionInfo, voiceCanId);
}

ULONG CWwanExecutorRil::ResetExecutorConfig(ULONG *requestId)
{
    GUID voiceCanId;
    getCellularVoiceCanGuid(voiceCanId);
    return AsyncCellularCommandHelper(
        0, nullptr, requestId, nullptr, AsyncCellularCommand::ResetExecutorConfig, voiceCanId);
}

//
// The protocol options of a data connection are known to the miniport only.
//
ULONG CWwanExecutorRil::GetPcoData(ULONG *requestId)
{
    if ((m_optionalFeatures.OptionalServiceCaps & PcoServiceCapability) == 0)
    {
        WwanLog::Error("CWwanExecutorRil::GetPcoData", nullptr, L"PCO is not supported!");
        return ERROR_NOT_SUPPORTED;
    }
    return SendRequest(
        m_interfaceId, WwanRequestCodePcoStatus, WwanQuery, nullptr, 0, WwanApiPcoData, requestId, 0, nullptr, FALSE,
        -1);
}

//
// Files of the card.
//
ULONG CWwanExecutorRil::GetUiccInfo(ULONG *requestId)
{
    GUID voiceCanId;
    getCellularVoiceCanGuid(voiceCanId);
    ULONG error = AsyncCellularCommandHelper(
        0, nullptr, requestId, nullptr, AsyncCellularCommand::GetUiccCardInfo, voiceCanId);
    ETW_UICCOperationResult(requestId, "GetUiccInfo", error);
    return error;
}

ULONG CWwanExecutorRil::ValidateAndConvertUiccFileDescription(
    WWAN_UICCFILE_DESCRIPTION *description, AsyncCellularCommand::UICCFILEPATH_INPUT& input)
{
    if ((description->FilePathLength == 0) || (description->IccIdLength > ARRAYSIZE(description->IccId)) ||
        (description->FilePathLength > ARRAYSIZE(description->FilePath)))
    {
        return ERROR_INVALID_PARAMETER;
    }

    input.appType = description->AppType;
    input.sizeOrRecord = description->SizeOrRecord;
    input.filePathLength = description->FilePathLength;
    input.iccIdLength = description->IccIdLength;
    memcpy_s(input.filePath, sizeof(input.filePath), description->FilePath, sizeof(description->FilePath));
    if (description->IccIdLength != 0)
    {
        memcpy_s(input.iccId, sizeof(input.iccId), description->IccId, description->IccIdLength);
    }
    return ERROR_SUCCESS;
}

ULONG CWwanExecutorRil::GetUiccRecordStatus(ULONG *requestId, WWAN_UICCFILE_DESCRIPTION *description)
{
    GUID voiceCanId;
    getCellularVoiceCanGuid(voiceCanId);

    AsyncCellularCommand::UICCFILEPATH_INPUT input = {};
    ULONG error = (description != nullptr)
        ? ValidateAndConvertUiccFileDescription(description, input) : ERROR_INVALID_PARAMETER;
    if (error == ERROR_SUCCESS)
    {
        error = AsyncCellularCommandHelper(
            sizeof(input), reinterpret_cast<const BYTE *>(&input), requestId, nullptr,
            AsyncCellularCommand::GetUiccRecordStatus, voiceCanId);
        ETW_UICCOperationResult(requestId, "GetUiccRecordStatus", error);
    }
    return error;
}

ULONG CWwanExecutorRil::GetUiccFile(ULONG *requestId, WWAN_UICCFILE_DESCRIPTION *description)
{
    GUID voiceCanId;
    getCellularVoiceCanGuid(voiceCanId);

    AsyncCellularCommand::UICCFILEPATH_INPUT input = {};
    ULONG error = (description != nullptr)
        ? ValidateAndConvertUiccFileDescription(description, input) : ERROR_INVALID_PARAMETER;
    if (error == ERROR_SUCCESS)
    {
        error = AsyncCellularCommandHelper(
            sizeof(input), reinterpret_cast<const BYTE *>(&input), requestId, nullptr,
            AsyncCellularCommand::ReadUiccFile, voiceCanId);
        ETW_UICCOperationResult(requestId, "GetUiccFile", error);
    }
    return error;
}
