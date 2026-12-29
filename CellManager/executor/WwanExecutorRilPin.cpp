/*++

Module Name:

    WwanExecutorRilPin.cpp

Abstract:

    The PINs of the card and the lock of the phone to an operator. The modem
    container does the work; a failed attempt is followed by a query of the lock,
    so that the client gets to know how many attempts are left.

--*/

#include "pch.h"
#include "WwanExecutorRil.h"

namespace
{
//
// A PIN has digits only.
//
std::string NarrowPin(const std::wstring& pin)
{
    std::string result;
    for (WCHAR character : pin)
    {
        result.push_back((char)character);
    }
    return result;
}
}

//
// Without LaunchApp the PIN is in the action. The structures with the strings
// are copied byte by byte, so a PIN has to fit into the string itself: that is
// 15 characters, while an action has room for 16.
//
ULONG CWwanExecutorRil::DoSimPinOperation(
    _WWAN_PIN_ACTION *pinAction, ULONG64 sourceHandle, ULONG *requestId, ULONG *reasonCode)
{
    const RILUICCKEYREF keyRef = WwanRilConverter::_WwanPintoRilKeyRef(pinAction->PinType);
    if ((keyRef == RIL_UICCKEYREF_NEV) && (pinAction->PinType != WwanPinTypeNetworkPin))
    {
        return ERROR_INVALID_PARAMETER;
    }

    const std::wstring pin = pinAction->Pin;
    AsyncCellularCommand::UICC_PIN_INPUT pinInput;
    AsyncCellularCommand::MODEM_PERSO_INPUT persoInput;

    GUID voiceCanId;
    getCellularVoiceCanGuid(voiceCanId);

    pinInput.keyRef = keyRef;
    memcpy(pinInput.lineId, &m_canConfiguration.LineIds[0], sizeof(pinInput.lineId));
    pinInput.pin = NarrowPin(pin);

    AsyncCellularCommand::ASYNCCELLULARCMDTYPE type;
    switch (pinAction->PinOperation)
    {
    case WwanPinOperationEnter:
        if (pinAction->PinType == WwanPinTypeNetworkPin)
        {
            type = AsyncCellularCommand::DeactivatePerso;
            persoInput.persoFeature = m_persoStatus.dwPersoFeature;
            persoInput.code = NarrowPin(pin);
        }
        else
        {
            type = AsyncCellularCommand::UnlockPin;
            if ((pinAction->PinType == WwanPinTypePuk1) || (pinAction->PinType == WwanPinTypePuk2))
            {
                pinInput.unblock = true;
                pinInput.newPin = NarrowPin(pinAction->NewPin);
            }

            //
            // The phone app asked for this one, and it goes on from here.
            //
            if (keyRef == RIL_UICCKEYREF_PIN2)
            {
                return dispatchPIN2PUK2UserInput(pinAction->PinType, pin);
            }
        }
        break;
    case WwanPinOperationEnable:
        type = AsyncCellularCommand::EnablePin;
        break;
    case WwanPinOperationDisable:
        type = AsyncCellularCommand::DisablePin;
        break;
    case WwanPinOperationChange:
        type = AsyncCellularCommand::ChangePin;
        pinInput.newPin = NarrowPin(pinAction->NewPin);
        break;
    default:
        return ERROR_INVALID_DATA;
    }

    ULONG error;
    ULONG newRequestId = 0;
    if (!pinAction->LaunchApp)
    {
        if (type == AsyncCellularCommand::DeactivatePerso)
        {
            error = AsyncCellularCommandHelper(
                sizeof(persoInput), reinterpret_cast<const BYTE *>(&persoInput), &newRequestId, reasonCode, type,
                voiceCanId);
        }
        else
        {
            error = AsyncCellularCommandHelper(
                sizeof(pinInput), reinterpret_cast<const BYTE *>(&pinInput), &newRequestId, reasonCode, type,
                voiceCanId);
        }
    }
    else
    {
        _WWAN_PIN_INFO *pinInfo = nullptr;
        error = GetPinState(&pinInfo);
        if (error == ERROR_SUCCESS)
        {
            error = TryLaunchSIMSecurityUX(pinAction, pinInfo, sourceHandle, &newRequestId);
            WwanMemFree(pinInfo);
        }
    }

    if (error == ERROR_SUCCESS)
    {
        m_pinRequests.push_back({ true, newRequestId, 0, pinAction->PinType, pinAction->PinOperation });
        if (requestId != nullptr)
        {
            *requestId = newRequestId;
        }
    }
    return error;
}

