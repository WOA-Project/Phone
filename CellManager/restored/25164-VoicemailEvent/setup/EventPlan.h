/*++

Module Name:

    EventPlan.h

Abstract:

    Registry values for the voicemail event and the operations needed to record
    ownership of the event key.

--*/

#pragma once

#include <windows.h>

namespace VoicemailEvent
{
struct Value
{
    PCWSTR Name;
    DWORD Type;
    PCWSTR Text;
    DWORD Number;

    const BYTE *Data() const;
    DWORD Bytes() const;
};

constexpr DWORD ValueCount = 6;
extern const Value Values[ValueCount];

//
// Each call to Install or Remove runs in a single transaction supplied by
// the caller. Commit only on success. A failure rolls back the leaf and stamp.
//
struct Storage
{
    virtual ~Storage() = default;

    //
    // Missing ownership returns zero. Reject a stored zero or malformed stamp.
    // SaveStamp(0) removes only the ownership record.
    //
    virtual DWORD LoadStamp(ULONGLONG& stamp) = 0;
    virtual DWORD SaveStamp(ULONGLONG stamp) = 0;

    //
    // An absent leaf returns success with exists false. For a present leaf,
    // return its last-write FILETIME and whether it has exactly Values, with
    // matching names, registry types and bytes, and no subkeys.
    //
    virtual DWORD Inspect(bool& exists, ULONGLONG& stamp, bool& matches) = 0;

    //
    // Create only a new 145 below the existing EventSettings parent and write
    // Values. Fail if the leaf already exists. Drop deletes only that leaf.
    //
    virtual DWORD Create() = 0;
    virtual DWORD Drop() = 0;
};

DWORD Install(Storage& storage);
DWORD Remove(Storage& storage);
}
