/*++

Module Name:

    EventPlan.cpp

Abstract:

    Restores the missing voicemail event description. Removes the key only if
    setup created it and its contents and last write time are unchanged.

--*/

#include "EventPlan.h"
#include <cwchar>

namespace VoicemailEvent
{
//
// BackgroundModel\EventSettings\145 in the original desktop SOFTWARE hive.
//
const Value Values[ValueCount] =
{
    {L"ResourceSetType", REG_SZ, L"CallingEvent", 0},
    {L"BatterySaverOverride", REG_DWORD, nullptr, 1},
    {L"TimeCritical", REG_DWORD, nullptr, 1},
    {L"ExecutionDisabledOverride", REG_DWORD, nullptr, 1},
    {L"RescheduleOnCancel", REG_DWORD, nullptr, 0},
    {L"RescheduleOnAbort", REG_DWORD, nullptr, 0},
};

const BYTE *Value::Data() const
{
    return Type == REG_SZ ? reinterpret_cast<const BYTE *>(Text) :
        reinterpret_cast<const BYTE *>(&Number);
}

DWORD Value::Bytes() const
{
    const size_t size = Type == REG_SZ ? (std::wcslen(Text) + 1) * sizeof(WCHAR) : sizeof(Number);
    return static_cast<DWORD>(size);
}

DWORD Install(Storage& storage)
{
    ULONGLONG owned = 0;
    DWORD error = storage.LoadStamp(owned);
    if (error != ERROR_SUCCESS)
    {
        return error;
    }

    bool exists = false;
    bool matches = false;
    ULONGLONG stamp = 0;
    error = storage.Inspect(exists, stamp, matches);
    if (error != ERROR_SUCCESS)
    {
        return error;
    }

    if (exists)
    {
        //
        // Even an exact match may belong to Windows or an earlier installer.
        //
        if (owned && (stamp != owned || !matches))
        {
            return storage.SaveStamp(0);
        }

        return ERROR_SUCCESS;
    }

    error = storage.Create();
    if (error != ERROR_SUCCESS)
    {
        return error;
    }

    error = storage.Inspect(exists, stamp, matches);
    if (error != ERROR_SUCCESS)
    {
        return error;
    }

    if (!exists || !matches || !stamp)
    {
        return ERROR_INVALID_DATA;
    }

    return storage.SaveStamp(stamp);
}

DWORD Remove(Storage& storage)
{
    ULONGLONG owned = 0;
    DWORD error = storage.LoadStamp(owned);
    if (error != ERROR_SUCCESS || !owned)
    {
        return error;
    }

    bool exists = false;
    bool matches = false;
    ULONGLONG stamp = 0;
    error = storage.Inspect(exists, stamp, matches);
    if (error != ERROR_SUCCESS)
    {
        return error;
    }

    //
    // A changed leaf belongs to its current writer. Release our claim
    // even if the leaf has already disappeared.
    //
    if (exists && matches && stamp == owned)
    {
        error = storage.Drop();
        if (error != ERROR_SUCCESS)
        {
            return error;
        }
    }

    return storage.SaveStamp(0);
}
}
