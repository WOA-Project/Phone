/*++

Module Name:

    PhoneInterface.cpp

Abstract:

    See PhoneInterface.h.

Environment:

    User mode, ARM64

--*/

#include "PhoneInterface.h"
#include <objbase.h>
#include <delayimp.h>
#include <string>

const WCHAR CellManagerKey[] = L"SYSTEM\\CurrentControlSet\\Services\\CellManager";
const WCHAR PhoneAdaptersKey[] = L"SYSTEM\\CurrentControlSet\\Services\\CellManager\\PhoneAdapters";
const WCHAR CellularApiKey[] = L"SOFTWARE\\Classes\\CLSID\\{3F9A55B0-8355-4CE4-B6D6-A65CAC63DB67}\\InProcServer32";

namespace
{
//
// WWAN_INTERFACE_OBJECT. The CAN is followed by 12 more bytes in every build: at 1940 of 1968
// bytes in 18908, 2236 of 2264 in 19041, 2212 of 2240 in 21277, 2252 of 2280 from 22463 to 29712.
//
const int InterfaceObjectOpcode = 7;
const DWORD SmallestInterfaceObject = 1968;
const DWORD CanFromEnd = 28;

//
// What the Cell Manager service says about an adapter
//
bool ReadCan(const GUID& interfaceId, GUID& can)
{
    WCHAR id[40];
    StringFromGUID2(interfaceId, id, ARRAYSIZE(id));
    WCHAR text[40];
    DWORD size = sizeof(text);
    return (RegGetValueW(HKEY_LOCAL_MACHINE, (std::wstring(PhoneAdaptersKey) + L"\\" + id).c_str(), L"CanId", RRF_RT_REG_SZ,
                         nullptr, text, &size) == ERROR_SUCCESS) &&
        SUCCEEDED(CLSIDFromString(text, &can)) && (can != GUID_NULL);
}

bool ReplaceImport(BYTE *base, DWORD names, DWORD functions, PCSTR wanted, const void *replacement)
{
    auto name = reinterpret_cast<const IMAGE_THUNK_DATA *>(base + names);
    auto function = reinterpret_cast<IMAGE_THUNK_DATA *>(base + functions);
    for (; name->u1.AddressOfData != 0; name++, function++)
    {
        if (IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal) ||
            (strcmp(reinterpret_cast<const IMAGE_IMPORT_BY_NAME *>(base + name->u1.AddressOfData)->Name, wanted) != 0))
        {
            continue;
        }
        DWORD protection;
        if (!VirtualProtect(function, sizeof(*function), PAGE_READWRITE, &protection))
        {
            return false;
        }
        function->u1.Function = reinterpret_cast<ULONG_PTR>(replacement);
        VirtualProtect(function, sizeof(*function), protection, &protection);
        return true;
    }
    return false;
}
}

bool HasCellularApi()
{
    return RegGetValueW(HKEY_LOCAL_MACHINE, CellularApiKey, nullptr, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, nullptr, nullptr,
                        nullptr) == ERROR_SUCCESS;
}

bool HasCan(const GUID& interfaceId)
{
    GUID can;
    return ReadCan(interfaceId, can);
}

InterfaceCan AddCan(const GUID *interfaceId, int opcode, const DWORD *size, void **data)
{
    if ((opcode != InterfaceObjectOpcode) || (interfaceId == nullptr) || (size == nullptr) || (data == nullptr) ||
        (*data == nullptr) || (*size < SmallestInterfaceObject))
    {
        return InterfaceCan::NotAsked;
    }
    const DWORD objectSize = *static_cast<const DWORD *>(*data);
    if ((objectSize < SmallestInterfaceObject) || (objectSize > *size))
    {
        return InterfaceCan::NotAsked;
    }

    BYTE *const position = static_cast<BYTE *>(*data) + objectSize - CanFromEnd;
    GUID can;
    memcpy(&can, position, sizeof(can));
    if (can == GUID_NULL)
    {
        if (!ReadCan(*interfaceId, can))
        {
            return InterfaceCan::Missing;
        }
        memcpy(position, &can, sizeof(can));
    }
    return InterfaceCan::Present;
}

HRESULT ReplaceWwanImport(HMODULE module, PCSTR name, const void *function)
{
    BYTE *const base = reinterpret_cast<BYTE *>(module);
    const auto headers =
        reinterpret_cast<const IMAGE_NT_HEADERS *>(base + reinterpret_cast<const IMAGE_DOS_HEADER *>(base)->e_lfanew);
    const IMAGE_DATA_DIRECTORY *const directories = headers->OptionalHeader.DataDirectory;

    bool found = false;
    const DWORD imports = directories[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (imports != 0)
    {
        for (auto import = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR *>(base + imports);
             !found && (import->Name != 0); import++)
        {
            found = ReplaceImport(base, import->OriginalFirstThunk, import->FirstThunk, name, function);
        }
    }

    const DWORD delayed = directories[IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT].VirtualAddress;
    if (delayed != 0)
    {
        for (auto import = reinterpret_cast<const IMAGE_DELAYLOAD_DESCRIPTOR *>(base + delayed);
             !found && (import->DllNameRVA != 0); import++)
        {
            found = ReplaceImport(base, import->ImportNameTableRVA, import->ImportAddressTableRVA, name, function);
        }
    }
    return found ? S_OK : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
}
