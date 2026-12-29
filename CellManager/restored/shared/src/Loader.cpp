/*++

Module Name:

    Loader.cpp

Abstract:

    Loads the original PhoneProviders.dll that lies beside this DLL.

    Since 25300 it cannot use the PhoneUtil.dll and PhonePlatformAbstraction.dll of Windows
    any more: functions it needs are gone. So the last complete ones, of 23595, lie beside it
    too. The files themselves are unchanged:

    - The manifest of this DLL names PhoneUtil.dll as a private file. While its activation
      context is active, the loader takes the one from our directory.
    - Objects of PhonePlatformAbstraction.dll are made through COM, by class ids that belong
      to the one of Windows. CoCreateInstance of the private modules is therefore led to a
      function that asks the private one first.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "LineShim.h"
#include <objbase.h>

namespace
{
SRWLOCK g_lock = SRWLOCK_INIT;
LPFNGETCLASSOBJECT g_providerClasses;
LPFNGETCLASSOBJECT g_platformClasses;

HRESULT LastError()
{
    const DWORD error = GetLastError();
    return HRESULT_FROM_WIN32((error != ERROR_SUCCESS) ? error : ERROR_GEN_FAILURE);
}

HRESULT STDAPICALLTYPE CreatePlatformObject(REFCLSID classId, IUnknown *outer, DWORD context, REFIID iid,
                                            void **object)
{
    IClassFactory *factory = nullptr;
    if (((context & CLSCTX_INPROC_SERVER) != 0) &&
        SUCCEEDED(g_platformClasses(classId, IID_IClassFactory, reinterpret_cast<void **>(&factory))))
    {
        const HRESULT hr = factory->CreateInstance(outer, iid, object);
        factory->Release();
        return hr;
    }
    return CoCreateInstance(classId, outer, context, iid, object);
}

HRESULT RedirectCoCreateInstance(HMODULE module)
{
    BYTE *base = reinterpret_cast<BYTE *>(module);
    const auto headers =
        reinterpret_cast<const IMAGE_NT_HEADERS *>(base + reinterpret_cast<const IMAGE_DOS_HEADER *>(base)->e_lfanew);
    const DWORD imports = headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (imports == 0)
    {
        return HRESULT_FROM_WIN32(ERROR_BAD_EXE_FORMAT);
    }

    for (auto import = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR *>(base + imports); import->Name != 0; import++)
    {
        auto name = reinterpret_cast<const IMAGE_THUNK_DATA *>(base + import->OriginalFirstThunk);
        auto function = reinterpret_cast<IMAGE_THUNK_DATA *>(base + import->FirstThunk);
        for (; name->u1.AddressOfData != 0; name++, function++)
        {
            if (IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal) ||
                (strcmp(reinterpret_cast<const IMAGE_IMPORT_BY_NAME *>(base + name->u1.AddressOfData)->Name,
                        "CoCreateInstance") != 0))
            {
                continue;
            }

            DWORD protection;
            if (!VirtualProtect(function, sizeof(*function), PAGE_READWRITE, &protection))
            {
                return LastError();
            }
            function->u1.Function = reinterpret_cast<ULONG_PTR>(CreatePlatformObject);
            VirtualProtect(function, sizeof(*function), protection, &protection);
            return S_OK;
        }
    }
    return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
}

HRESULT LoadModule(PCWSTR directory, PCWSTR name, HMODULE *module, LPFNGETCLASSOBJECT *classes)
{
    WCHAR path[MAX_PATH];
    if ((wcscpy_s(path, directory) != 0) || (wcscat_s(path, name) != 0))
    {
        return HRESULT_FROM_WIN32(ERROR_FILENAME_EXCED_RANGE);
    }

    *module = LoadLibraryExW(path, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (*module == nullptr)
    {
        return LastError();
    }
    if (classes != nullptr)
    {
        *classes = reinterpret_cast<LPFNGETCLASSOBJECT>(GetProcAddress(*module, "DllGetClassObject"));
        if (*classes == nullptr)
        {
            return LastError();
        }
    }
    return S_OK;
}

HRESULT LoadWithPrivateModules(PCWSTR directory)
{
    HMODULE util = nullptr;
    HMODULE platform = nullptr;
    HMODULE provider = nullptr;
    LPFNGETCLASSOBJECT providerClasses = nullptr;

    HRESULT hr = LoadModule(directory, L"PhoneUtil.dll", &util, nullptr);
    if (SUCCEEDED(hr))
    {
        hr = LoadModule(directory, L"PhonePlatformAbstraction.dll", &platform, &g_platformClasses);
    }
    if (SUCCEEDED(hr))
    {
        hr = LoadModule(directory, L"PhoneProviders.dll", &provider, &providerClasses);
    }
    for (HMODULE module : {util, platform, provider})
    {
        if (SUCCEEDED(hr))
        {
            hr = RedirectCoCreateInstance(module);
        }
    }
    if (SUCCEEDED(hr))
    {
        g_providerClasses = providerClasses;
    }
    return hr;
}

//
// Nothing is unloaded again: lines may still be in use.
//
HRESULT LoadProvider(ServiceShape shape)
{
    WCHAR directory[MAX_PATH];
    const DWORD length = GetModuleFileNameW(g_module, directory, ARRAYSIZE(directory));
    WCHAR *name = ((length != 0) && (length < ARRAYSIZE(directory))) ? wcsrchr(directory, L'\\') : nullptr;
    if (name == nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_FILENAME_EXCED_RANGE);
    }
    name[1] = 0;

    if (DoesServiceCodes(shape))
    {
        HMODULE provider;
        return LoadModule(directory, L"PhoneProviders.dll", &provider, &g_providerClasses);
    }

    ACTCTXW context = {sizeof(context)};
    context.dwFlags =
        ACTCTX_FLAG_HMODULE_VALID | ACTCTX_FLAG_RESOURCE_NAME_VALID | ACTCTX_FLAG_ASSEMBLY_DIRECTORY_VALID;
    context.hModule = g_module;
    context.lpResourceName = ISOLATIONAWARE_MANIFEST_RESOURCE_ID;
    context.lpAssemblyDirectory = directory;

    const HANDLE handle = CreateActCtxW(&context);
    if (handle == INVALID_HANDLE_VALUE)
    {
        return LastError();
    }

    ULONG_PTR cookie;
    HRESULT hr;
    if (ActivateActCtx(handle, &cookie))
    {
        hr = LoadWithPrivateModules(directory);
        DeactivateActCtx(0, cookie);
    }
    else
    {
        hr = LastError();
    }
    ReleaseActCtx(handle);
    return hr;
}
}

HRESULT GetProviderClassObject(ServiceShape shape, REFCLSID classId, REFIID iid, void **object)
{
    HRESULT hr = S_OK;

    AcquireSRWLockExclusive(&g_lock);
    if (g_providerClasses == nullptr)
    {
        hr = LoadProvider(shape);
    }
    ReleaseSRWLockExclusive(&g_lock);

    return SUCCEEDED(hr) ? g_providerClasses(classId, iid, object) : hr;
}
