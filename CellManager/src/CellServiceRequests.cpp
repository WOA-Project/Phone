/*++

Module Name:

    CellServiceRequests.cpp

Abstract:

    The requests of RPC and of the WWAN interface. Each has two halves: the
    public method packs the arguments, queues them and waits; the Dispatch_
    method runs in turn with all other work and finds the modem.

--*/

#include "pch.h"
#include "CellManagerUi.h"
#include "CellService.h"
#include "CellularModemContainer.h"
#include "Settings.h"

#define CELLSERVICE_FILE "onecoreuap\\net\\wwan\\service\\cellmanager\\lib\\cellservice.cpp"

namespace
{
//
// The executor with the given ID. The caller holds the CAN until it is done.
//
CComPtr<ICanContainer> FindCan(
    const std::vector<CComPtr<ICanContainer>>& canContainers, const GUID& canId, CComPtr<ICan>& can)
{
    for (const CComPtr<ICanContainer>& canContainer : canContainers)
    {
        CComPtr<ICan> candidate;
        GUID id;

        canContainer->GetCan(&candidate);
        candidate->GetId(&id);
        if (id == canId)
        {
            can = candidate;
            return canContainer;
        }
    }
    return nullptr;
}
}

//
// Queues a request and waits for it as long as it takes. The messages of the
// original come from fixed distances behind the line of the first.
//
HRESULT CellService::RunRequest(EventId eventId, ArgStruct *args, HANDLE doneEvent, const HRESULT& result, ULONG line)
{
    if (doneEvent == nullptr)
    {
        __FatalError(CELLSERVICE_FILE, line, "CreateEvent", GetLastError());
    }

    EnqueueEvent(eventId, args);

    if (WaitForSingleObject(doneEvent, INFINITE) != WAIT_OBJECT_0)
    {
        __FatalError(CELLSERVICE_FILE, line + 7, "WaitForSingleObject", GetLastError());
    }
    if (!CloseHandle(doneEvent))
    {
        __FatalError(CELLSERVICE_FILE, line + 12, "CloseHandle", GetLastError());
    }
    return result;
}

//
// The result has to be stored before this: when the event is set, the variables
// of the waiting thread are gone.
//
void CellService::FinishRequest(ArgStruct *args, HANDLE doneEvent, const char *function, ULONG line)
{
    delete args;
    if (!SetEvent(doneEvent))
    {
        __FatalError(CELLSERVICE_FILE, line, function, GetLastError());
    }
}

HRESULT CellService::NonBlockingSetPowerStateForAllModems(MODEMPOWERSTATE powerState, PowerStateChangeReason reason)
{
    ArgStruct *args = new (std::nothrow) ArgStruct();

    args->push_back(nullptr);
    args->push_back(nullptr);
    args->push_back((void *)(LONG_PTR)powerState);
    args->push_back((void *)(LONG_PTR)reason);
    EnqueueEvent(EventSetPowerStateForAllModems, args);
    return S_OK;
}

HRESULT CellService::SetPowerStateForAllModems(MODEMPOWERSTATE powerState, PowerStateChangeReason reason)
{
    ArgStruct *args = new (std::nothrow) ArgStruct();
    HANDLE doneEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HRESULT result = S_OK;

    args->push_back(doneEvent);
    args->push_back(&result);
    args->push_back((void *)(LONG_PTR)powerState);
    args->push_back((void *)(LONG_PTR)reason);
    return RunRequest(EventSetPowerStateForAllModems, args, doneEvent, result, 827);
}

