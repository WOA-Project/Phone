/*++

Module Name:

    MethodTable.cpp

Abstract:

    See MethodTable.h.

Environment:

    User mode, ARM64

--*/

#include "MethodTable.h"
#include <map>
#include <new>

namespace
{
//
// A copy starts with the original table and what is in front of it, the type information. Behind the methods of the interface
// can be more, which the class calls itself.
//
const size_t Front = 2;
const size_t MaximumSlots = 64;

SRWLOCK g_lock = SRWLOCK_INIT;

std::map<void **, void **>& Copies()
{
    static auto& copies = *new std::map<void **, void **>; // of an original
    return copies;
}

size_t CountReadable(void **table)
{
    MEMORY_BASIC_INFORMATION memory;
    if (VirtualQuery(table, &memory, sizeof(memory)) == 0)
    {
        return 0;
    }
    const size_t slots =
        (static_cast<BYTE *>(memory.BaseAddress) + memory.RegionSize - reinterpret_cast<BYTE *>(table)) / sizeof(void *);
    return (slots < MaximumSlots) ? slots : MaximumSlots;
}

void **CopyTable(void **table)
{
    const size_t slots = CountReadable(table);
    void **copy = static_cast<void **>(
        VirtualAlloc(nullptr, (Front + MaximumSlots) * sizeof(void *), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (copy != nullptr)
    {
        copy[0] = table;
        memcpy(copy + 1, table - 1, (slots + 1) * sizeof(void *));
        copy += Front;
    }
    return copy;
}

bool IsCopy(void **table)
{
    for (const auto& entry : Copies())
    {
        if (entry.second == table)
        {
            return true;
        }
    }
    return false;
}
}

HRESULT ReplaceMethod(void *object, UINT slot, void *method)
try
{
    if (slot >= MaximumSlots)
    {
        return E_INVALIDARG;
    }
    AcquireSRWLockExclusive(&g_lock);
    HRESULT hr = S_OK;
    void **& table = *static_cast<void ***>(object);
    void **copy = table;
    if (!IsCopy(table))
    {
        const auto known = Copies().find(table);
        copy = (known != Copies().end()) ? known->second : CopyTable(table);
        if (copy == nullptr)
        {
            hr = E_OUTOFMEMORY;
        }
        else if (known == Copies().end())
        {
            Copies().emplace(table, copy);
        }
    }
    if (SUCCEEDED(hr) && (copy[slot] != method))
    {
        DWORD before;
        void **page = copy - Front;
        const size_t size = (Front + MaximumSlots) * sizeof(void *);
        if (VirtualProtect(page, size, PAGE_READWRITE, &before))
        {
            InterlockedExchangePointer(&copy[slot], method);
            VirtualProtect(page, size, PAGE_READONLY, &before);
        }
        else
        {
            hr = HRESULT_FROM_WIN32(GetLastError());
        }
    }
    if (SUCCEEDED(hr))
    {
        InterlockedExchangePointer(reinterpret_cast<void **>(&table), copy);
    }
    ReleaseSRWLockExclusive(&g_lock);
    return hr;
}
catch (const std::bad_alloc&)
{
    ReleaseSRWLockExclusive(&g_lock);
    return E_OUTOFMEMORY;
}

void *WindowsMethod(void *object, UINT slot)
{
    void **copy = *static_cast<void ***>(object);
    return static_cast<void **>(copy[-static_cast<ptrdiff_t>(Front)])[slot];
}

HMODULE LoadWindowsModule(PCWSTR name)
{
    return LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
}

void StayLoaded()
{
    HMODULE module;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                       reinterpret_cast<PCWSTR>(&StayLoaded), &module);
}
