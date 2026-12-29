/*++

Module Name:

    CallVerbs.h

Abstract:

    Restore the available call verbs in a PH_CALL_INFO record for a
    client of the earlier PhoneOm. The service has applied its policy
    already. Only move actions the reduced service can represent.

Environment:

    User mode, ARM64

--*/

#pragma once

#include <windows.h>
#include <string.h>

namespace PhoneRecords
{
constexpr size_t ReducedVerbOffset = 2900;
constexpr size_t OriginalVerbOffset = 3028;

/*++

Routine Description:

    The provider conversion retains Dial through Swap. It removes
    Private and Conference before moving Flash through bit 13 down
    by two. Leave those two verbs clear on the way back.

--*/

constexpr DWORD
OriginalCallVerbs(DWORD reduced)
{
    constexpr DWORD ThroughSwap = 0x003F;
    constexpr DWORD FromFlash = 0x0FC0;

    return (reduced & ThroughSwap) | ((reduced & FromFlash) << 2);
}

inline void
RestoreCallVerbs(const BYTE *source,
                 BYTE *call)
{
    DWORD verbs;

    memcpy(&verbs, source + ReducedVerbOffset, sizeof(verbs));
    verbs = OriginalCallVerbs(verbs);
    memcpy(call + OriginalVerbOffset, &verbs, sizeof(verbs));
}
} // namespace PhoneRecords