void CellService::Dispatch_SetPowerStateForAllModems(ArgStruct *args)
{
    HANDLE doneEvent = (*args)[0];
    HRESULT *result = static_cast<HRESULT *>((*args)[1]);
    MODEMPOWERSTATE powerState = (MODEMPOWERSTATE)(LONG_PTR)(*args)[2];
    PowerStateChangeReason reason = (PowerStateChangeReason)(LONG_PTR)(*args)[3];
    HRESULT hr = S_OK;
    ULONG changedModems = 0;

    for (CCellularModemContainer *container : m_modems)
    {
        HRESULT modemResult =
            container->Dispatch_SetPowerState(powerState, reason, true, SlotAffinityForInternetData_Automatic);
        if (FAILED(modemResult))
        {
            hr = modemResult;
        }
        else
        {
            ++changedModems;
        }
    }

    if (powerState == MODEM_POWER_SHUTING_DOWN)
    {
        //
        // The modems report later, see OnModemPoweredOff.
        //
        m_modemsToPowerOff = changedModems;
        if (changedModems == 0)
        {
            SetEvent(m_readyToStopEvent);
        }
    }

    delete args;
    if (result != nullptr)
    {
        *result = hr;
    }
    if (doneEvent != nullptr)
    {
        if (!SetEvent(doneEvent))
        {
            __FatalError(CELLSERVICE_FILE, 891, "SetPowerStateForAllModems::waiter", GetLastError());
        }
    }
}

HRESULT CellService::SetPowerState(GUID modemId, MODEMPOWERSTATE powerState, PowerStateChangeReason reason)
{
    ArgStruct *args = new (std::nothrow) ArgStruct();
    HANDLE doneEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HRESULT result = S_OK;

    args->push_back(doneEvent);
    args->push_back(&result);
    args->push_back(&modemId);
    args->push_back(&powerState);
    args->push_back(&reason);
    return RunRequest(EventSetPowerState, args, doneEvent, result, 923);
}

void CellService::Dispatch_SetPowerState(ArgStruct *args)
{
    HANDLE doneEvent = (*args)[0];
    HRESULT *result = static_cast<HRESULT *>((*args)[1]);
    const GUID *modemId = static_cast<const GUID *>((*args)[2]);
    MODEMPOWERSTATE powerState = *static_cast<const MODEMPOWERSTATE *>((*args)[3]);
    PowerStateChangeReason reason = *static_cast<const PowerStateChangeReason *>((*args)[4]);

    //
    // Shutdown is only for all modems together.
    //
    CELL_ASSERT(powerState != MODEM_POWER_SHUTING_DOWN);

    HRESULT hr;
    CCellularModemContainer *container = FindModem(*modemId);
    if (container != nullptr)
    {
        hr = container->Dispatch_SetPowerState(powerState, reason, true, SlotAffinityForInternetData_Automatic);
    }
    else
    {
        EventWriteCellService_CannotFindModem(963, modemId);
        hr = E_INVALIDARG;
    }

    *result = hr;
    FinishRequest(args, doneEvent, "SetPowerState::waiter", 970);
}

HRESULT CellService::ScanForAvailableOperators(GUID modemId, GUID canId, RILSYSTEMTYPE systemTypes)
{
    ArgStruct *args = new (std::nothrow) ArgStruct();
    HANDLE doneEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HRESULT result = S_OK;

    args->push_back(doneEvent);
    args->push_back(&result);
    args->push_back(&modemId);
    args->push_back(&canId);
    args->push_back(&systemTypes);
    return RunRequest(EventScanForAvailableOperators, args, doneEvent, result, 991);
}

void CellService::Dispatch_ScanForAvailableOperators(ArgStruct *args)
{
    HANDLE doneEvent = (*args)[0];
    HRESULT *result = static_cast<HRESULT *>((*args)[1]);
    const GUID *modemId = static_cast<const GUID *>((*args)[2]);
    const GUID *canId = static_cast<const GUID *>((*args)[3]);
    RILSYSTEMTYPE systemTypes = *static_cast<const RILSYSTEMTYPE *>((*args)[4]);

    HRESULT hr = E_INVALIDARG;
    CCellularModemContainer *container = FindModem(*modemId);
    if (container != nullptr)
    {
        CComPtr<ICan> can;
        CComPtr<ICanContainer> canContainer = FindCan(container->m_vCanContainers, *canId, can);
        if (canContainer != nullptr)
        {
            hr = canContainer->ScanForAvailableOperators(systemTypes);
        }
    }
    else
    {
        EventWriteCellService_CannotFindModem(1030, modemId);
    }

    *result = hr;
    FinishRequest(args, doneEvent, "ScanForAvailableOperators::waiter", 1037);
}