ULONG CWwanExecutorRil::dispatchPIN2PUK2UserInput(const _WWAN_PIN_TYPE& pinType, const std::wstring& pin)
{
    WWAN_PIN2_INPUT_NOTIFICATION input = {};
    input.PinType = pinType;
    input.unknown04 = 1;
    StringCchCopyW(input.Pin, ARRAYSIZE(input.Pin), pin.c_str());
    notify(WwanNotificationPin2Input, sizeof(input), &input);
    return ERROR_SUCCESS;
}

//
// State
//
ULONG CWwanExecutorRil::RequestPinState(ULONG *requestId)
{
    const ULONG newRequestId = CWwanManager::GetNextRequestId();

    WWAN_PIN_STATE_NOTIFICATION state = {};
    state.ExecutorIndex = m_dataExecutorIndex;

    _WWAN_PIN_INFO *pinInfo = nullptr;
    ULONG error = GetPinState(&pinInfo);
    if (error != ERROR_SUCCESS)
    {
        state.Status = WWAN_STATUS_FAILURE;
    }
    else
    {
        state.Status = ERROR_SUCCESS;
        state.PinInfo = *pinInfo;
    }
    notify(WwanNotificationPinState, sizeof(state), &state);

    if ((error == ERROR_SUCCESS) && (requestId != nullptr))
    {
        *requestId = newRequestId;
    }
    if (pinInfo != nullptr)
    {
        WwanMemFree(pinInfo);
    }
    return error;
}

//
// The caller frees the state with WwanMemFree. The lock of the phone only counts
// once the card is open.
//
ULONG CWwanExecutorRil::GetPinState(_WWAN_PIN_INFO **pinInfo)
{
    _WWAN_PIN_INFO *info = static_cast<_WWAN_PIN_INFO *>(WwanMemAlloc(sizeof(_WWAN_PIN_INFO)));
    if (info == nullptr)
    {
        return ERROR_OUTOFMEMORY;
    }
    *info = {};

    switch (m_slotStatus)
    {
    case WNF_CELL_UICC_STATUS_NOT_AVAILABLE:
    case WNF_CELL_UICC_STATUS_UNKNOWN:
        break;
    case WNF_CELL_UICC_STATUS_PIN_VERIFIED:
    case WNF_CELL_UICC_STATUS_NO_PIN:
        if (m_persoStatus.dwState == WNF_CELL_PERSO_STATE_LOCKED)
        {
            info->PinType = WwanPinTypeNetworkPin;
            info->PinState = WwanPinStateEnter;
            info->AttemptsRemaining = m_pinState.VerifyAttemptsLeft;
        }
        else if ((m_persoStatus.dwState == WNF_CELL_PERSO_STATE_NONE) ||
            (m_persoStatus.dwState == WNF_CELL_PERSO_STATE_ACTIVE))
        {
            info->PinType = WwanPinTypePin1;
            info->PinState = WwanPinStateNone;
            info->AttemptsRemaining = m_pinState.VerifyAttemptsLeft;
        }
        break;
    case WNF_CELL_UICC_STATUS_PIN_REQUIRED:
        info->PinType = WwanPinTypePin1;
        info->PinState = WwanPinStateEnter;
        info->AttemptsRemaining = m_pinState.VerifyAttemptsLeft;
        break;
    case WNF_CELL_UICC_STATUS_PUK_REQUIRED:
        info->PinType = WwanPinTypePuk1;
        info->PinState = WwanPinStateEnter;
        info->AttemptsRemaining = m_pinState.UnblockAttemptsLeft;
        break;
    case WNF_CELL_UICC_STATUS_PUK_BLOCKED:
        info->PinType = WwanPinTypePuk1;
        info->PinState = WwanPinStateEnter;
        info->AttemptsRemaining = 0;
        break;
    default:
        WwanMemFree(info);
        return ERROR_INVALID_STATE;
    }

    *pinInfo = info;
    return ERROR_SUCCESS;
}

