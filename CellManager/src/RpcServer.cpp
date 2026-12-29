/*++

Module Name:

    RpcServer.cpp

Abstract:

    Registers the local RPC interface used by CellularAPI.dll and the
    settings providers. Requests go to CellService. Shutdown waits for
    calls already in progress before ServiceMain releases CellService.

--*/

#include "pch.h"
#include "CellManagerRpc.h"
#include "CellService.h"
#include "ServiceMain.h"

namespace
{
const unsigned int MaximumCalls = 1234;

//
// ServiceMain serializes startup and shutdown. Keep the bindings used to
// publish this interface. The set of bindings in the host can change
// before the service stops.
//
struct Registration
{
    bool listening;
    bool published;
    RPC_BINDING_VECTOR *bindings;
};

Registration g_rpc{};
}

//
// ServiceMain can release CellService once the interface has stopped
// accepting calls and all outstanding calls have returned.
//
bool RpcInterfaceActive() noexcept
{
    return g_rpc.listening;
}

//
// Register the local interface and publish its bindings. The interface
// starts listening at registration, even if publication later fails.
//
ULONG RpcInitializeItem()
{
    PSECURITY_DESCRIPTOR transportSecurity = nullptr;
    PSECURITY_DESCRIPTOR interfaceSecurity = nullptr;
    RPC_BINDING_VECTOR *bindings = nullptr;
    ULONG status;

    if (g_rpc.listening || g_rpc.bindings != nullptr)
    {
        return RPC_S_ALREADY_REGISTERED;
    }

    //
    // Both security descriptors must be available before registration.
    // On systems without the phone descriptor, use the OneCore descriptor.
    //
    if (!NT_SUCCESS(QueryTransientObjectSecurityDescriptor(
            TransientObjectAlpcPort, L"DefaultRpcAccess", &transportSecurity)))
    {
        status = ERROR_INVALID_SECURITY_DESCR;
        EventWriteCellRPCHandler_InvalidTransportSecurityDescriptor();
        goto Exit;
    }

    if (!NT_SUCCESS(QueryTransientObjectSecurityDescriptor(
            TransientObjectRpc, L"CellManager\\InterfacePhone", &interfaceSecurity)) &&
        !NT_SUCCESS(QueryTransientObjectSecurityDescriptor(
            TransientObjectRpc, L"CellManager\\InterfaceOnecore", &interfaceSecurity)))
    {
        status = ERROR_INVALID_SECURITY_DESCR;
        EventWriteCellRPCHandler_InvalidInterfaceSecurityDescriptor();
        goto Exit;
    }

    status = RpcServerUseProtseqW((RPC_WSTR)L"ncalrpc", 0, transportSecurity);

    if (status != RPC_S_OK)
    {
        EventWriteCellRPCHandler_RpcServerUseProtseq_Failed(status);
        goto Exit;
    }

    status = RpcServerRegisterIf3(
        CellManager_v1_0_s_ifspec,
        nullptr,
        nullptr,
        RPC_IF_AUTOLISTEN | RPC_IF_ALLOW_SECURE_ONLY | RPC_IF_ALLOW_LOCAL_ONLY,
        MaximumCalls,
        0,
        nullptr,
        interfaceSecurity);

    if (status != RPC_S_OK)
    {
        EventWriteCellRPCHandler_RpcServerRegisterIf3_Failed(status);
        goto Exit;
    }

    g_rpc.listening = true;

    status = RpcServerInqBindings(&bindings);

    if (status != RPC_S_OK)
    {
        EventWriteCellRPCHandler_RpcServerInqBindings_Failed(status);
        goto Exit;
    }

    g_rpc.bindings = bindings;

    status = RpcEpRegisterW(CellManager_v1_0_s_ifspec, bindings, nullptr, nullptr);

    if (status != RPC_S_OK)
    {
        EventWriteCellRPCHandler_RpcEpRegister_Failed(status);
        goto Exit;
    }

    g_rpc.published = true;

Exit:

    if (transportSecurity != nullptr)
    {
        FreeTransientObjectSecurityDescriptor(transportSecurity);
    }

    if (interfaceSecurity != nullptr)
    {
        FreeTransientObjectSecurityDescriptor(interfaceSecurity);
    }

    //
    // Return the startup error. RpcUninitializeItem logs any cleanup
    // failure and leaves the remaining work for ServiceMain to retry.
    //
    if (status != RPC_S_OK && g_rpc.listening)
    {
        RpcUninitializeItem();
    }

    return status;
}