HRESULT CellService::SaveRegistrationPreferences(
    GUID modemId,
    GUID canId,
    const RILSYSTEMSELECTIONPREFS_V2 *preferences,
    RILSETSYSTEMSELECTIONPREFSFLAG flags)
{
    ArgStruct *args = new (std::nothrow) ArgStruct();
    HANDLE doneEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HRESULT result = S_OK;

    args->push_back(doneEvent);
    args->push_back(&result);
    args->push_back(&modemId);
    args->push_back(&canId);
    args->push_back(const_cast<RILSYSTEMSELECTIONPREFS_V2 *>(preferences));
    args->push_back(&flags);
    return RunRequest(EventSaveRegistrationPreferences, args, doneEvent, result, 1059);
}

void CellService::Dispatch_SaveRegistrationPreferences(ArgStruct *args)
{
    HANDLE doneEvent = (*args)[0];
    HRESULT *result = static_cast<HRESULT *>((*args)[1]);
    const GUID *modemId = static_cast<const GUID *>((*args)[2]);
    const GUID *canId = static_cast<const GUID *>((*args)[3]);
    const RILSYSTEMSELECTIONPREFS_V2 *preferences = static_cast<const RILSYSTEMSELECTIONPREFS_V2 *>((*args)[4]);
    RILSETSYSTEMSELECTIONPREFSFLAG flags = *static_cast<const RILSETSYSTEMSELECTIONPREFSFLAG *>((*args)[5]);

    HRESULT hr = E_INVALIDARG;
    CCellularModemContainer *container = FindModem(*modemId);
    if (container != nullptr)
    {
        CComPtr<ICan> can;
        CComPtr<ICanContainer> canContainer = FindCan(container->m_vCanContainers, *canId, can);
        if (canContainer != nullptr)
        {
            hr = canContainer->SaveRegistrationPreferences(preferences, flags, false, true);
        }
    }
    else
    {
        EventWriteCellService_CannotFindModem(1134, modemId);
    }

    *result = hr;
    FinishRequest(args, doneEvent, "SaveRegistrationPreferences::waiter", 1141);
}

HRESULT CellService::SavePSMediaPreferences(
    GUID modemId,
    GUID canId,
    const CELLULAR_PS_MEDIA_CONFIGURATION *configurations,
    ULONG configurationCount,
    CellularPSMediaConfigurationSetter setter)
{
    ArgStruct *args = new (std::nothrow) ArgStruct();
    HANDLE doneEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HRESULT result = S_OK;

    args->push_back(doneEvent);
    args->push_back(&result);
    args->push_back(&modemId);
    args->push_back(&canId);
    args->push_back(const_cast<CELLULAR_PS_MEDIA_CONFIGURATION *>(configurations));
    args->push_back(&configurationCount);
    args->push_back(&setter);
    return RunRequest(EventSavePSMediaPreferences, args, doneEvent, result, 1097);
}

