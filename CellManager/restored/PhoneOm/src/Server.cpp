/*++

Module Name:

    Server.cpp

Abstract:

    The way to LineFactoryShim.dll in the phone service

Environment:

    User mode, ARM64

--*/

#include "Client.h"
#include <sddl.h>

PSID g_serverAccount;

namespace
{
//
// The object ids are the class ids of the factories for the lines of a SIM and for IMS lines.
//
const GUID ServerIds[ServerCount] = {
    {0xceec07ce, 0xcde4, 0x4b1b, {0xba, 0x82, 0xe3, 0x69, 0x10, 0xd1, 0xc4, 0x65}},
    {0x04e9894c, 0xc756, 0x4fce, {0xb1, 0x1c, 0xf3, 0x88, 0x88, 0xd0, 0x12, 0x79}}};
}

//
// Only the account of the phone service may answer, and it learns who asks but cannot act for them.
//
HRESULT ConnectServer(UINT server, RPC_IF_HANDLE interfaceSpec, handle_t *binding)
{
    *binding = nullptr;

    BYTE account[SECURITY_MAX_SID_SIZE];
    DWORD size = sizeof(account);
    if (!CreateWellKnownSid(WinLocalServiceSid, nullptr, account, &size))
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    RPC_SECURITY_QOS_V5_W quality = {};
    quality.Version = 5;
    quality.Capabilities = RPC_C_QOS_CAPABILITIES_MUTUAL_AUTH;
    quality.IdentityTracking = RPC_C_QOS_IDENTITY_STATIC;
    quality.ImpersonationType = RPC_C_IMP_LEVEL_IDENTIFY;
    quality.Sid = (g_serverAccount != nullptr) ? g_serverAccount : account;

    RPC_BINDING_HANDLE_SECURITY_V1_W security = {};
    security.Version = 1;
    security.AuthnLevel = RPC_C_AUTHN_LEVEL_PKT_PRIVACY;
    security.AuthnSvc = RPC_C_AUTHN_WINNT;
    security.SecurityQos = reinterpret_cast<RPC_SECURITY_QOS *>(&quality);

    WCHAR name[60];
    wcscpy_s(name, FrontEndpoint);
    const size_t length = wcslen(name);
    StringFromGUID2(ServerIds[server], name + length, static_cast<int>(ARRAYSIZE(name) - length));

    RPC_BINDING_HANDLE_TEMPLATE_V1_W address = {};
    address.Version = 1;
    address.Flags = RPC_BHT_OBJECT_UUID_VALID;
    address.ProtocolSequence = RPC_PROTSEQ_LRPC;
    address.ObjectUuid = ServerIds[server];
    address.StringEndpoint = reinterpret_cast<unsigned short *>(name);

    RPC_STATUS status = RpcBindingCreateW(&address, &security, nullptr, binding);
    if (status == RPC_S_OK)
    {
        status = RpcBindingBind(nullptr, *binding, interfaceSpec);
        if (status != RPC_S_OK)
        {
            RpcBindingFree(binding);
        }
    }
    return HRESULT_FROM_WIN32(status);
}

bool IsServerGone(HRESULT hr)
{
    switch (hr)
    {
    case HRESULT_FROM_WIN32(RPC_S_SERVER_UNAVAILABLE):
    case HRESULT_FROM_WIN32(RPC_S_CALL_FAILED):
    case HRESULT_FROM_WIN32(RPC_S_CALL_FAILED_DNE):
    case HRESULT_FROM_WIN32(RPC_S_UNKNOWN_IF):
    case HRESULT_FROM_WIN32(RPC_S_UNSUPPORTED_TYPE):
    case HRESULT_FROM_WIN32(RPC_S_NOT_LISTENING):
    case HRESULT_FROM_WIN32(RPC_S_ENTRY_NOT_FOUND):
    case HRESULT_FROM_WIN32(RPC_X_SS_CONTEXT_MISMATCH):
    case HRESULT_FROM_WIN32(EPT_S_NOT_REGISTERED):
    case HRESULT_FROM_WIN32(ERROR_INVALID_STATE): // it is about to stop
        return true;
    default:
        return false;
    }
}

bool ShouldAskNext(HRESULT hr)
{
    //
    // E_INVALIDARG and, from the recorder, E_OUTOFMEMORY are the answers for a call that is not known, as
    // in the original.
    //
    return IsServerGone(hr) || (hr == NotFound) || (hr == NotPossible) || (hr == E_INVALIDARG) ||
           (hr == E_OUTOFMEMORY) || (hr == E_NOINTERFACE);
}
