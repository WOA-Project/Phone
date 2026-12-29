/*++

Module Name:

    UiccPlan.cpp

Abstract:

    Installation and removal of the UICC datastore keys from
    Microsoft-Windows-WwanSvc-ServerCfg-MC.

    See research/notes/UICCDATASTORE.md.

--*/

#include "UiccPlan.h"

namespace PhoneUicc
{
namespace
{
//
// Each position is a bit in the ownership mask saved across upgrades.
// Track missing parents as well. Desktop Windows already has Software\Microsoft.
//
constexpr PCWSTR Paths[] =
{
    L"Software\\Microsoft\\Cellular",
    L"Software\\Microsoft\\Cellular\\UiccDatastore",
    L"Software\\Microsoft\\Cellular\\UiccDatastore\\History",
    L"Software\\Microsoft\\Cellular\\UiccDatastore\\Public",
    L"Software\\Microsoft\\Cellular\\UiccDatastore\\Private",
    L"Software\\OEM",
    L"Software\\OEM\\Cellular",
    L"Software\\OEM\\Cellular\\UiccDatastore",
    L"Software\\OEM\\Cellular\\UiccDatastore\\Public",
    L"Software\\OEM\\Cellular\\UiccDatastore\\Private",
};

constexpr DWORD Known = (1u << ARRAYSIZE(Paths)) - 1;

DWORD CheckRoot(Storage& storage, ULONG index, PCWSTR expected)
{
    std::wstring path;
    DWORD error = storage.Resolve(index, path);
    if (error != ERROR_SUCCESS)
    {
        return error;
    }

    if (path.size() != wcslen(expected) ||
        CompareStringOrdinal(path.c_str(), -1, expected, -1, TRUE) != CSTR_EQUAL)
    {
        //
        // Keep edition-specific mappings intact, including during an upgrade.
        //
        return ERROR_NOT_SUPPORTED;
    }

    return ERROR_SUCCESS;
}

//
// Visit children before parents. Keep the first error and save the mask
// of keys still owned by setup.
//
DWORD Undo(Storage& storage, DWORD mask, DWORD changes)
{
    DWORD result = ERROR_SUCCESS;
    DWORD retry = 0;

    for (size_t n = ARRAYSIZE(Paths); n != 0; --n)
    {
        const DWORD bit = 1u << (n - 1);
        if (!(changes & bit) || (retry & bit))
        {
            continue;
        }

        const DWORD error = storage.DropEmpty(Paths[n - 1]);
        if (error == ERROR_SUCCESS || error == ERROR_DIR_NOT_EMPTY)
        {
            //
            // A branch now in use belongs to the store. Never retry deleting it.
            //
            mask &= ~bit;
        }
        else
        {
            if (result == ERROR_SUCCESS)
            {
                result = error;
            }

            //
            // A child could not be inspected or removed. Keep its owned parents
            // eligible for the next attempt, even though they are currently nonempty.
            //
            for (size_t p = 0; p < n - 1; ++p)
            {
                const size_t length = wcslen(Paths[p]);
                if (!wcsncmp(Paths[p], Paths[n - 1], length) && Paths[n - 1][length] == L'\\')
                {
                    retry |= 1u << p;
                }
            }
        }
    }

    const DWORD saved = storage.SaveMask(mask);
    return result != ERROR_SUCCESS ? result : saved;
}
}

DWORD Install(Storage& storage)
{
    DWORD error = CheckRoot(storage, 22, Paths[1]);
    if (error != ERROR_SUCCESS)
    {
        return error;
    }

    error = CheckRoot(storage, 23, Paths[7]);
    if (error != ERROR_SUCCESS)
    {
        return error;
    }

    DWORD mask = 0;
    error = storage.LoadMask(mask);
    if (error != ERROR_SUCCESS)
    {
        return error;
    }

    if (mask & ~Known)
    {
        return ERROR_INVALID_DATA;
    }

    //
    // Roll back only keys that this invocation creates. Earlier runs may
    // already own other keys in the mask.
    //
    DWORD changes = 0;

    for (size_t n = 0; n < ARRAYSIZE(Paths); ++n)
    {
        bool created = false;
        error = storage.Ensure(Paths[n], created);
        if (error == ERROR_SUCCESS && created)
        {
            const DWORD bit = 1u << n;
            changes |= bit;
            mask |= bit;
            error = storage.SaveMask(mask);
        }

        if (error != ERROR_SUCCESS)
        {
            if (changes)
            {
                const DWORD cleanup = Undo(storage, mask, changes);
                if (cleanup != ERROR_SUCCESS)
                {
                    return cleanup;
                }
            }

            return error;
        }
    }

    return ERROR_SUCCESS;
}

DWORD Remove(Storage& storage)
{
    DWORD mask = 0;
    DWORD error = storage.LoadMask(mask);
    if (error != ERROR_SUCCESS || !mask)
    {
        return error;
    }

    if (mask & ~Known)
    {
        return ERROR_INVALID_DATA;
    }

    //
    // Use the paths from installation, even after a system update.
    //
    return Undo(storage, mask, mask);
}
}