void CellService::Dispatch_SavePSMediaPreferences(ArgStruct *args)
{
    HANDLE doneEvent = (*args)[0];
    HRESULT *result = static_cast<HRESULT *>((*args)[1]);
    const GUID *modemId = static_cast<const GUID *>((*args)[2]);
    const GUID *canId = static_cast<const GUID *>((*args)[3]);
    const CELLULAR_PS_MEDIA_CONFIGURATION *configurations =
        static_cast<const CELLULAR_PS_MEDIA_CONFIGURATION *>((*args)[4]);
    ULONG configurationCount = *static_cast<const ULONG *>((*args)[5]);
    CellularPSMediaConfigurationSetter setter = *static_cast<const CellularPSMediaConfigurationSetter *>((*args)[6]);

    HRESULT hr = E_INVALIDARG;
    CCellularModemContainer *container = FindModem(*modemId);
    if (container != nullptr)
    {
        CComPtr<ICan> can;
        CComPtr<ICanContainer> canContainer = FindCan(container->m_vCanContainers, *canId, can);
        if (canContainer != nullptr)
        {
            hr = canContainer->SavePSMediaPreferences(configurations, configurationCount, setter);
        }
    }
    else
    {
        EventWriteCellService_CannotFindModem(1165, modemId);
    }

    *result = hr;
    FinishRequest(args, doneEvent, "SetPSMediaPreferences::waiter", 1172);
}

HRESULT CellService::Get2GSupportSettings(
    GUID modemId, GUID canId, BOOL *disable2GByDefault, BOOL *hideHighestSpeed4G3GOnly)
{
    ArgStruct *args = new (std::nothrow) ArgStruct();
    HANDLE doneEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HRESULT result = S_OK;

    args->push_back(doneEvent);
    args->push_back(&result);
    args->push_back(&modemId);
    args->push_back(&canId);
    args->push_back(disable2GByDefault);
    args->push_back(hideHighestSpeed4G3GOnly);
    return RunRequest(EventGet2GSupportSettings, args, doneEvent, result, 1194);
}

void CellService::Dispatch_Get2GSupportSettings(ArgStruct *args)
{
    HANDLE doneEvent = (*args)[0];
    HRESULT *result = static_cast<HRESULT *>((*args)[1]);
    const GUID *modemId = static_cast<const GUID *>((*args)[2]);
    const GUID *canId = static_cast<const GUID *>((*args)[3]);
    BOOL *disable2GByDefault = static_cast<BOOL *>((*args)[4]);
    BOOL *hideHighestSpeed4G3GOnly = static_cast<BOOL *>((*args)[5]);

    HRESULT hr;
    CCellularModemContainer *container = FindModem(*modemId);
    if (container != nullptr)
    {
        hr = S_OK;
        for (const CComPtr<ICanContainer>& canContainer : container->m_vCanContainers)
        {
            CComPtr<ICan> can;
            GUID id;
            ULONG executorIndex;

            canContainer->GetCan(&can);
            can->GetId(&id);
            can->GetExecutorIndex(&executorIndex);

            //
            // Only the first executor has these settings. They depend on the
            // IMSI, which tells the operator.
            //
            if ((id == *canId) && (executorIndex == 0))
            {
                const WNF_CELL_IMSI_TYPE& imsis = container->m_canWnfStates[0].m_imsi->m_Data;
                PCWSTR imsi = (imsis.cImsi != 0) ? imsis.wszImsi[0] : nullptr;
                if ((imsi == nullptr) || (imsi[0] == L'\0'))
                {
                    hr = E_INVALIDARG;
                    break;
                }

                ULONG value = 0;
                CellManager::CSettings::_GetRegistryCellUxMVSettingDWORD(imsi, L"Disable2GByDefault", &value);
                *disable2GByDefault = (value != 0);

                value = 0;
                CellManager::CSettings::_GetRegistryCellUxMVSettingDWORD(imsi, L"HideHighestSpeed4G3GOnly", &value);
                *hideHighestSpeed4G3GOnly = (value != 0);
            }
        }
    }
    else
    {
        EventWriteCellService_CannotFindModem(1263, modemId);
        hr = E_INVALIDARG;
    }

    *result = hr;
    FinishRequest(args, doneEvent, "Get2GSupportSettings::waiter", 1270);
}

