/*++

Module Name:

    PhoneInterface.h

Abstract:

    The CAN (id of the SIM's connection to the network) in the interface object of the WWAN service.

    Parts of Windows look at it to see whether a modem belongs to a phone, and then use the RIL. Only the RIL executor of the
    WWAN service filled it in, which went in 18912. Cell Manager writes the CAN of each modem to the registry, this puts it
    back where it was.

Environment:

    User mode, ARM64

--*/

#pragma once

#include <windows.h>

using WwanQueryInterface = DWORD(WINAPI *)(HANDLE client, const GUID *interfaceId, int opcode, void *reserved,
                                           DWORD *size, void **data, int *type, void *reserved2);

extern const WCHAR CellManagerKey[];
extern const WCHAR PhoneAdaptersKey[];
extern const WCHAR CellularApiKey[];

enum class InterfaceCan
{
    NotAsked, // the answer is not an interface object
    Missing,
    Present
};

//
// Windows dropped CellularAPI.dll in 21313, it has a package of its own.
//
bool HasCellularApi();

//
// Cell Manager knows the CAN of the adapter
//
bool HasCan(const GUID& interfaceId);

//
// Looks at an answer of WwanQueryInterface, and fills in the CAN if it is missing and Cell Manager knows it
//
InterfaceCan AddCan(const GUID *interfaceId, int opcode, const DWORD *size, void **data);

//
// Replaces a function that the module takes from wwapi.dll. For a delay loaded one before its first use, the loader then never
// looks for it.
//
HRESULT ReplaceWwanImport(HMODULE module, PCSTR name, const void *function);