//
// Results
//
void CWwanExecutorRil::onUiccPinResultFromModem(ULONG notificationCode, const WWAN_INTF_OP_INFO *result)
{
    _PIN_REQUEST_METADATA request = {};
    if (!GetRequestMetadata(result->RequestId, false, request))
    {
        return;
    }

    for (_PIN_REQUEST_METADATA& pending : m_pinRequests)
    {
        if ((pending.FollowUpRequestId == 0) && (pending.RequestId != 0) && (pending.RequestId == result->RequestId))
        {
            pending.FromModem = false;
            break;
        }
    }

    WWAN_PIN_RESULT_NOTIFICATION pinResult = {};
    pinResult.Status = result->Status;
    pinResult.ExecutorIndex = m_dataExecutorIndex;
    pinResult.PinOperation = request.PinOperation;
    pinResult.PinInfo.PinType = request.PinType;

    //
    // The state of the card changes at once here; the change that CellManager
    // publishes comes later.
    //
    switch (notificationCode)
    {
    case WwanNotificationUnlockPinResult:
        m_pinOperationState.ModemState = WwanPinOperationStateModemPin;
        if (result->Status == ERROR_SUCCESS)
        {
            m_slotStatus = WNF_CELL_UICC_STATUS_PIN_VERIFIED;
            m_isPinEnabled = true;
        }
        break;
    case WwanNotificationEnablePinResult:
        m_pinOperationState.ModemState = WwanPinOperationStateModemEnablement;
        if (result->Status == ERROR_SUCCESS)
        {
            m_isPinEnabled = (request.PinOperation == WwanPinOperationEnable);
            m_slotStatus = m_isPinEnabled ? WNF_CELL_UICC_STATUS_PIN_VERIFIED : WNF_CELL_UICC_STATUS_NO_PIN;
        }
        break;
    case WwanNotificationChangePinResult:
        m_pinOperationState.ModemState = WwanPinOperationStateModemPuk;
        break;
    default:
        break;
    }

    //
    // After a failure the client waits for the number of attempts left.
    //
    ULONG error = ERROR_SUCCESS;
    if (result->Status != ERROR_SUCCESS)
    {
        error = requestCurrentUiccLockState(request);
    }
    if ((result->Status == ERROR_SUCCESS) || (error != ERROR_SUCCESS))
    {
        notify(WwanNotificationPinResult, sizeof(pinResult), &pinResult);
        RemoveRequest(result->RequestId, false);
    }
}

ULONG CWwanExecutorRil::requestCurrentUiccLockState(const _PIN_REQUEST_METADATA& request)
{
    AsyncCellularCommand::UICC_PIN_INPUT input;

    GUID voiceCanId;
    getCellularVoiceCanGuid(voiceCanId);

    memcpy(input.lineId, &m_canConfiguration.LineIds[0], sizeof(input.lineId));
    input.keyRef = WwanRilConverter::_WwanPintoRilKeyRef(request.PinType);

    ULONG followUpRequestId = 0;
    ULONG error = AsyncCellularCommandHelper(
        sizeof(input), reinterpret_cast<const BYTE *>(&input), &followUpRequestId, nullptr,
        AsyncCellularCommand::GetPinLockState, voiceCanId);
    if (error == ERROR_SUCCESS)
    {
        m_pinRequests.push_back(
            { true, request.RequestId, followUpRequestId, request.PinType, request.PinOperation });
    }
    return error;
}

