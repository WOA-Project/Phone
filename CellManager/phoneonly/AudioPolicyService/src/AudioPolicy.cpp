/*++

Module Name:

    AudioPolicy.cpp

Abstract:

    The volumes of a phone: ringer, calls and media each have their own.

    The audio service of Windows leaves every decision about volume to the policy manager in AudioSrvPolicyManager.dll. The
    one of phones also had volume groups. Desktop has everything that leads to them, but there they do nothing.

    This is the service DLL in place of the one of Windows, which it loads and which does all of the work. It only waits for
    the service to ask for its policy manager, and gives that the volume groups. See PolicyManager.h.

    A build with a policy manager that this does not know keeps the one of Windows as it is.

Environment:

    User mode, ARM64. Runs inside the Windows Audio service

--*/

#include "Imports.h"
#include "PolicyManager.h"
#include <new>

//
// The DLL of Windows is an ordinary import: it comes and goes together with this one, svchost unloads the DLL of a stopped service.
//
extern "C" __declspec(dllimport) VOID WINAPI ServiceMain(DWORD count, PWSTR *arguments);
extern "C" __declspec(dllimport) VOID WINAPI SvchostPushServiceGlobals(void *globals);

namespace
{
const char PolicyManagerName[] = "AUDIOSRVPOLICYMANAGER.dll";
const char ActivateName[] = "ActivatePolicyManager";

//
// Up to 25227: (IEndpointCharacteristicsCache *, IVolumeProvider *, unknown, ITelephonyControl *, IAudioPolicyManager **)
// From 25300:  (IEndpointCharacteristicsCache *, IVolumeProvider *, unknown, IAudioPolicyManager **)
//
// The registers are the same for both, so one with five arguments can pass on both.
//
using ActivatePolicyManager = HRESULT(STDAPICALLTYPE *)(IUnknown *characteristics, IUnknown *volumeProvider, void *unknown,
                                                        void *fourth, void *fifth);
ActivatePolicyManager g_activate;

HRESULT STDAPICALLTYPE Activate(IUnknown *characteristics, IUnknown *volumeProvider, void *unknown, void *fourth, void *fifth)
{
    //
    // An object starts with the address of its methods, the pointer for the result is still null. A null telephony control
    // would be a third case, which no build has.
    //
    if (fourth == nullptr)
    {
        return g_activate(characteristics, volumeProvider, unknown, fourth, fifth);
    }
    const bool hasTelephonyControl = *static_cast<void **>(fourth) != nullptr;
    IUnknown *const telephonyControl = hasTelephonyControl ? static_cast<IUnknown *>(fourth) : nullptr;
    IUnknown **const result = static_cast<IUnknown **>(hasTelephonyControl ? fifth : fourth);

    const HRESULT hr = g_activate(characteristics, volumeProvider, unknown, fourth, fifth);
    if (SUCCEEDED(hr) && (result != nullptr) && (*result != nullptr) && (volumeProvider != nullptr))
    {
        try
        {
            PolicyManager::Instance().Attach(*result, volumeProvider, telephonyControl);
        }
        catch (const std::bad_alloc&)
        {
            // No volume groups
        }
    }
    return hr;
}

HRESULT FindActivate(void *, PCSTR name, const void **function)
{
    if (strcmp(name, ActivateName) != 0)
    {
        return S_FALSE;
    }
    *function = reinterpret_cast<const void *>(Activate);
    return S_OK;
}

HRESULT Connect()
{
    HMODULE service;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<PCWSTR>(&ServiceMain), &service))
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    //
    // The service would load it by itself a little later, if that import is a delayed one.
    //
    const HMODULE policyManager = LoadLibraryExW(L"AudioSrvPolicyManager.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (policyManager == nullptr)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    g_activate = reinterpret_cast<ActivatePolicyManager>(GetProcAddress(policyManager, ActivateName));
    return (g_activate != nullptr) ? ExchangeImports(service, PolicyManagerName, FindActivate, nullptr)
                                   : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
}
}

extern "C" VOID WINAPI PolicyServiceMain(DWORD count, PWSTR *arguments)
{
    Connect();
    ServiceMain(count, arguments);
}

extern "C" VOID WINAPI PolicyPushServiceGlobals(void *globals)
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
