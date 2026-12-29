/*++

Module Name:

    CellularModemContainerCommands.cpp

Abstract:

    Requests of the WWAN interface to the modem. The answers go to an
    AsyncCellularCommandResponse, or come right away.

--*/

#include "pch.h"
#include "AsyncCellularCommand.h"
#include "CellularModemContainer.h"
#include "WPRegistrationPolicy.h"

//
// Logs of the modem itself. The modem objects of some vendors do not have them.
// The names of the interface and its methods are not public.
//
struct __declspec(uuid("1ca5d8c1-842c-4f59-8a2c-7586a6ec29f5")) IModemLogging : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE EnableModemFilters(
        IEnableModemFilterCompletion *completion, ULONG filters, LONG64 context) = 0;
    virtual HRESULT STDMETHODCALLTYPE DisableModemFilters(
        IDisableModemFilterCompletion *completion, ULONG filters, LONG64 context) = 0;
    virtual HRESULT STDMETHODCALLTYPE StartModemLogs(IStartModemLogsCompletion *completion, LONG64 context) = 0;
    virtual HRESULT STDMETHODCALLTYPE StopModemLogs(IStopModemLogsCompletion *completion, LONG64 context) = 0;
    virtual HRESULT STDMETHODCALLTYPE DrainModemLogs(IDrainModemLogsCompletion *completion, LONG64 context) = 0;
};

//
// The destructor of the response is not public, so it does not go into a
// CComPtr.
//
struct ReleaseResponse
{
    void operator()(AsyncCellularCommandResponse *response) const { response->Release(); }
};

//
// The input of a command, null if it has the wrong size.
//
template <typename T>
static T *GetInputAs(AsyncCellularCommand *command)
{
    return (command->GetInputSize() == sizeof(T)) ? (T *)command->GetInput() : nullptr;
}