HRESULT CellService::Inform2GSettingsChanges(GUID modemId, GUID canId)
{
    ArgStruct *args = new (std::nothrow) ArgStruct();
    HANDLE doneEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HRESULT result = S_OK;

    args->push_back(doneEvent);
    args->push_back(&result);
    args->push_back(&modemId);
    args->push_back(&canId);
    return RunRequest(EventInform2GSettingsChanges, args, doneEvent, result, 1226);
}

void CellService::Dispatch_Inform2GSettingsChanges(ArgStruct *args)
{
    HANDLE doneEvent = (*args)[0];
    HRESULT *result = static_cast<HRESULT *>((*args)[1]);
    const GUID *modemId = static_cast<const GUID *>((*args)[2]);
    const GUID *canId = static_cast<const GUID *>((*args)[3]);

    HRESULT hr = E_INVALIDARG;
    CCellularModemContainer *container = FindModem(*modemId);
    if (container != nullptr)
    {
        for (const CComPtr<ICanContainer>& candidate : container->m_vCanContainers)
        {
            CComPtr<ICan> can;
            GUID id;
            ULONG executorIndex;

            candidate->GetCan(&can);
            can->GetId(&id);
            can->GetExecutorIndex(&executorIndex);
            if ((id == *canId) && (executorIndex == 0))
            {
                CComPtr<ICanContainer> canContainer(candidate);
                hr = canContainer->Inform2GSettingsChanges();
                break;
            }
        }
    }
    else
    {
        EventWriteCellService_CannotFindModem(1291, modemId);
    }

    *result = hr;
    FinishRequest(args, doneEvent, "Inform2GSettingsChanges::waiter", 1298);
}

HRESULT CellService::SetCanPowerState(GUID modemId, GUID canId, BOOL powerOn, PowerStateChangeReason reason)
{
    ArgStruct *args = new (std::nothrow) ArgStruct();
    HANDLE doneEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HRESULT result = S_OK;

    args->push_back(doneEvent);
    args->push_back(&result);
    args->push_back(&modemId);
    args->push_back(&canId);
    args->push_back(&powerOn);
    args->push_back(&reason);
    return RunRequest(EventSetCanPowerState, args, doneEvent, result, 1320);
}

void CellService::Dispatch_SetCanPowerState(ArgStruct *args)
{
    HANDLE doneEvent = (*args)[0];
    HRESULT *result = static_cast<HRESULT *>((*args)[1]);
    const GUID *modemId = static_cast<const GUID *>((*args)[2]);
    const GUID *canId = static_cast<const GUID *>((*args)[3]);
    const BOOL *powerOn = static_cast<const BOOL *>((*args)[4]);
    const PowerStateChangeReason *reason = static_cast<const PowerStateChangeReason *>((*args)[5]);

    HRESULT hr;
    CCellularModemContainer *container = FindModem(*modemId);
    if (container != nullptr)
    {
        hr = container->Dispatch_SetCanPowerState(*canId, *powerOn, *reason);
    }
    else
    {
        EventWriteCellService_CannotFindModem(1357, modemId);
        hr = E_INVALIDARG;
    }

    *result = hr;
    FinishRequest(args, doneEvent, "Dispatch_SetCanPowerState::waiter", 1364);
}

HRESULT CellService::SetLocationUpdateFilterOverride(GUID modemId, BOOL filterOverride)
{
    ArgStruct *args = new (std::nothrow) ArgStruct();
    HANDLE doneEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HRESULT result = S_OK;

    args->push_back(doneEvent);
    args->push_back(&result);
    args->push_back(&modemId);
    args->push_back((void *)(LONG_PTR)filterOverride);
    return RunRequest(EventSetLocationUpdateFilterOverride, args, doneEvent, result, 1383);
}

