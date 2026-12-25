/*++

Module Name:

    CellManagerServer.cpp

Abstract:

    The RPC interface behind the setters of CellularAPI.dll: network search, network selection, SIM
    names, Wi-Fi calling, the radio. Build 18912 took it out of WwanSvc, since then these calls
    fail. The work is done by CellManager.

Environment:

    User mode service

--*/

#include "CellManager.h"
#include "CellManagerServer.h"
#include "CellManagerRpc.h"
#include <iostream>
#include <sddl.h>

static_assert(sizeof(CELL_REGISTRATION_PREFERENCES) == sizeof(RILSYSTEMSELECTIONPREFS_V2),
              "size");

namespace
{
//
// SYSTEM, administrators, services, and whoever sits in front of the device
//
const WCHAR Access[] = L"D:(A;;GA;;;SY)(A;;GA;;;BA)(A;;GRGWGX;;;SU)(A;;GRGWGX;;;IU)";
const DWORD MaxCallSize = 0x10000;

CellManager *g_manager;
RPC_BINDING_VECTOR *g_bindings;
PSECURITY_DESCRIPTOR g_access;

/*++

Routine Description:

    CellularAPI gives every CAN an id of zeros, and the original took the first one that matches.

--*/

DWORD
ExecutorOf(const GUID &)
{
    return 0;
}
} // namespace

BOOL
StartCellManagerServer(CellManager *Manager)
{
    static WCHAR Protocol[] = L"ncalrpc";
    static WCHAR Annotation[] = L"CellManager";

    g_manager = Manager;

    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(Access, SDDL_REVISION_1, &g_access,
                                                              nullptr))
    {
        return FALSE;
    }

    RPC_STATUS status = RpcServerUseProtseqW(reinterpret_cast<RPC_WSTR>(Protocol),
                                             RPC_C_PROTSEQ_MAX_REQS_DEFAULT, g_access);

    if (status == RPC_S_OK)
    {
        status = RpcServerInqBindings(&g_bindings);
    }

    if (status == RPC_S_OK)
    {
        status = RpcServerRegisterIf3(CellManagerRpc_v1_0_s_ifspec, nullptr, nullptr,
                                      RPC_IF_AUTOLISTEN | RPC_IF_ALLOW_LOCAL_ONLY,
                                      RPC_C_LISTEN_MAX_CALLS_DEFAULT, MaxCallSize, nullptr,
                                      g_access);
    }

    if (status == RPC_S_OK)
    {
        status = RpcEpRegisterW(CellManagerRpc_v1_0_s_ifspec, g_bindings, nullptr,
                                reinterpret_cast<RPC_WSTR>(Annotation));
    }

    if (status != RPC_S_OK)
    {
        std::cout << "CellManager: no RPC server, " << status << std::endl;
        StopCellManagerServer();
        return FALSE;
    }

    return TRUE;
}

void
StopCellManagerServer()
{
    if (g_bindings != nullptr)
    {
        RpcEpUnregister(CellManagerRpc_v1_0_s_ifspec, g_bindings, nullptr);

        //
        // Waits for the calls that are still running
        //
        RpcServerUnregisterIfEx(CellManagerRpc_v1_0_s_ifspec, nullptr, FALSE);
        RpcBindingVectorFree(&g_bindings);
        g_bindings = nullptr;
    }

    LocalFree(g_access);
    g_access = nullptr;
}

//
// The calls. There is only one modem, whose id nobody has to look at.
//

HRESULT
RpcSetPowerState(handle_t,
                 GUID,
                 CELL_VALUE State,
                 CELL_VALUE)
{
    return g_manager->SetModemPower(State);
}

HRESULT
RpcScanForAvailableOperators(handle_t,
                             GUID,
                             GUID Can,
                             CELL_VALUE SystemType)
{
    return g_manager->ScanOperators(ExecutorOf(Can), SystemType);
}

HRESULT
RpcSaveRegistrationPreferences(handle_t,
                               GUID,
                               GUID,
                               CELL_REGISTRATION_PREFERENCES *Preferences,
                               CELL_VALUE Flags)
{
    return g_manager->SavePreferences(
        *reinterpret_cast<const RILSYSTEMSELECTIONPREFS_V2 *>(Preferences), Flags);
}

/*++

Routine Description:

    Two settings of operators that hide 2G. None of ours has them.

--*/

HRESULT
RpcGet2GSupportSettings(handle_t,
                        GUID,
                        GUID,
                        BOOL *DisabledByDefault,
                        BOOL *HideHighestSpeed)
{
    *DisabledByDefault = FALSE;
    *HideHighestSpeed = FALSE;
    return S_OK;
}

HRESULT
RpcInform2GSettingsChanges(handle_t,
                           GUID,
                           GUID)
{
    return S_OK;
}

HRESULT
RpcSetCanPowerState(handle_t,
                    GUID,
                    GUID Can,
                    BOOL On,
                    CELL_VALUE)
{
    return g_manager->SetRadio(ExecutorOf(Can), On);
}

/*++

Routine Description:

    WwanSvc hid new cell locations while the screen was off, unless this was set. Here they are
    never hidden.

--*/

HRESULT
RpcSetLocationUpdateFilterOverride(handle_t,
                                   GUID,
                                   BOOL)
{
    return S_OK;
}

HRESULT
RpcSetDataAffinityForSlot(handle_t,
                          GUID,
                          DWORD)
{
    return E_NOTIMPL;
}

HRESULT
RpcSetFriendlyName(handle_t,
                   GUID,
                   BYTE *IccId,
                   DWORD IccIdSize,
                   const WCHAR *Name)
{
    return g_manager->SetCardName(IccId, IccIdSize, Name);
}

/*++

Routine Description:

    A button of a dialog of WwanSvc. There are none here.

--*/

HRESULT
RpcArdActivated(handle_t,
                GUID,
                DWORD,
                DWORD)
{
    return S_OK;
}

/*++

Routine Description:

    WwanSvc kept the PIN to unlock the SIM again after the modem crashed. Without that the user is
    asked again.

--*/

HRESULT
RpcSavePin(handle_t,
           GUID,
           BYTE *,
           DWORD,
           CELL_VALUE,
           const unsigned char *)
{
    return E_NOTIMPL;
}

HRESULT
RpcGetMccFromSidNid(handle_t,
                    DWORD,
                    DWORD,
                    DWORD *Mcc)
{
    *Mcc = 0;
    return E_NOTIMPL;
}

HRESULT
RpcSwitchToNextCDMANetwork(handle_t,
                           GUID,
                           GUID Can,
                           CELL_VALUE Request)
{
    return g_manager->AvoidNetwork(ExecutorOf(Can), Request);
}

HRESULT
RpcUpdateIWLANPreferences(handle_t,
                          GUID,
                          GUID,
                          CELL_VALUE)
{
    return E_NOTIMPL;
}

HRESULT
RpcSavePSMediaPreferences(handle_t,
                          GUID,
                          GUID Can,
                          BYTE *Preferences,
                          DWORD Size,
                          CELL_VALUE Setter)
{
    return g_manager->SaveMediaPreferences(ExecutorOf(Can), Preferences, Size, Setter);
}

void *__RPC_USER
MIDL_user_allocate(size_t Size)
{
    return malloc(Size);
}

void __RPC_USER
MIDL_user_free(void *Memory)
{
    free(Memory);
}
