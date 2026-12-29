/*++

Module Name:

    Imports.cpp

Abstract:

    See Imports.h.

Environment:

    User mode, ARM64

--*/

#include "Imports.h"

namespace
{
HRESULT SetPointer(const void **slot, const void *function)
{
    DWORD protection;
    if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &protection))
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    InterlockedExchangePointer(const_cast<void **>(slot), const_cast<void *>(function));
    VirtualProtect(slot, sizeof(*slot), protection, &protection);
    return S_OK;
}

//
// One pass over the names of one imported DLL. apply: false only asks.
//
HRESULT Walk(BYTE *base, DWORD names, DWORD addresses, ImportFinder finder, void *context, bool apply)
{
    auto name = reinterpret_cast<const IMAGE_THUNK_DATA *>(base + names);
    auto slot = reinterpret_cast<const void **>(base + addresses);
    for (; name->u1.AddressOfData != 0; name++, slot++)
    {
        if (IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal))
        {
            return HRESULT_FROM_WIN32(ERROR_INVALID_ORDINAL);
        }
        const PCSTR text = reinterpret_cast<const IMAGE_IMPORT_BY_NAME *>(base + name->u1.AddressOfData)->Name;
        const void *function = nullptr;
        HRESULT hr = finder(context, text, &function);
        if ((hr == S_OK) && apply)
        {
            hr = SetPointer(slot, function);
        }
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

HRESULT WalkModule(HMODULE module, PCSTR importedDll, ImportFinder finder, void *context, bool apply)
{
    BYTE *const base = reinterpret_cast<BYTE *>(module);
    const auto headers =
        reinterpret_cast<const IMAGE_NT_HEADERS *>(base + reinterpret_cast<const IMAGE_DOS_HEADER *>(base)->e_lfanew);
    const IMAGE_DATA_DIRECTORY *const directories = headers->OptionalHeader.DataDirectory;
    bool found = false;

    const DWORD imports = directories[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (imports != 0)
    {
        for (auto import = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR *>(base + imports); import->Name != 0; import++)
        {
            if (_stricmp(reinterpret_cast<PCSTR>(base + import->Name), importedDll) == 0)
            {
                const HRESULT hr = Walk(base, import->OriginalFirstThunk, import->FirstThunk, finder, context, apply);
                if (FAILED(hr))
                {
                    return hr;
                }
                found = true;
            }
        }
    }

    const DWORD delayed = directories[IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT].VirtualAddress;
    if (delayed != 0)
    {
        for (auto import = reinterpret_cast<const IMAGE_DELAYLOAD_DESCRIPTOR *>(base + delayed); import->DllNameRVA != 0;
             import++)
        {
            if (_stricmp(reinterpret_cast<PCSTR>(base + import->DllNameRVA), importedDll) == 0)
            {
                const HRESULT hr =
                    Walk(base, import->ImportNameTableRVA, import->ImportAddressTableRVA, finder, context, apply);
                if (FAILED(hr))
                {
                    return hr;
                }
                found = true;
            }
        }
    }
    return found ? S_OK : HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND);
}
}

HRESULT ExchangeImports(HMODULE module, PCSTR importedDll, ImportFinder finder, void *context)
{
    const HRESULT hr = WalkModule(module, importedDll, finder, context, false);
    return FAILED(hr) ? hr : WalkModule(module, importedDll, finder, context, true);
}
