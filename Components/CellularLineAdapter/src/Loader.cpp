/*++

Module Name:

    Loader.cpp

Abstract:

    Loads the 19564 modules beside the inbox ones, without touching System32.

    PhoneProviders imports PhoneUtil.dll, which the service has already loaded from System32 in
    a version without the needed functions. The manifest in this DLL names PhoneUtil.dll as a
    private file, so while its activation context is active the loader takes the copy next to
    this DLL. The files themselves stay unmodified.

    PhoneProviders also creates platform objects through COM. Those class ids belong to the
    inbox PhonePlatformAbstraction.dll, whose interfaces changed, so CoCreateInstance of the
    private modules is pointed at a function that asks the private PhonePlatformAbstraction
    first.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"
#include <objbase.h>

namespace
{
typedef HRESULT(STDAPICALLTYPE *GetClassObjectFunction)(REFCLSID,
                                                        REFIID,
                                                        void **);
typedef HRESULT(STDAPICALLTYPE *CreateInstanceFunction)(REFCLSID,
                                                        IUnknown *,
                                                        DWORD,
                                                        REFIID,
                                                        void **);

INIT_ONCE g_once = INIT_ONCE_STATIC_INIT;
HRESULT g_result = E_FAIL;
GetClassObjectFunction g_providerClass, g_platformClass;
HMODULE g_util;

HRESULT STDAPICALLTYPE
PrivateCreateInstance(REFCLSID clsid,
                      IUnknown *outer,
                      DWORD context,
                      REFIID iid,
                      void **object)
{
    IClassFactory *factory = nullptr;
    if ((context & CLSCTX_INPROC_SERVER) &&
        SUCCEEDED(g_platformClass(clsid, IID_IClassFactory, reinterpret_cast<void **>(&factory))) &&
        factory)
    {
        HRESULT hr = factory->CreateInstance(outer, iid, object);
        factory->Release();
        return hr;
    }
    return CoCreateInstance(clsid, outer, context, iid, object);
}

bool
RedirectCreateInstance(HMODULE module)
{
    BYTE *base = reinterpret_cast<BYTE *>(module);
    IMAGE_NT_HEADERS *headers = reinterpret_cast<IMAGE_NT_HEADERS *>(
        base + reinterpret_cast<IMAGE_DOS_HEADER *>(base)->e_lfanew);
    DWORD rva = headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!rva)
    {
        return false;
    }
    for (IMAGE_IMPORT_DESCRIPTOR *import = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR *>(base + rva);
         import->Name; import++)
    {
        IMAGE_THUNK_DATA *name =
            reinterpret_cast<IMAGE_THUNK_DATA *>(base + import->OriginalFirstThunk);
        IMAGE_THUNK_DATA *slot = reinterpret_cast<IMAGE_THUNK_DATA *>(base + import->FirstThunk);
        for (; name->u1.AddressOfData; name++, slot++)
        {
            if (IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal))
            {
                continue;
            }
            if (strcmp(
                    reinterpret_cast<IMAGE_IMPORT_BY_NAME *>(base + name->u1.AddressOfData)->Name,
                    "CoCreateInstance"))
            {
                continue;
            }
            DWORD old;
            if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &old))
            {
                return false;
            }
            slot->u1.Function = reinterpret_cast<ULONG_PTR>(&PrivateCreateInstance);
            VirtualProtect(slot, sizeof(*slot), old, &old);
            return true;
        }
    }
    return false;
}

/*++

Routine Description:

    Loads a file from the directory of this DLL, or from the one above it.

--*/