HRESULT CellService::SaveUiccPin(
    GUID modemId, const BYTE *iccId, ULONG iccIdSize, RILUICCKEYREF keyRef, PCSTR pin)
{
    ArgStruct *args = new (std::nothrow) ArgStruct();
    HANDLE doneEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HRESULT result = S_OK;

    args->push_back(doneEvent);
    args->push_back(&result);
    args->push_back(&modemId);
    args->push_back(const_cast<BYTE *>(iccId));
    args->push_back(&iccIdSize);
    args->push_back(&keyRef);
    args->push_back(const_cast<PSTR>(pin));
    return RunRequest(EventSaveUiccPin, args, doneEvent, result, 1737);
}

void CellService::Dispatch_OnSaveUiccPin(ArgStruct *args)
{
    HANDLE doneEvent = (*args)[0];
    HRESULT *result = static_cast<HRESULT *>((*args)[1]);
    const GUID *modemId = static_cast<const GUID *>((*args)[2]);
    BYTE *iccId = static_cast<BYTE *>((*args)[3]);
    ULONG iccIdSize = *static_cast<const ULONG *>((*args)[4]);
    RILUICCKEYREF keyRef = *static_cast<const RILUICCKEYREF *>((*args)[5]);
    PSTR pin = static_cast<PSTR>((*args)[6]);

    HRESULT hr;
    CCellularModemContainer *container = FindModem(*modemId);
    if (container != nullptr)
    {
        hr = container->Dispatch_SaveUiccPin(iccId, iccIdSize, keyRef, pin);
    }
    else
    {
        EventWriteCellService_CannotFindModem(1484, modemId);
        hr = E_INVALIDARG;
    }

    *result = hr;
    FinishRequest(args, doneEvent, "Dispatch_OnSaveUiccPin::waiter", 1491);
}

HRESULT CellService::UpdateIWLANPreferences(GUID modemId, GUID canId, RILPSMEDIAPREFERENCE preference)
{
    ArgStruct *args = new (std::nothrow) ArgStruct();
    HANDLE doneEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HRESULT result = S_OK;

    args->push_back(doneEvent);
    args->push_back(&result);
    args->push_back(&modemId);
    args->push_back(&canId);
    args->push_back(&preference);
    return RunRequest(EventUpdateIWLANPreferences, args, doneEvent, result, 1771);
}

void CellService::Dispatch_UpdateIWLANPreferences(ArgStruct *args)
{
    HANDLE doneEvent = (*args)[0];
    HRESULT *result = static_cast<HRESULT *>((*args)[1]);
    const GUID *modemId = static_cast<const GUID *>((*args)[2]);
    const GUID *canId = static_cast<const GUID *>((*args)[3]);
    RILPSMEDIAPREFERENCE preference = *static_cast<const RILPSMEDIAPREFERENCE *>((*args)[4]);

    HRESULT hr;
    CCellularModemContainer *container = FindModem(*modemId);
    if (container != nullptr)
    {
        hr = container->UpdateIWLANPreferences(*canId, preference);
    }
    else
    {
        EventWriteCellService_CannotFindModem(1514, modemId);
        hr = E_INVALIDARG;
    }

    *result = hr;
    FinishRequest(args, doneEvent, "Dispatch_UpdateIWLANPreferences::waiter", 1521);
}

HRESULT CellService::SetDataAffinityforSlot(GUID modemId, ULONG slotIndex)
{
    ArgStruct *args = new (std::nothrow) ArgStruct();
    HANDLE doneEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HRESULT result = S_OK;

    args->push_back(doneEvent);
    args->push_back(&result);
    args->push_back(&modemId);
    args->push_back((void *)(ULONG_PTR)slotIndex);
    return RunRequest(EventSetDataAffinityForSlot, args, doneEvent, result, 1538);
}

void CellService::Dispatch_SetDataAffinityforSlot(ArgStruct *args)
{
    HANDLE doneEvent = (*args)[0];
    HRESULT *result = static_cast<HRESULT *>((*args)[1]);
    const GUID *modemId = static_cast<const GUID *>((*args)[2]);
    ULONG slotIndex = (ULONG)(ULONG_PTR)(*args)[3];

    HRESULT hr;
    CCellularModemContainer *container = FindModem(*modemId);
    if (container != nullptr)
    {
        hr = container->Dispatch_SetDataAffinityforSlot(slotIndex);
    }
    else
    {
        EventWriteCellService_CannotFindModem(1573, modemId);
        hr = E_INVALIDARG;
    }

    *result = hr;
    FinishRequest(args, doneEvent, "Dispatch_SetDataAffinityforSlot::waiter", 1580);
}

