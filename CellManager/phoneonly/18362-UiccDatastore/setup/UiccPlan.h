/*++

Module Name:

    UiccPlan.h

Abstract:

    Operations on the empty registry keys required by the UICC datastore. The
    setup program does not read SIM records.

--*/

#pragma once

#include <windows.h>
#include <string>

namespace PhoneUicc
{
struct Storage
{
    virtual ~Storage() = default;

    virtual DWORD Resolve(ULONG index, std::wstring& path) = 0;

    //
    // One bit per key created by setup, including any missing parents.
    //
    virtual DWORD LoadMask(DWORD& mask) = 0;
    virtual DWORD SaveMask(DWORD mask) = 0;

    virtual DWORD Ensure(PCWSTR path, bool& created) = 0;
    virtual DWORD DropEmpty(PCWSTR path) = 0;
};

DWORD Install(Storage& storage);
DWORD Remove(Storage& storage);
}
