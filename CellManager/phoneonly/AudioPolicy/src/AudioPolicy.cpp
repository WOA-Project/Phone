/*++

Module Name:

    AudioPolicy.cpp

Abstract:

    The volumes of a phone: ringer, calls and media each have their own.

    The audio service of Windows leaves every decision about volume, muting and which app may play to
    AudioSrvPolicyManager.dll. Phones had another one with the same exports and interfaces, and otherwise the same audio
    service. This is the service DLL in place of the one of Windows, which it loads and which does all of the work. It only
    has it call the policy manager of the phone.

    Remote Desktop stays with the policy manager of Windows, the one of the phone knows nothing about it.

    NOT FINISHED: the policy manager of the phone learns from WNF_SHEL_APPLICATION_STATE_UPDATE which apps are visible, and
    nothing on desktop publishes that. The shell of Windows calls PbmReportApplicationState and its relatives instead, which
    are empty in the one of the phone. Without a bridge between the two, store apps are muted and media controls get nothing.

    The objects that the service and the policy manager share changed after 19041, so newer builds keep the policy manager of
    Windows, and so does any build for which a file is missing.

Environment:

    User mode, ARM64. Runs inside the Windows Audio service

--*/

#include "Imports.h"
#include <winternl.h>
#include <string>

//
// The DLL of Windows is an ordinary import: it comes and goes together with this one, svchost unloads the DLL of a stopped service.
//
extern "C" __declspec(dllimport) VOID WINAPI ServiceMain(DWORD count, PWSTR *arguments);
extern "C" __declspec(dllimport) VOID WINAPI SvchostPushServiceGlobals(void *globals);

namespace
{
const char PolicyManagerName[] = "AUDIOSRVPOLICYMANAGER.dll";
const char ExtensionName[] = "ext-ms-win-audiocore-policymanager-l1-1-0.dll";
const char ApiQueryName[] = "api-ms-win-core-apiquery-l1-1-0.dll";
const wchar_t ExtensionSet[] = L"ext-ms-win-audiocore-policymanager-l1-1-0";

using ApiSetQueryPresence = LONG(NTAPI *)(PCUNICODE_STRING set, BOOLEAN *present);

struct Variant
{
    ULONG FirstBuild;
    ULONG LastBuild;
    PCWSTR Suffix; // of the files
};

//
// Interfaces compared with the symbols of 18362, 18908, 19041 and 20150. The builds in between are not known.
//
const Variant Variants[] = {{18362, 18908, L"18362"}, {19041, 19045, L"19041"}};

HMODULE g_module;
ApiSetQueryPresence g_queryPresence;

ULONG GetBuildNumber()
{
    using RtlGetVersion = LONG(WINAPI *)(OSVERSIONINFOW *);
    OSVERSIONINFOW version = {sizeof(version)};
    const auto function =
        reinterpret_cast<RtlGetVersion>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    return ((function != nullptr) && (function(&version) >= 0)) ? version.dwBuildNumber : 0;
}

const Variant *FindVariant(ULONG build)
{
    for (const Variant& variant : Variants)
    {
        if ((build >= variant.FirstBuild) && (build <= variant.LastBuild))
        {
            return &variant;
        }
    }
    return nullptr;
}

HMODULE LoadBeside(const std::wstring& name)
{
    std::wstring path(MAX_PATH, L'\0');
    DWORD length;
    while ((length = GetModuleFileNameW(g_module, &path[0], static_cast<DWORD>(path.size()))) == path.size())
    {
        path.resize(path.size() * 2);
    }
    path.resize(length);
    path.resize(path.rfind(L'\\') + 1);
    return LoadLibraryExW((path + name).c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
}

HRESULT FindInModule(void *context, PCSTR name, const void **function)
{
    *function = reinterpret_cast<const void *>(GetProcAddress(static_cast<HMODULE>(context), name));
    return (*function != nullptr) ? S_OK : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
}

//
// All but the session changes and the audio protocol of Remote Desktop
//
HRESULT FindPolicyFunction(void *context, PCSTR name, const void **function)
{
    return (strncmp(name, "TS_", 3) == 0) ? S_FALSE : FindInModule(context, name, function);
}

//
// Both modules ask whether there is an extension before they call it. The API set has no file on desktop.
//
LONG NTAPI QueryPresence(PCUNICODE_STRING set, BOOLEAN *present)
{
    const size_t length = ARRAYSIZE(ExtensionSet) - 1;
    if ((set != nullptr) && (present != nullptr) && (set->Length == length * sizeof(wchar_t)) &&
        (_wcsnicmp(set->Buffer, ExtensionSet, length) == 0))
    {
        *present = TRUE;
        return 0;
    }
    return g_queryPresence(set, present);
}

HRESULT FindQuery(void *, PCSTR name, const void **function)
{
    if (strcmp(name, "ApiSetQueryApiSetPresence") != 0)
    {
        return S_FALSE;
    }
    *function = reinterpret_cast<const void *>(QueryPresence);
    return S_OK;
}

HRESULT ConnectExtension(HMODULE module, HMODULE extension)
{
    const HRESULT hr = ExchangeImports(module, ExtensionName, FindInModule, extension);
    return FAILED(hr) ? hr : ExchangeImports(module, ApiQueryName, FindQuery, nullptr);
}

HRESULT Connect()
{
    const Variant *const variant = FindVariant(GetBuildNumber());
    if (variant == nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_OLD_WIN_VERSION);
    }

    HMODULE service;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<PCWSTR>(&ServiceMain), &service))
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    //
    // The policy manager stays loaded when the service stops, since its objects may outlive the last call into it.
    //
    const HMODULE policyManager = LoadBeside(std::wstring(L"AudioSrvPolicyManager") + variant->Suffix + L".dll");
    if (policyManager == nullptr)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    //
    // Windows has nothing behind the API set of the extension, which only phones had.
    //
    const HMODULE extension = LoadBeside(std::wstring(L"andpolicymanagerext") + variant->Suffix + L".dll");
    if (extension == nullptr)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    g_queryPresence = reinterpret_cast<ApiSetQueryPresence>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "ApiSetQueryApiSetPresence"));
    if (g_queryPresence == nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }
    HRESULT hr = ConnectExtension(policyManager, extension);
    if (SUCCEEDED(hr))
    {
        hr = ConnectExtension(service, extension);
    }
    if (SUCCEEDED(hr))
    {
        hr = ExchangeImports(service, PolicyManagerName, FindPolicyFunction, policyManager);
    }
    return hr;
}
}

extern "C" VOID WINAPI PolicyServiceMain(DWORD count, PWSTR *arguments)
{
    try
    {
        Connect();
    }
    catch (const std::bad_alloc&)
    {
        // Windows' own policy manager is still in place
    }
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
        g_module = module;
        DisableThreadLibraryCalls(module);
    }
    return TRUE;
}