HRESULT CellService::SetFriendlyName(GUID modemId, const BYTE *iccId, ULONG iccIdSize, PCWSTR friendlyName)
{
    ArgStruct *args = new (std::nothrow) ArgStruct();
    HANDLE doneEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HRESULT result = S_OK;

    args->push_back(doneEvent);
    args->push_back(&result);
    args->push_back(&modemId);
    args->push_back(const_cast<BYTE *>(iccId));
    args->push_back(&iccIdSize);
    args->push_back(const_cast<PWSTR>(friendlyName));
    return RunRequest(EventSetFriendlyName, args, doneEvent, result, 1602);
}

void CellService::Dispatch_SetFriendlyName(ArgStruct *args)
{
    HANDLE doneEvent = (*args)[0];
    HRESULT *result = static_cast<HRESULT *>((*args)[1]);
    const GUID *modemId = static_cast<const GUID *>((*args)[2]);
    const BYTE *iccId = static_cast<const BYTE *>((*args)[3]);
    ULONG iccIdSize = *static_cast<const ULONG *>((*args)[4]);
    PCWSTR friendlyName = static_cast<PCWSTR>((*args)[5]);

    HRESULT hr;
    CCellularModemContainer *container = FindModem(*modemId);
    if (container != nullptr)
    {
        hr = container->Dispatch_SetFriendlyName(iccId, iccIdSize, friendlyName, TRUE);
    }
    else
    {
        EventWriteCellService_CannotFindModem(1640, modemId);
        hr = E_INVALIDARG;
    }

    *result = hr;
    FinishRequest(args, doneEvent, "Dispatch_SetFriendlyName::waiter", 1647);
}

HRESULT CellService::SwitchToNextCDMANetwork(GUID modemId, GUID canId, RILCDMAAVOIDANCEREQUESTYPE requestType)
{
    ArgStruct *args = new (std::nothrow) ArgStruct();
    HANDLE doneEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HRESULT result = S_OK;

    args->push_back(doneEvent);
    args->push_back(&result);
    args->push_back(&modemId);
    args->push_back(&canId);
    args->push_back(&requestType);
    return RunRequest(EventSwitchToNextCDMANetwork, args, doneEvent, result, 1667);
}

void CellService::Dispatch_SwitchToNextCDMANetwork(ArgStruct *args)
{
    HANDLE doneEvent = (*args)[0];
    HRESULT *result = static_cast<HRESULT *>((*args)[1]);
    const GUID *modemId = static_cast<const GUID *>((*args)[2]);
    const GUID *canId = static_cast<const GUID *>((*args)[3]);
    RILCDMAAVOIDANCEREQUESTYPE requestType = *static_cast<const RILCDMAAVOIDANCEREQUESTYPE *>((*args)[4]);

    HRESULT hr = E_INVALIDARG;
    CCellularModemContainer *container = FindModem(*modemId);
    if (container != nullptr)
    {
        CComPtr<ICan> can;
        CComPtr<ICanContainer> canContainer = FindCan(container->m_vCanContainers, *canId, can);
        if (canContainer != nullptr)
        {
            hr = canContainer->AvoidCDMASystem(requestType);
        }
    }
    else
    {
        EventWriteCellService_CannotFindModem(1706, modemId);
    }

    *result = hr;
    FinishRequest(args, doneEvent, "SwitchToNextCDMANetwork::waiter", 1713);
}