HRESULT CCellularModemContainer::Dispatch_AsyncCellularCommand(GUID *canId, AsyncCellularCommand *command)
{
    HRESULT hr = E_INVALIDARG;

    if (command == nullptr)
    {
        return hr;
    }

    AsyncCellularCommandResponse *response = AsyncCellularCommandResponse::CreateInstance(command);
    std::unique_ptr<AsyncCellularCommandResponse, ReleaseResponse> spResponse(response);
    if (response == nullptr)
    {
        return E_OUTOFMEMORY;
    }

    AsyncCellularCommand::ASYNCCELLULARCMDTYPE type = command->GetType();
    switch (type)
    {
    //
    // Requests to the modem.
    //
    case AsyncCellularCommand::ResetModem:
        return m_spModem->ResetModem(response, 0);

    case AsyncCellularCommand::SoftSwap:
    {
        ULONG slotIndex = 0;

        if (command->GetInputSize() == sizeof(ULONG))
        {
            slotIndex = *(ULONG *)command->GetInput();
            hr = Dispatch_SetDataAffinityforSlot(slotIndex);
        }
        if (FAILED(hr))
        {
            response->GetCommand()->Failed(hr);
        }
        else
        {
            response->GetCommand()->Succeeded(&slotIndex, sizeof(slotIndex));
        }
        response->SetCompleted();
        return hr;
    }

    case AsyncCellularCommand::VendorSpecific:
        return m_spModem->SendModemOpaqueCommand(
            response, (BYTE *)command->GetInput(), (ULONG)command->GetInputSize(), 0);

    case AsyncCellularCommand::ReloadMultivariantSettings:
        for (auto& canContainer : m_vCanContainers)
        {
            CComPtr<ICan> can;
            GUID id;

            hr = canContainer->GetCan(&can);
            if (SUCCEEDED(hr) && (can != nullptr))
            {
                hr = can->GetId(&id);
                if (SUCCEEDED(hr) && (id == *canId))
                {
                    canContainer->ReloadMVSetting(false);
                    break;
                }
            }
        }
        if (m_pRegistrationPolicy != nullptr)
        {
            m_pRegistrationPolicy->ReloadMVSetting();
        }
        return hr;

    case AsyncCellularCommand::DeactivatePerso:
    {
        auto input = GetInputAs<AsyncCellularCommand::MODEM_PERSO_INPUT>(command);

        return m_spModem->DeactivatePersoLockOnFeature(
            response, (RILPERSOFEATURE)input->persoFeature, input->code.c_str(), 0);
    }

    case AsyncCellularCommand::PSRegistrationStatus:
        for (auto& canContainer : m_vCanContainers)
        {
            CComPtr<ICan> can;
            GUID id;

            hr = canContainer->GetCan(&can);
            if (SUCCEEDED(hr) && (can != nullptr))
            {
                hr = can->GetId(&id);
                if (SUCCEEDED(hr) && (id == *canId))
                {
                    if (command->GetInputSize() == sizeof(RILREGSTATUSINFO))
                    {
                        canContainer->UpdateRegistrationStatusFromPS((RILREGSTATUSINFO *)command->GetInput(), 1);
                    }
                    break;
                }
            }
        }
        return hr;

    //
    // Requests to an executor, or where the executor only has to be known.
    //
    case AsyncCellularCommand::GetVoiceDomain:
    case AsyncCellularCommand::GetImsCapabilities:
    case AsyncCellularCommand::GetUiccCardInfo:
    case AsyncCellularCommand::GetPositionInfo:
    case AsyncCellularCommand::SetImsRoaming:
    case AsyncCellularCommand::ResetExecutorConfig:
    case AsyncCellularCommand::ModemLogging:
    case AsyncCellularCommand::EnableModemFilters:
    case AsyncCellularCommand::DisableModemFilters:
    case AsyncCellularCommand::StartModemLogs:
    case AsyncCellularCommand::StopModemLogs:
    case AsyncCellularCommand::DrainModemLogs:
    {
        ICanInternal *can = nullptr;

        if (canId == nullptr)
        {
            return hr;
        }
        for (auto& other : m_vCans)
        {
            GUID id;

            hr = other->GetId(&id);
            if (SUCCEEDED(hr) && (id == *canId))
            {
                can = other;
                break;
            }
        }
        if (can == nullptr)
        {
            return hr;
        }

        switch (type)
        {
        case AsyncCellularCommand::GetVoiceDomain:
            return can->GetRawRegistrationStatus(response);

        case AsyncCellularCommand::GetImsCapabilities:
            return can->GetDMProfileConfigInfo(response, RILDMCONFIG_IMS_NW_ENABLED_FLAGS, 0);

        case AsyncCellularCommand::GetUiccCardInfo:
        {
            ULONG cardInfoSize = 0;
            std::unique_ptr<RILUICCCARDINFO, void(__cdecl *)(void *)> cardInfo(nullptr, WwanMemFree);
            ULONG slotIndex = 0;

            hr = GetUiccSlotIndexForCan(canId, &slotIndex);
            if (SUCCEEDED(hr))
            {
                hr = GetCardInfoFromSlotIndex(slotIndex, cardInfo, cardInfoSize);
                if (FAILED(hr))
                {
                    response->GetCommand()->Failed(hr);
                }
                else
                {
                    response->GetCommand()->Succeeded(cardInfo.get(), cardInfoSize);
                }
                response->SetCompleted();
            }
            return hr;
        }

        case AsyncCellularCommand::GetPositionInfo:
            return can->GetPositionInfo(response, 0);

        case AsyncCellularCommand::SetImsRoaming:
            if (command->GetInputSize() != 0)
            {
                RILDMCONFIGINFOVALUE value = {};

                value.cbSize = sizeof(value);
                value.dwType = RIL_DMCV_TYPE_BOOLEAN;
                value.fValue = *(BOOL *)command->GetInput();
                hr = can->SetDMProfileConfigInfo(response, RILDMCONFIG_IMS_ROAMING_ENABLED, &value, 0);
            }
            return hr;

        case AsyncCellularCommand::ResetExecutorConfig:
        {
            RILEXECUTORCONFIG config = {};

            config.cbSize = sizeof(config);
            config.dwFlags = 1;
            return can->SetExecutorConfig(response, &config, 0);
        }

        case AsyncCellularCommand::EnableModemFilters:
        {
            ULONG filters = *(ULONG *)command->GetInput();
            ATL::CComQIPtr<IModemLogging> logging(m_spModem);

            if (logging != nullptr)
            {
                logging->EnableModemFilters(response, filters, 0);
            }
            return hr;
        }

        case AsyncCellularCommand::DisableModemFilters:
        {
            ULONG filters = *(ULONG *)command->GetInput();
            ATL::CComQIPtr<IModemLogging> logging(m_spModem);

            if (logging != nullptr)
            {
                logging->DisableModemFilters(response, filters, 0);
            }
            return hr;
        }

        case AsyncCellularCommand::StartModemLogs:
        {
            ATL::CComQIPtr<IModemLogging> logging(m_spModem);

            if (logging != nullptr)
            {
                logging->StartModemLogs(response, 0);
            }
            return hr;
        }

        case AsyncCellularCommand::StopModemLogs:
        {
            ATL::CComQIPtr<IModemLogging> logging(m_spModem);

            if (logging != nullptr)
            {
                logging->StopModemLogs(response, 0);
            }
            return hr;
        }

        case AsyncCellularCommand::DrainModemLogs:
        {
            ATL::CComQIPtr<IModemLogging> logging(m_spModem);

            if (logging != nullptr)
            {
                logging->DrainModemLogs(response, 0);
            }
            return hr;
        }

        default:
            return hr;
        }
    }

    //
    // Requests to an application of a card.
    //
    case AsyncCellularCommand::GetUiccRecordStatus:
    case AsyncCellularCommand::ReadUiccFile:
    {
        ULONG slotIndex = 0;
        auto input = GetInputAs<AsyncCellularCommand::UICCFILEPATH_INPUT>(command);

        if (input == nullptr)
        {
            return hr;
        }

        //
        // Without an ICCID it is the card of the executor.
        //
        if (input->iccIdLength == 0)
        {
            if (canId != nullptr)
            {
                hr = GetUiccSlotIndexForCan(canId, &slotIndex);
            }
            if (FAILED(hr))
            {
                return hr;
            }
        }

        hr = HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        for (auto& entry : m_hashUICCs)
        {
            if (input->iccIdLength != 0)
            {
                BYTE iccId[10];
                ULONG iccIdLength = sizeof(iccId);

                if (FAILED(entry.second->GetIccId(iccId, &iccIdLength)) || (iccIdLength != input->iccIdLength) ||
                    (memcmp(iccId, input->iccId, iccIdLength) != 0))
                {
                    continue;
                }
            }
            else
            {
                ULONG uiccSlotIndex = (ULONG)-1;

                entry.second->m_uicc->GetSlotIndex(&uiccSlotIndex);
                if (uiccSlotIndex != slotIndex)
                {
                    continue;
                }
            }

            std::vector<CComPtr<IUICCApp>> apps;

            entry.second->GetUiccApps(apps);
            for (ULONG i = 0; i < apps.size(); i++)
            {
                ULONG appHandle;

                if (SUCCEEDED(apps[i]->GetUiccAppHandle(&appHandle)) && (appHandle == input->appType))
                {
                    if (type == AsyncCellularCommand::ReadUiccFile)
                    {
                        hr = apps[i]->ReadRecordOnFilePath(
                            response, (PCWSTR)input->filePath, input->filePathLength, input->sizeOrRecord, 0);
                    }
                    else
                    {
                        hr = apps[i]->GetRecordStatusOnFilePath(
                            response, (PCWSTR)input->filePath, input->filePathLength, 0);
                    }
                    break;
                }
            }
            break;
        }
        return hr;
    }

    case AsyncCellularCommand::ReadUiccFileOfLine:
    case AsyncCellularCommand::UnlockPin:
    case AsyncCellularCommand::EnablePin:
    case AsyncCellularCommand::DisablePin:
    case AsyncCellularCommand::ChangePin:
    case AsyncCellularCommand::GetPinLockState:
        return TryProcessUiccLineCellularCommand(canId, response);

    default:
        return hr;
    }
}