//
// Stop the interface even if the endpoint mapper cannot remove its
// entry. Clear each part of the registration only after it succeeds.
//
HRESULT RpcUninitializeItem()
{
    ULONG endpointStatus = RPC_S_OK;

    if (g_rpc.published)
    {
        endpointStatus = RpcEpUnregister(
            CellManager_v1_0_s_ifspec,
            g_rpc.bindings,
            nullptr);

        if (endpointStatus != RPC_S_OK)
        {
            EventWriteCellRPCHandler_RpcEpUnregister_Failed(endpointStatus);
        }
        else
        {
            g_rpc.published = false;
        }
    }

    //
    // RPC_IF_AUTOLISTEN requires an explicit interface handle. CellManager
    // has no RPC context handles. Wait for calls to finish here while the
    // service and its DLL are still available.
    //
    if (g_rpc.listening)
    {
        const ULONG status = RpcServerUnregisterIf(
            CellManager_v1_0_s_ifspec,
            nullptr,
            TRUE);

        if (status != RPC_S_OK)
        {
            //
            // Keep the original event ID for interface removal failures.
            //
            EventWriteCellRPCHandler_RpcServerUnregisterIfEx_Failed(status);
            return HRESULT_FROM_WIN32(status);
        }

        g_rpc.listening = false;
    }

    //
    // A second attempt to remove the endpoint needs the same bindings.
    //
    if (endpointStatus != RPC_S_OK)
    {
        return HRESULT_FROM_WIN32(endpointStatus);
    }

    if (g_rpc.bindings != nullptr)
    {
        const ULONG status = RpcBindingVectorFree(&g_rpc.bindings);

        if (status != RPC_S_OK)
        {
            EventWriteCellRPCHandler_BindingVectorFree_Failed(status);
            return HRESULT_FROM_WIN32(status);
        }

        g_rpc.bindings = nullptr;
    }

    return S_OK;
}

long RpcSetPowerState(handle_t, GUID modemId, MODEMPOWERSTATE powerState, PowerStateChangeReason reason)
{
    EventWriteCellRPCHandler_RpcSetPowerState(&modemId, powerState, reason);
    return CellService::GetServiceInstance()->SetPowerState(modemId, powerState, reason);
}

long RpcScanForAvailableOperators(handle_t, GUID modemId, GUID canId, RILSYSTEMTYPE systemType)
{
    EventWriteCellRPCHandler_RpcScanForAvailableOperators(&modemId, &canId, systemType);
    return CellService::GetServiceInstance()->ScanForAvailableOperators(modemId, canId, systemType);
}

long RpcSaveRegistrationPreferences(
    handle_t,
    GUID modemId,
    GUID canId,
    RILSYSTEMSELECTIONPREFS_V2 *preferences,
    RILSETSYSTEMSELECTIONPREFSFLAG flags)
{
    //
    // The third number is the address of the preferences. The first two are
    // always zero.
    //
    EventWriteCellRPCHandler_RpcSaveRegistrationPreferences(
        &modemId, &canId, 0, 0, (ULONG)(ULONG_PTR)preferences, flags);
    return CellService::GetServiceInstance()->SaveRegistrationPreferences(modemId, canId, preferences, flags);
}

