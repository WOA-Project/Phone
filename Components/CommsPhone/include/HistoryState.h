/*++

Module Name:

    HistoryState.h

Abstract:

    Command availability and Back handling for the call history page.

Environment:

    Windows Runtime app, ARM64 (C++/CX), and offline native tests.

--*/

#pragma once

#include <string>

namespace CallsApp
{

inline bool
IsPrimaryHistoryTile(std::wstring const &tile)
{
    //
    // The manifest entry point opens the primary tile when there is no
    // secondary tile mapping. Explicit tile IDs pass through unchanged.
    //
    return tile == L"App" || tile == L"PrimaryBaseTile";
}

inline bool
IncludeHistorySource(bool allLines,
                     bool includeApplications,
                     bool application,
                     bool sameLine)
{
    if (allLines)
    {
        return true;
    }

    return application ? includeApplications : sameLine;
}

enum class HistoryBackAction
{
    None,
    EndSearch,
    EndSelection
};

inline HistoryBackAction
HistoryBack(bool filtering,
            bool selecting)
{
    if (filtering)
    {
        return HistoryBackAction::EndSearch;
    }

    return selecting ? HistoryBackAction::EndSelection : HistoryBackAction::None;
}

struct HistoryCommands
{
    bool search;
    bool select;
    bool searchContacts;
};

inline HistoryCommands
GetHistoryCommands(bool filtering,
                   bool selecting,
                   bool empty)
{
    return {!empty, !selecting && !empty && !filtering, filtering && empty};
}

} // namespace CallsApp