void CWwanExecutorRil::onUiccPinStateResultFromModem(
    const WWAN_INTF_OP_INFO *result, const RILUICCLOCKSTATE *lockState)
{
    _PIN_REQUEST_METADATA request = {};
    if (!GetRequestMetadata(result->RequestId, true, request))
    {
        return;
    }

    if (lockState != nullptr)
    {
        if ((lockState->dwParams & RIL_PARAM_UICCLOCKSTATE_VERIFYATTEMPTSLEFT) != 0)
        {
            m_pinState.VerifyAttemptsLeft = lockState->dwVerifyAttemptsLeft;
        }
        if ((lockState->dwParams & RIL_PARAM_UICCLOCKSTATE_UNBLOCKATTEMPTSLEFT) != 0)
        {
            m_pinState.UnblockAttemptsLeft = lockState->dwUnblockAttemptsLeft;
        }
    }

    WWAN_PIN_RESULT_NOTIFICATION pinResult = {};
    pinResult.Status = WWAN_STATUS_FAILURE;
    pinResult.ExecutorIndex = m_dataExecutorIndex;
    pinResult.PinOperation = request.PinOperation;

    _WWAN_PIN_INFO *pinInfo = nullptr;
    if (GetPinState(&pinInfo) == ERROR_SUCCESS)
    {
        pinResult.PinInfo = *pinInfo;
        WwanMemFree(pinInfo);
    }
    notify(WwanNotificationPinResult, sizeof(pinResult), &pinResult);

    RemoveRequest(request.FollowUpRequestId, true);
    RemoveRequest(request.RequestId, false);
}

void CWwanExecutorRil::onPersoResultFromModem(
    const WWAN_INTF_OP_INFO *result, const RILPERSODEACTIVATIONSTATE *state)
{
    _PIN_REQUEST_METADATA request = {};
    if (!GetRequestMetadata(result->RequestId, false, request))
    {
        return;
    }

    if (state != nullptr)
    {
        if ((state->dwParams & RIL_PARAM_PDS_STATE) != 0)
        {
            m_persoStatus.dwState =
                ((state->dwDePersoState == RIL_DEPERSOSTATE_CK_REQUIRED) ||
                 (state->dwDePersoState == RIL_DEPERSOSTATE_PUK_REQUIRED) ||
                 (state->dwDePersoState == RIL_DEPERSOSTATE_PUK_BLOCKED))
                ? WNF_CELL_PERSO_STATE_LOCKED : WNF_CELL_PERSO_STATE_NONE;
        }
        if ((state->dwParams & RIL_PARAM_PDS_CK_ATTEMPTS) != 0)
        {
            m_pinState.VerifyAttemptsLeft = state->dwNumCKAttemptsLeft;
        }
        if ((state->dwParams & RIL_PARAM_PDS_PUK_ATTEMPTS) != 0)
        {
            m_pinState.UnblockAttemptsLeft = state->dwNumPUKAttemptsLeft;
        }
    }

    WWAN_PIN_RESULT_NOTIFICATION pinResult = {};
    pinResult.Status = result->Status;
    pinResult.ExecutorIndex = m_dataExecutorIndex;
    pinResult.PinOperation = request.PinOperation;
    pinResult.PinInfo.PinType = request.PinType;

    _WWAN_PIN_INFO *pinInfo = nullptr;
    if (GetPinState(&pinInfo) == ERROR_SUCCESS)
    {
        pinResult.PinInfo = *pinInfo;
        WwanMemFree(pinInfo);
    }
    notify(WwanNotificationPinResult, sizeof(pinResult), &pinResult);

    RemoveRequest(request.FollowUpRequestId, true);
    RemoveRequest(request.RequestId, false);
}

//
// Has the user enter the PIN when the phone starts, but not before the shell can
// show it.
//
ULONG CWwanExecutorRil::LaunchSIMSecurityUX()
{
    if ((m_isProductReady && !m_isDeviceLocked && m_isSimSecurityUxPending) || m_isShellReady)
    {
        _WWAN_PIN_INFO *pinInfo = nullptr;
        if (GetPinState(&pinInfo) != ERROR_SUCCESS)
        {
            return ERROR_SUCCESS;
        }

        _WWAN_PIN_ACTION pinAction = {};
        pinAction.PinType = pinInfo->PinType;
        pinAction.PinOperation =
            (pinInfo->PinState == WwanPinStateEnter) ? WwanPinOperationEnter : WwanPinOperationMax;

        ULONG requestId = 0;
        if (TryLaunchSIMSecurityUX(&pinAction, pinInfo, 0, &requestId) == ERROR_SUCCESS)
        {
            m_isSimSecurityUxPending = FALSE;
        }
        WwanMemFree(pinInfo);
    }
    return ERROR_SUCCESS;
}
