/*++

Module Name:

    Convert.cpp

Abstract:

    Structure changes between the old providers and the later services. The offsets are those
    that PhoneLine::OnCallsChanged, CallInfo::UpdateCall and OnConfigurationChanged use.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "LineShim.h"

namespace
{
struct Field
{
    UINT64 Bit;
    WORD From, To, Size;
};

/*++

Routine Description:

    Translate the provider's available call verbs for the reduced phone
    service. Private and Conference were removed between Swap and Flash.
    The service has no corresponding verbs above the old bit 13.

--*/

constexpr DWORD
ReducedCallVerbs(DWORD verbs)
{
    constexpr DWORD ThroughSwap = 0x003F;
    constexpr DWORD FromFlash = 0x3F00;

    return (verbs & ThroughSwap) | ((verbs & FromFlash) >> 2);
}

//
// Removing the conference id moved the block at offset 20 down by four.
// Its first word contains the available verbs. Bytes 24-2523 are unchanged.
//
const Field callFields[] = {
    {0x20000000, 2532, 2520, 4},       {0x20000000000, 2536, 2524, 4},
    {0x80000000, 2568, 2528, 4},       {0x80000000000, 2572, 2532, 4},
    {0x200000000000, 2580, 2536, 512}, {0x1000000000000, 3096, 3048, 4},
    {0x800000000000, 3100, 3052, 514},
};

//
// Bits of the moved block that the new service reads.
//
const UINT64 callBlockBits = 0x2 | 0x4 | 0x8 | 0x10 | 0x20 | 0x40 | 0x80 | 0x100 | 0x200 | 0x400 |
                             0x800 | 0x1000 | 0x2000 | 0x4000 | 0x8000 | 0x10000 | 0x20000 |
                             0x40000 | 0x80000 | 0x100000 | 0x200000 | 0x40000000000;

const Field configFields[] = {
    {0x00001, 4, 4, 128},        {0x00020, 132, 132, 520},    {0x00002, 652, 652, 4},
    {0x00040, 656, 656, 520},    {0x00008, 1308, 1176, 4},    {0x00080, 1312, 1180, 256},
    {0x00100, 1568, 1436, 4},    {0x00200, 1572, 1440, 4},    {0x00400, 1576, 1444, 1024},
    {0x00800, 2600, 2468, 4},    {0x04000, 2740, 2472, 4},    {0x08000, 2744, 2476, 264},
    {0x10000, 3008, 2740, 4},    {0x20000, 3012, 2744, 1024}, {0x40000, 4036, 3768, 4},
    {0x80000, 4040, 3772, 1024},
};

//
// The middle layout lost only the text at 2604.
//
const Field middleConfigFields[] = {
    {0x00001, 4, 4, 128},       {0x00020, 132, 132, 520},    {0x00002, 652, 652, 4},
    {0x00040, 656, 656, 520},   {0x00004, 1176, 1176, 4},    {0x00010, 1180, 1180, 128},
    {0x00008, 1308, 1308, 4},   {0x00080, 1312, 1312, 256},  {0x00100, 1568, 1568, 4},
    {0x00200, 1572, 1572, 4},   {0x00400, 1576, 1576, 1024}, {0x00800, 2600, 2600, 4},
    {0x02000, 2732, 2604, 4},   {0x100000, 2736, 2608, 4},   {0x04000, 2740, 2612, 4},
    {0x08000, 2744, 2616, 264}, {0x10000, 3008, 2880, 4},    {0x20000, 3012, 2884, 1024},
    {0x40000, 4036, 3908, 4},   {0x80000, 4040, 3912, 1024},
};

template <class To,
          size_t N>
void
ConvertConfig(const Field (&fields)[N],
              const OldLineConfig &from,
              To &to)
{
    ZeroMemory(&to, sizeof(to));
    DWORD mask = *reinterpret_cast<const DWORD *>(from.Data), result = 0;
    for (const Field &field : fields)
    {
        if (!(mask & field.Bit))
        {
            continue;
        }
        CopyMemory(to.Data + field.To, from.Data + field.From, field.Size);
        result |= static_cast<DWORD>(field.Bit);
    }
    *reinterpret_cast<DWORD *>(to.Data) = result;
}
} // namespace

/*++

Routine Description:

    The middle layout only gained a device list behind the old structure.

--*/

void
ConvertCallUpdate(const OldCallUpdate &from,
                  MidCallUpdate &to)
{
    ZeroMemory(&to, sizeof(to));
    CopyMemory(to.Data, from.Data, sizeof(from.Data));
    *reinterpret_cast<UINT64 *>(to.Data + 8) &= ~0x8000000000000ull;
}

void
ConvertCallUpdate(const OldCallUpdate &from,
                  NewCallUpdate &to)
{
    ZeroMemory(&to, sizeof(to));
    UINT64 mask = *reinterpret_cast<const UINT64 *>(from.Data + 8);
    UINT64 result = mask & callBlockBits;

    CopyMemory(to.Data, from.Data, 4); // call id

    if (mask & 0x2)
    {
        DWORD verbs;

        CopyMemory(&verbs, from.Data + 20, sizeof(verbs));
        verbs = ReducedCallVerbs(verbs);
        CopyMemory(to.Data + 16, &verbs, sizeof(verbs));
    }

    CopyMemory(to.Data + 20, from.Data + 24, 2500);

    for (const Field &field : callFields)
    {
        if (!(mask & field.Bit))
        {
            continue;
        }
        CopyMemory(to.Data + field.To, from.Data + field.From, field.Size);
        result |= field.Bit;
    }
    *reinterpret_cast<UINT64 *>(to.Data + 8) = result;
}

void
ConvertLineConfig(const OldLineConfig &from,
                  MidLineConfig &to)
{
    ConvertConfig(middleConfigFields, from, to);
}

void
ConvertLineConfig(const OldLineConfig &from,
                  NewLineConfig &to)
{
    ConvertConfig(configFields, from, to);
}