//
// Requests to a line of a card.
//
HRESULT CCellularModemContainer::TryProcessUiccLineCellularCommand(GUID *canId, AsyncCellularCommandResponse *response)
{
    HRESULT hr = S_OK;
    std::unique_ptr<AsyncCellularCommandResponse, ReleaseResponse> spResponse(response);
    response->AddRef();
    AsyncCellularCommand *command = response->GetCommand();
    AsyncCellularCommand::ASYNCCELLULARCMDTYPE type = command->GetType();

    switch (type)
    {
    case AsyncCellularCommand::ReadUiccFileOfLine:
    {
        ULONG slotIndex = 0;
        auto input = GetInputAs<AsyncCellularCommand::UICCFILE_OF_LINE_INPUT>(command);

        if (input == nullptr)
        {
            return E_INVALIDARG;
        }

        if (input->file.iccIdLength == 0)
        {
            hr = (canId == nullptr) ? E_INVALIDARG : GetUiccSlotIndexForCan(canId, &slotIndex);
            if (FAILED(hr))
            {
                return hr;
            }
        }

        hr = HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        for (auto& entry : m_hashUICCs)
        {
            if (input->file.iccIdLength != 0)
            {
                BYTE iccId[10];
                ULONG iccIdLength = sizeof(iccId);

                if (FAILED(entry.second->GetIccId(iccId, &iccIdLength)) || (iccIdLength != input->file.iccIdLength) ||
                    (memcmp(iccId, input->file.iccId, iccIdLength) != 0))
                {
                    continue;
                }
            }
            else
            {
                ULONG uiccSlotIndex = (ULONG)-1;

                entry.second->m_uicc->GetSlotIndex(&uiccSlotIndex);
                if (uiccSlotIndex != slotIndex)
                {
                    continue;
                }
            }

            std::vector<CComPtr<IUICCApp>> apps;

            entry.second->GetUiccApps(apps);
            for (ULONG i = 0; i < apps.size(); i++)
            {
                BYTE id[sizeof(input->lineId)];
                ULONG idLength = sizeof(id);

                if (SUCCEEDED(apps[i]->GetId(id, &idLength)) && (memcmp(id, input->lineId, idLength) == 0))
                {
                    hr = apps[i]->ReadRecordOnFilePath(
                        response,
                        (PCWSTR)input->file.filePath,
                        input->file.filePathLength,
                        input->file.sizeOrRecord,
                        0);
                    break;
                }
            }
            break;
        }
        return hr;
    }

    case AsyncCellularCommand::UnlockPin:
    case AsyncCellularCommand::EnablePin:
    case AsyncCellularCommand::DisablePin:
    case AsyncCellularCommand::ChangePin:
    case AsyncCellularCommand::GetPinLockState:
    {
        auto input = GetInputAs<AsyncCellularCommand::UICC_PIN_INPUT>(command);
        CComPtr<ILine> requestedLine = GetLine(input->lineId);
        CComPtr<ILine> line;
        ULONG slotIndex = 0;

        if (requestedLine == nullptr)
        {
            return E_INVALIDARG;
        }
        hr = requestedLine->GetSlotIndex(&slotIndex);
        if (FAILED(hr))
        {
            return hr;
        }

        //
        // The PIN is that of the first line of the card.
        //
        for (auto& entry : m_hashUICCs)
        {
            ULONG uiccSlotIndex = (ULONG)-1;

            entry.second->m_uicc->GetSlotIndex(&uiccSlotIndex);
            if (uiccSlotIndex == slotIndex)
            {
                std::vector<CComPtr<ILine>> lines = entry.second->GetLines();

                for (const CComPtr<ILine>& other : lines)
                {
                    ULONG lineSlotIndex = 0;

                    other->GetSlotIndex(&lineSlotIndex);
                    if (lineSlotIndex == slotIndex)
                    {
                        line = other;
                        break;
                    }
                }
                break;
            }
        }
        if (line == nullptr)
        {
            return HRESULT_FROM_WIN32(ERROR_NO_DATA);
        }

        switch (type)
        {
        case AsyncCellularCommand::UnlockPin:
            if (input->unblock)
            {
                hr = line->UnblockPin(response, input->keyRef, input->pin.c_str(), input->newPin.c_str(), 0);
            }
            else
            {
                hr = line->UnlockPin(response, input->keyRef, input->pin.c_str(), 0);
            }
            break;

        case AsyncCellularCommand::EnablePin:
        case AsyncCellularCommand::DisablePin:
            hr = line->SetEnablePin(
                response, input->keyRef, input->pin.c_str(), type == AsyncCellularCommand::EnablePin, 0);
            break;

        case AsyncCellularCommand::ChangePin:
            hr = line->ChangePin(response, input->keyRef, input->pin.c_str(), input->newPin.c_str(), 0);
            break;

        case AsyncCellularCommand::GetPinLockState:
            hr = line->GetPinLockState(response, input->keyRef, 0);
            break;
        }
        return FAILED(hr) ? hr : S_OK;
    }

    default:
        return hr;
    }
}
