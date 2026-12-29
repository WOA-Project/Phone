/*++

Module Name:

    CallLine.cpp

Abstract:

    Finds the line in the description of a call. Windows knows the lines there are, so an id that it does not know shows that
    the layout is another one.

Environment:

    User mode, ARM64

--*/

#include "CallNotice.h"
#include "MethodTable.h"
#include "PhoneFrontTypes.h"

namespace
{
const size_t LineOffsets[] = {2932, 3060}; // 29667 and later, and before
const size_t KindBeforeLine = 44;
const DWORD KindOfFirstPlace = 1;
const DWORD PlaceIncoming = 1;
const DWORD PlaceOther = 3;
const size_t MaximumLineInfo = 0x1000; // PhoneLinePublicInfo is 560 to 696 bytes

bool IsKnownLine(const GUID& id)
{
    static const auto getInfo = reinterpret_cast<HRESULT(STDAPICALLTYPE *)(const GUID *, void *)>(
        GetProcAddress(LoadWindowsModule(L"PhoneOm.dll"), "PhoneGetLinePublicInfo"));
    BYTE info[MaximumLineInfo] = {};
    return (getInfo != nullptr) && (id != GUID_NULL) && SUCCEEDED(getInfo(&id, info));
}
}

bool FindCallLine(const void *call, CallLine *line)
{
    for (const size_t offset : LineOffsets)
    {
        const BYTE *place = static_cast<const BYTE *>(call) + offset;
        memcpy(&line->Id, place, sizeof(line->Id));
        if (IsKnownLine(line->Id))
        {
            DWORD kind;
            memcpy(&kind, place - KindBeforeLine, sizeof(kind));
            line->Kind = (kind == KindOfFirstPlace) ? PlaceOther : PlaceIncoming;
            return true;
        }
    }
    return false;
}
