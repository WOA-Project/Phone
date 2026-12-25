/*++

Module Name:

    Compat.cpp

Abstract:

    Points the imports of the original modules at the functions of this program.

Environment:

    User mode, ARM64. Desktop program with XAML islands (C++/WinRT)

--*/

#include "CompatInternal.h"

namespace
{
FARPROC WINAPI
GetFunction(HMODULE module,
            LPCSTR name)
{
    FARPROC function = GetProcAddress(module, name);
    if (!function || IS_INTRESOURCE(name) || strcmp(name, "DllGetClassObject") ||
        module != GetModuleHandleW(L"audioses.dll"))
    {
        return function;
    }
    g_getAudioClass = reinterpret_cast<GetClassObjectFunction>(function);
    return reinterpret_cast<FARPROC>(&GetAudioClass);
}

} // namespace

void
PatchImports(HMODULE module)
{
    const struct
    {
        const char *Name;
        void *Function;
    } replacements[] = {
        {"RoGetActivationFactory", &GetFactory},
        {"GetProcAddress", &GetFunction},
        {"RegOpenKeyExW", &OpenKey},
        {"RegCreateKeyExW", &CreateKey},
        {"RegGetValueW", &GetValue},
        {"CreateCallingShellPresenterStore", &CreateStore},
        {"PhoneGetAvailableActions", &GetActions},
        {"RtlQueryWnfStateData", &QueryState},
        {"PhoneGetCallsInConference", &GetConference},
    };

    if (!module)
    {
        return;
    }
    BYTE *base = reinterpret_cast<BYTE *>(module);
    auto headers = reinterpret_cast<IMAGE_NT_HEADERS *>(
        base + reinterpret_cast<IMAGE_DOS_HEADER *>(base)->e_lfanew);
    const IMAGE_DATA_DIRECTORY &directory =
        headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!directory.VirtualAddress)
    {
        return;
    }
    for (auto import = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR *>(base + directory.VirtualAddress);
         import->Name; import++)
    {
        auto names = reinterpret_cast<IMAGE_THUNK_DATA *>(base + import->OriginalFirstThunk);
        auto functions = reinterpret_cast<IMAGE_THUNK_DATA *>(base + import->FirstThunk);
        for (; names->u1.AddressOfData; names++, functions++)
        {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal))
            {
                continue;
            }
            const char *name =
                reinterpret_cast<IMAGE_IMPORT_BY_NAME *>(base + names->u1.AddressOfData)->Name;
            for (auto &replacement : replacements)
            {
                DWORD protection;
                if (strcmp(name, replacement.Name) ||
                    !VirtualProtect(functions, sizeof(*functions), PAGE_READWRITE, &protection))
                {
                    continue;
                }
                if (replacement.Function == &CreateStore)
                {
                    g_createStore = reinterpret_cast<CreateStoreFunction>(functions->u1.Function);
                }
                if (replacement.Function == &QueryState)
                {
                    g_queryState = reinterpret_cast<QueryStateFunction>(functions->u1.Function);
                }
                if (replacement.Function == &GetActions)
                {
                    g_getActions = reinterpret_cast<GetActionsFunction>(functions->u1.Function);
                }
                if (replacement.Function == &GetConference)
                {
                    g_getConference =
                        reinterpret_cast<GetConferenceFunction>(functions->u1.Function);
                }
                functions->u1.Function = reinterpret_cast<ULONG_PTR>(replacement.Function);
                VirtualProtect(functions, sizeof(*functions), protection, &protection);
            }
        }
    }
}

void
PatchLateImport(HMODULE module,
                const char *name,
                void *function)
{
    BYTE *base = reinterpret_cast<BYTE *>(module);
    auto headers = reinterpret_cast<IMAGE_NT_HEADERS *>(
        base + reinterpret_cast<IMAGE_DOS_HEADER *>(base)->e_lfanew);
    const DWORD table =
        headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT].VirtualAddress;
    if (!table)
    {
        return;
    }
    for (auto import = reinterpret_cast<IMAGE_DELAYLOAD_DESCRIPTOR *>(base + table);
         import->DllNameRVA; import++)
    {
        auto names = reinterpret_cast<IMAGE_THUNK_DATA *>(base + import->ImportNameTableRVA);
        auto functions = reinterpret_cast<IMAGE_THUNK_DATA *>(base + import->ImportAddressTableRVA);
        for (; names->u1.AddressOfData; names++, functions++)
        {
            DWORD protection;
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal) ||
                strcmp(
                    reinterpret_cast<IMAGE_IMPORT_BY_NAME *>(base + names->u1.AddressOfData)->Name,
                    name))
            {
                continue;
            }
            if (!VirtualProtect(functions, sizeof(*functions), PAGE_READWRITE, &protection))
            {
                continue;
            }
            functions->u1.Function = reinterpret_cast<ULONG_PTR>(function);
            VirtualProtect(functions, sizeof(*functions), protection, &protection);
        }
    }
}