long RpcSavePSMediaPreferences(
    handle_t,
    GUID modemId,
    GUID canId,
    byte *configurations,
    unsigned long configurationsSize,
    CellularPSMediaConfigurationSetter setter)
{
    return CellService::GetServiceInstance()->SavePSMediaPreferences(
        modemId,
        canId,
        reinterpret_cast<const CELLULAR_PS_MEDIA_CONFIGURATION *>(configurations),
        configurationsSize / sizeof(CELLULAR_PS_MEDIA_CONFIGURATION),
        setter);
}

long RpcGet2GSupportSettings(handle_t, GUID modemId, GUID canId, BOOL *supported, BOOL *enabled)
{
    return CellService::GetServiceInstance()->Get2GSupportSettings(modemId, canId, supported, enabled);
}

long RpcInform2GSettingsChanges(handle_t, GUID modemId, GUID canId)
{
    return CellService::GetServiceInstance()->Inform2GSettingsChanges(modemId, canId);
}

long RpcSetCanPowerState(handle_t, GUID modemId, GUID canId, BOOL powerOn, PowerStateChangeReason reason)
{
    EventWriteCellRPCHandler_RpcSetCanPowerState(powerOn, reason);
    return CellService::GetServiceInstance()->SetCanPowerState(modemId, canId, powerOn, reason);
}

long RpcSetLocationUpdateFilterOverride(handle_t, GUID modemId, BOOL filterOverride)
{
    return CellService::GetServiceInstance()->SetLocationUpdateFilterOverride(modemId, filterOverride);
}

long RpcSetDataAffinityForSlot(handle_t, GUID modemId, unsigned long slotIndex)
{
    EventWriteCellRPCHandler_RpcSetDataAffinityForSlot(slotIndex);
    return CellService::GetServiceInstance()->SetDataAffinityforSlot(modemId, slotIndex);
}

long RpcSetFriendlyName(
    handle_t, GUID modemId, byte *iccId, unsigned long iccIdSize, const wchar_t *friendlyName)
{
    EventWriteCellRPCHandler_RpcSetFriendlyName(friendlyName);
    return CellService::GetServiceInstance()->SetFriendlyName(modemId, iccId, iccIdSize, friendlyName);
}

long RpcSwitchToNextCDMANetwork(
    handle_t, GUID modemId, GUID canId, RILCDMAAVOIDANCEREQUESTYPE requestType)
{
    EventWriteCellRPCHandler_RpcSwitchToNextCDMANetwork(&modemId, &canId, requestType);
    return CellService::GetServiceInstance()->SwitchToNextCDMANetwork(modemId, canId, requestType);
}

long RpcSavePin(
    handle_t, GUID modemId, byte *iccId, unsigned long iccIdSize, RILUICCKEYREF keyRef, const unsigned char *pin)
{
    return CellService::GetServiceInstance()->SaveUiccPin(
        modemId, iccId, iccIdSize, keyRef, reinterpret_cast<PCSTR>(pin));
}

long RpcUpdateIWLANPreferences(handle_t, GUID modemId, GUID canId, RILPSMEDIAPREFERENCE preference)
{
    return CellService::GetServiceInstance()->UpdateIWLANPreferences(modemId, canId, preference);
}

long RpcGetMccFromSidNid(handle_t, unsigned long sid, unsigned long nid, unsigned long *mcc)
{
    return CellService::GetServiceInstance()->GetMccFromSidNid(sid, nid, mcc);
}

long RpcArdActivated(handle_t, GUID modemId, unsigned long ardType, unsigned long slotIndex)
{
    return CellService::GetServiceInstance()->OnArdActivated(modemId, ardType, slotIndex);
}

extern "C"
{
void *__RPC_USER MIDL_user_allocate(size_t size)
{
    return HeapAlloc(GetProcessHeap(), 0, size);
}

void __RPC_USER MIDL_user_free(void *memory)
{
    HeapFree(GetProcessHeap(), 0, memory);
}
}