HMODULE
LoadPrivate(const WCHAR *directory,
            const WCHAR *name)
{
    static const WCHAR *const places[] = {L"\\", L"\\..\\"};
    for (const WCHAR *place : places)
    {
        WCHAR path[MAX_PATH + 64], full[MAX_PATH + 64];
        wcscpy_s(path, directory);
        wcscat_s(path, place);
        wcscat_s(path, name);
        if (!GetFullPathNameW(path, ARRAYSIZE(full), full, nullptr) ||
            GetFileAttributesW(full) == INVALID_FILE_ATTRIBUTES)
        {
            continue;
        }
        HMODULE module = LoadLibraryExW(full, nullptr, 0);
        if (!module)
        {
            Log("%ls does not load: %lu", full, GetLastError());
        }
        return module;
    }
    Log("%ls is missing", name);
    SetLastError(ERROR_MOD_NOT_FOUND);
    return nullptr;
}

HRESULT
LoadModules(const WCHAR *directory)
{
    HMODULE util = LoadPrivate(directory, L"PhoneUtil.dll");
    if (!util)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    HMODULE platform = LoadPrivate(directory, L"PhonePlatformAbstraction.dll");
    if (!platform)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    HMODULE provider = LoadPrivate(directory, L"PhoneProviders.dll");
    if (!provider)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    g_util = util;
    g_platformClass =
        reinterpret_cast<GetClassObjectFunction>(GetProcAddress(platform, "DllGetClassObject"));
    g_providerClass =
        reinterpret_cast<GetClassObjectFunction>(GetProcAddress(provider, "DllGetClassObject"));
    if (!g_platformClass || !g_providerClass)
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }
    if (!RedirectCreateInstance(provider) || !RedirectCreateInstance(util) ||
        !RedirectCreateInstance(platform))
    {
        return E_UNEXPECTED;
    }
    return S_OK;
}

BOOL CALLBACK
LoadOnce(PINIT_ONCE,
         PVOID,
         PVOID *)
{
    WCHAR directory[MAX_PATH];
    DWORD length = GetModuleFileNameW(g_module, directory, ARRAYSIZE(directory));
    WCHAR *end = length && length < ARRAYSIZE(directory) ? wcsrchr(directory, L'\\') : nullptr;
    if (!end)
    {
        return TRUE;
    }
    *end = 0;

    ACTCTXW context = {sizeof(context)};
    context.dwFlags = ACTCTX_FLAG_HMODULE_VALID | ACTCTX_FLAG_RESOURCE_NAME_VALID |
                      ACTCTX_FLAG_ASSEMBLY_DIRECTORY_VALID;
    context.hModule = g_module;
    context.lpResourceName = ISOLATIONAWARE_MANIFEST_RESOURCE_ID;
    context.lpAssemblyDirectory = directory;
    HANDLE handle = CreateActCtxW(&context);
    ULONG_PTR cookie;
    if (handle == INVALID_HANDLE_VALUE || !ActivateActCtx(handle, &cookie))
    {
        g_result = HRESULT_FROM_WIN32(GetLastError());
    }
    else
    {
        g_result = LoadModules(directory);
        DeactivateActCtx(0, cookie);
    }
    if (FAILED(g_result))
    {
        Log("private modules: %08lx", g_result);
    }
    return TRUE; // the modules and the context stay for the life of the process
}
} // namespace

HRESULT
CreateOldFactory(LineFactory **factory)
{
    *factory = nullptr;
    InitOnceExecuteOnce(&g_once, LoadOnce, nullptr, nullptr);
    if (FAILED(g_result))
    {
        return g_result;
    }
    IClassFactory *creator;
    HRESULT hr = g_providerClass(CLSID_CellularLineFactory, IID_IClassFactory,
                                 reinterpret_cast<void **>(&creator));
    if (FAILED(hr))
    {
        return hr;
    }
    hr = creator->CreateInstance(nullptr, IID_LineFactory, reinterpret_cast<void **>(factory));
    creator->Release();
    return hr;
}

/*++

Routine Description:

    An export of the private Phoneutil.dll, or null while the modules are not loaded.

--*/

FARPROC
PhoneUtilFunction(const char *name)
{
    return g_util ? GetProcAddress(g_util, name) : nullptr;
}
