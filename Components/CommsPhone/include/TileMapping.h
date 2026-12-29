/*++

Module Name:

    TileMapping.h

Abstract:

    Resolve a phone launch against the original per-tile line lists.
    No application settings or phone services are opened here.

Environment:

    Windows Runtime app, ARM64 (C++/CX), and offline native tests.

--*/

#pragma once

#include <Windows.h>
#include <combaseapi.h>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace CallsApp
{
namespace Tiles
{

constexpr wchar_t Primary[] = L"PrimaryBaseTile";
constexpr wchar_t Secondary[] = L"Sim2PrimaryTile";
constexpr wchar_t Containers[] = L"TileContainers";
constexpr wchar_t LineIds[] = L"LineIds";

using Lines = std::vector<GUID>;

struct Mapping
{
    Lines primary;
    Lines secondary;
};

inline bool
Contains(Lines const &ids,
         GUID const &line)
{
    for (auto const &id : ids)
    {
        if (IsEqualGUID(id, line))
        {
            return true;
        }
    }

    return false;
}

inline wchar_t const *
GetTileIdFromLineId(Mapping const &mapping,
                    GUID const &line)
{
    //
    // CallsCore 44BF0 searches the primary list first. A linked line
    // can appear in both lists.
    //
    if (Contains(mapping.primary, line))
    {
        return Primary;
    }

    return Contains(mapping.secondary, line) ? Secondary : Primary;
}

inline std::wstring
ResolveLaunchTile(Mapping const &mapping,
                  std::wstring const &tile,
                  GUID const *line)
{
    if (tile != L"App")
    {
        return tile;
    }

    return line ? GetTileIdFromLineId(mapping, *line) : Primary;
}

/*++

Routine Description:

    Build both lists from the same complete line snapshot. The original
    notification manager uses the SIM slot index even if the enumeration
    order is different. Linking does not remove slot one from the second
    tile's saved list.

--*/

template <typename LineType>
Mapping
BuildMapping(std::vector<LineType> const &lines,
             bool linked)
{
    Mapping mapping;

    for (auto const &line : lines)
    {
        if (!line.cellular)
        {
            continue;
        }

        if (linked || line.slot == 0)
        {
            mapping.primary.push_back(line.id);
        }

        if (line.slot == 1)
        {
            mapping.secondary.push_back(line.id);
        }
    }

    return mapping;
}

enum class Update
{
    Initialize,
    LinkChanged,
    LinesChanged
};

inline bool
ShouldRebuild(Mapping const &mapping,
              Update reason)
{
    return reason != Update::Initialize || mapping.primary.empty();
}

inline bool
SameMapping(Mapping const &a,
            Mapping const &b)
{
    return std::is_permutation(a.primary.begin(), a.primary.end(),
                               b.primary.begin(), b.primary.end()) &&
           std::is_permutation(a.secondary.begin(), a.secondary.end(),
                               b.secondary.begin(), b.secondary.end());
}

//
// The settings store has no transaction covering two child containers.
// Check the watcher before each write and after the pair, and restore
// only changes still owned by this attempt.
//
template <typename Change, typename Validator>
bool
SavePair(Change &primary,
         Change &secondary,
         Validator const &stable)
{
    if (!stable() || !primary.Write())
    {
        return false;
    }

    if (!stable() || !secondary.Write())
    {
        primary.Restore();
        return false;
    }

    if (!stable())
    {
        secondary.Restore();
        primary.Restore();
        return false;
    }

    return true;
}

//
// The stored JSON elements have the braced form emitted by StringFromCLSID.
// StringFromGUID2 produces the same text in a caller-supplied buffer.
//
inline bool
EncodeLineId(GUID const &id,
             std::wstring &text)
{
    wchar_t buffer[39];

    if (StringFromGUID2(id, buffer, 39) != 39)
    {
        return false;
    }

    text.assign(buffer, 38);
    return true;
}

inline bool
DecodeLineId(std::wstring const &text,
             GUID &id)
{
    if (text.size() != 38 || text.front() != L'{' || text.back() != L'}')
    {
        return false;
    }

    GUID value{};
    if (FAILED(IIDFromString(text.c_str(), &value)))
    {
        return false;
    }

    id = value;
    return true;
}

} // namespace Tiles
} // namespace CallsApp
