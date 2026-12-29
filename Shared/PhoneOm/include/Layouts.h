/*++

Module Name:

    Layouts.h

Abstract:

    The structures of build 19564 and how those of later Windows builds are converted to them.

Environment:

    User mode, ARM64

--*/

#pragma once

#include <windows.h>
#include <string.h>

constexpr size_t OutputBufferSize = 8192;

constexpr BYTE UntouchedByte = 0xCD;

constexpr size_t LineInfoSize = 1756, ServiceInfoSize = 316, CallInfoSize = 6596;

//
// Structures come back in a larger buffer, so the number of bytes the inbox DLL writes shows which
// layout it has.
//
struct OutputBuffer
{
    alignas(8) BYTE bytes[OutputBufferSize];

    OutputBuffer()
    {
        memset(bytes, UntouchedByte, sizeof(bytes));
    }

    bool
    EndsAt(size_t size) const
    {
        for (size_t i = size; i < size + 64; i++)
        {
            if (bytes[i] != UntouchedByte)
            {
                return false;
            }
        }
        for (size_t i = size - 4; i < size; i++)
        {
            if (bytes[i] != UntouchedByte)
            {
                return true;
            }
        }
        return false;
    }
};

struct FieldMove
{
    WORD to, from, size;
};

template <size_t N>
bool
ConvertNewLayout(const OutputBuffer &source,
                 void *target,
                 size_t oldSize,
                 size_t newSize,
                 const FieldMove (&moves)[N])
{
    if (!source.EndsAt(newSize))
    {
        return false;
    }
    memset(target, 0, oldSize);
    for (const FieldMove &move : moves)
    {
        memcpy(static_cast<BYTE *>(target) + move.to, source.bytes + move.from, move.size);
    }
    return true;
}

template <size_t N>
HRESULT
ConvertLayout(const OutputBuffer &source,
              void *target,
              size_t oldSize,
              size_t newSize,
              const FieldMove (&moves)[N])
{
    if (source.EndsAt(oldSize))
    {
        memcpy(target, source.bytes, oldSize);
        return S_OK;
    }
    return ConvertNewLayout(source, target, oldSize, newSize, moves)
               ? S_OK
               : HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH); // a layout this file does not know
}

//
// Offsets come from the RPC type tables of both PhoneOm versions; the meaning of the fields from
// the code that fills them in the PhoneService versions. Fields without a source stay zero or come
// from the channel.
//
const FieldMove LineInfoMoves[] = {
    {0, 0, 128},     {256, 128, 16},   {416, 144, 520}, {936, 664, 520},
    {1456, 1184, 4}, {1460, 1188, 16}, {1476, 1204, 4}, {1480, 1208, 256},
    //
    // gone: 128 voicemail number, 272 voicemail count, 276/280 call forwarding, 408/412 visual
    // voicemail, 1736..1752
    //
};

const FieldMove MiddleLineInfoMoves[] = // 26100.1: only the voicemail fields are gone
    {
        {0, 0, 128},
        {256, 128, 16},
        {276, 144, 132},
        {416, 276, 1340},
};

const FieldMove ServiceInfoMoves[] = {
    {0, 0, 288},
    {292, 288, 24}, // gone: the value at 288
};

const FieldMove CallCountMoves[] = {
    {0, 0, 32},
    {36, 32, 12}, // gone: the count at 32
};

const FieldMove CallInfoMoves[] = {
    {0, 0, 864},       {992, 864, 160},   {1152, 1024, 160}, {1312, 1184, 80},  {1392, 1264, 520},
    {1912, 1784, 520}, {2432, 2304, 12},  {2444, 2316, 12},  {2456, 2328, 4},   {2460, 2332, 520},
    {2980, 2852, 32},  {3012, 2884, 16},  {3032, 2904, 12},
    {3044, 2916, 4},   {3052, 2924, 4},   {3056, 2928, 4},
    {3060, 2932, 16},  {3084, 2952, 160}, {3244, 3112, 4},   {3252, 3116, 4},   {3256, 3120, 262},
    {3518, 3382, 256}, {3776, 3640, 4},   {3780, 3644, 4},   {3812, 3648, 20},  {3832, 3668, 4},
    {3836, 3672, 4},   {3840, 3676, 4},   {3844, 3680, 256}, {4100, 3936, 256}, {4356, 4192, 200},
    {4556, 4392, 160}, {4716, 4552, 256}, {4972, 4808, 4},   {4976, 4812, 262}, {5240, 5076, 4},
    {5244, 5080, 4},   {5252, 5084, 512}, {5780, 5600, 4},   {5784, 5604, 514},
    //
    // ConvertCall translates the available verbs at 3028 separately.
    // The reduced record omits 864, 3048, 3080 and several other values.
    //
};

struct LineInfo
{
    alignas(8) BYTE Bytes[LineInfoSize + 4];

    int
    At(size_t offset) const
    {
        return *reinterpret_cast<const int *>(Bytes + offset);
    }

    const WCHAR *
    Text(size_t offset) const
    {
        return reinterpret_cast<const WCHAR *>(Bytes + offset);
    }
};

typedef LineInfo ServiceInfo; // smaller

//
// From 22000 on, up to the reduced service, the structure only has one more value at its end.
//
const size_t LongCallInfoSize = CallInfoSize + 4;
