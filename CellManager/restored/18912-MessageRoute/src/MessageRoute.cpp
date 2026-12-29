/*++

Module Name:

    MessageRoute.cpp

Abstract:

    Text messages of a phone modem go through the RIL again.

    The SMS router of Windows (SmsRouterSvc.dll) knows two ways to a modem: the WWAN service with the modem driver, and the RIL
    with CellularAPI.dll. It takes the RIL if the interface object of the modem has a CAN. Since 18912 it never has one, so the
    messages of a phone went to the driver, although the router still has all of the code for the RIL.

    This is the service DLL in place of the one of Windows, which it loads and which does all of the work. It only puts the CAN
    back into the interface object. Modems that do not belong to a phone have no CAN and work as before.

Environment:

    User mode, ARM64. Runs inside the SMS router service

--*/

#include "ModemWatch.h"
#include "PhoneInterface.h"

//
// The DLL of Windows is an ordinary import: it comes and goes together with this one, svchost unloads the DLL of a stopped service.
//
extern "C" __declspec(dllimport) VOID WINAPI ServiceMain(DWORD count, PWSTR *arguments);
extern "C" __declspec(dllimport) VOID WINAPI SvchostPushServiceGlobals(void *globals);

namespace
{

//
// WwanRegisterNotification takes six arguments. On ARM64 the router passes
// the callback in X2, its context in X3 and a pointer to the previous source
// mask in X5. WWAPI and the modem watch both need the full callback address.
//
using WwanRegisterNotification = DWORD(WINAPI *)(HANDLE client,
                                                 DWORD source,
                                                 WwanNotificationCallback callback,
                                                 void *context,
                                                 void *reserved,
                                                 DWORD *previousSource);

const DWORD SourceNone = 0;

WwanQueryInterface g_queryInterface;
WwanRegisterNotification g_registerNotification;
ModemWatch g_watch;

DWORD WINAPI QueryInterfaceWithCan(HANDLE client,
                                   const GUID *interfaceId,
                                   int opcode,
                                   void *reserved,
                                   DWORD *size,
                                   void **data,
                                   int *type,
                                   void *reserved2)
{
    const DWORD error = g_queryInterface(client, interfaceId, opcode, reserved, size, data, type, reserved2);
    if ((error != ERROR_SUCCESS) || !HasCellularApi())
    {
        return error;
    }

    InterfaceCan can = AddCan(interfaceId, opcode, size, data);
    if (can == InterfaceCan::Missing)
    {
        //
        // Cell Manager may have written the CAN just now, before the modem was on the list.
        //
        g_watch.Add(*interfaceId);
        can = AddCan(interfaceId, opcode, size, data);
    }
    if (can == InterfaceCan::Present)
    {
        g_watch.Remove(*interfaceId);
    }
    return error;
}

DWORD WINAPI RegisterNotificationWithWatch(HANDLE client,
                                           DWORD source,
                                           WwanNotificationCallback callback,
                                           void *context,
                                           void *reserved,
                                           DWORD *previousSource)
{
    //
    // A source mask of zero cancels the registration. Finish any calls
    // from the watch before the router can release its context.
    //
    if (source == SourceNone)
    {
        g_watch.Stop();
    }

    const DWORD error = g_registerNotification(client, source, callback, context, reserved, previousSource);

    //
    // Use the same callback and context that WWAPI accepted.
    //
    if ((error == ERROR_SUCCESS) && (source != SourceNone) && (callback != nullptr))
    {
        g_watch.Start(callback, context);
    }

    return error;
}

//
// If anything is missing, the router works as Windows made it.
//
bool Connect()
{
    HMODULE router;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<PCWSTR>(&ServiceMain), &router))
    {
        return false;
    }
    const HMODULE wwan = LoadLibraryExW(L"wwapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (wwan == nullptr)
    {
        return false;
    }
    g_queryInterface = reinterpret_cast<WwanQueryInterface>(GetProcAddress(wwan, "WwanQueryInterface"));
    g_registerNotification =
        reinterpret_cast<WwanRegisterNotification>(GetProcAddress(wwan, "WwanRegisterNotification"));
    return (g_queryInterface != nullptr) && (g_registerNotification != nullptr) &&
        SUCCEEDED(ReplaceWwanImport(router, "WwanRegisterNotification", RegisterNotificationWithWatch)) &&
        SUCCEEDED(ReplaceWwanImport(router, "WwanQueryInterface", QueryInterfaceWithCan));
}
}

extern "C" VOID WINAPI RouteServiceMain(DWORD count, PWSTR *arguments)
{
    Connect();
    ServiceMain(count, arguments);
}

extern "C" VOID WINAPI RoutePushServiceGlobals(void *globals)
{
    SvchostPushServiceGlobals(globals);
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, void *)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(module);
    }
    return TRUE;
}