HRESULT CellService::GetMccFromSidNid(ULONG sid, ULONG nid, ULONG *mcc)
{
    ArgStruct *args = new (std::nothrow) ArgStruct();
    HANDLE doneEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HRESULT result = S_OK;

    args->push_back(doneEvent);
    args->push_back(&result);
    args->push_back((void *)(ULONG_PTR)sid);
    args->push_back((void *)(ULONG_PTR)nid);
    args->push_back(mcc);
    return RunRequest(EventGetMccFromSidNid, args, doneEvent, result, 1814);
}

void CellService::Dispatch_GetMccFromSidNid(ArgStruct *args)
{
    HANDLE doneEvent = (*args)[0];
    HRESULT *result = static_cast<HRESULT *>((*args)[1]);
    ULONG sid = (ULONG)(ULONG_PTR)(*args)[2];
    ULONG nid = (ULONG)(ULONG_PTR)(*args)[3];
    ULONG *mcc = static_cast<ULONG *>((*args)[4]);

    *result = E_FAIL;
    if (!m_modems.empty())
    {
        *result = m_modems[0]->EmbeddedDispatch_GetMccFromSidNid(sid, nid, mcc);
    }

    delete args;
    if (doneEvent != nullptr)
    {
        if (!SetEvent(doneEvent))
        {
            __FatalError(CELLSERVICE_FILE, 1851, "Dispatch_GetMccFromSidNid::waiter", GetLastError());
        }
    }
}

HRESULT CellService::OnArdActivated(GUID modemId, ULONG ardType, ULONG button)
{
    ArgStruct *args = new (std::nothrow) ArgStruct();
    HANDLE doneEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HRESULT result = S_OK;

    args->push_back(doneEvent);
    args->push_back(&result);
    args->push_back(&modemId);
    args->push_back((void *)(ULONG_PTR)ardType);
    args->push_back((void *)(ULONG_PTR)button);
    return RunRequest(EventArdActivated, args, doneEvent, result, 2318);
}

void CellService::Dispatch_OnArdActivated(ArgStruct *args)
{
    HANDLE doneEvent = (*args)[0];
    HRESULT *result = static_cast<HRESULT *>((*args)[1]);
    const GUID *modemId = static_cast<const GUID *>((*args)[2]);
    CellManagerArdType ardType = (CellManagerArdType)(ULONG_PTR)(*args)[3];
    CellManagerUiDismissInfo dismissInfo = {CELLMANAGER_UI_DISMISS_BUTTON, (DWORD)(ULONG_PTR)(*args)[4]};

    HRESULT hr;
    CCellularModemContainer *container = FindModem(*modemId);
    if (container != nullptr)
    {
        container->Dispatch_OnUiDismissed(ardType, 0, &dismissInfo);
        hr = S_OK;
    }
    else
    {
        EventWriteCellService_CannotFindModem(2360, modemId);
        hr = E_INVALIDARG;
    }

    *result = hr;
    FinishRequest(args, doneEvent, "Dispatch_OnArdActivated::waiter", 2367);
}

HRESULT CellService::EnqueueAsyncCellularCommand(
    const GUID& modemId, const GUID& canId, AsyncCellularCommand *command)
{
    std::unique_ptr<GUID> modemIdCopy(new (std::nothrow) GUID);
    std::unique_ptr<GUID> canIdCopy(new (std::nothrow) GUID);
    std::unique_ptr<ArgStruct> args(new (std::nothrow) ArgStruct());

    if ((args == nullptr) || (modemIdCopy == nullptr) || (canIdCopy == nullptr))
    {
        return E_OUTOFMEMORY;
    }

    *modemIdCopy = modemId;
    *canIdCopy = canId;
    args->resize(3);
    (*args)[0] = modemIdCopy.release();
    (*args)[1] = canIdCopy.release();
    (*args)[2] = command;

    //
    // Dispatch deletes the three objects.
    //
    EnqueueEvent(EventAsyncCellularCommand, args.release());
    return S_OK;
}
