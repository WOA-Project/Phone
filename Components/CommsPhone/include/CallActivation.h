/*++

Module Name:

    CallActivation.h

Abstract:

    Distinguish the launch arguments of the phone app from its protocol
    paths. The desktop call window passes its Add Call query by protocol.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once

#include <initializer_list>
#include <string>

namespace CallsApp
{

enum class ProtocolAction
{
    Unhandled,
    Settings,
    EditBeforeCall,
    PhoneLink,
    AddCall
};

//
// The launch command is a prefix. Pass the entire remainder to the
// argument decoder, including any leading question mark.
//
inline size_t
PromptPrefixLength(std::wstring const &text)
{
    for (auto prefix : {L"PromptBeforeCall", L"EditBeforeCall"})
    {
        const auto length = std::char_traits<wchar_t>::length(prefix);
        if (text.compare(0, length, prefix) == 0)
        {
            return length;
        }
    }

    return 0;
}

//
// GetAddCallArguments supplies one pivot and, when available, the line
// of the current call. The app decodes the line as a GUID before use.
//
inline bool
IsAddCallQuery(std::wstring const &query)
{
    if (query == L"?InitialPivotId=0")
    {
        return true;
    }

    constexpr wchar_t prefix[] = L"?LineId=";
    constexpr size_t length = sizeof(prefix) / sizeof(prefix[0]) - 1;
    if (query.compare(0, length, prefix) != 0)
    {
        return false;
    }

    const auto separator = query.find(L'&', length);
    return separator != std::wstring::npos && separator > length &&
           query.compare(separator, std::wstring::npos, L"&InitialPivotId=0") == 0;
}

//
// The original protocol handler compares the URI scheme and the complete
// path with WindowsCompareStringOrdinal. A launch prefix is not a path.
//
inline ProtocolAction
RouteProtocol(std::wstring const &scheme,
              std::wstring const &path,
              std::wstring const &query)
{
    if (scheme == L"tel" || scheme == L"callto")
    {
        return ProtocolAction::PhoneLink;
    }

    if (scheme != L"ms-call")
    {
        return ProtocolAction::Unhandled;
    }

    if (path == L"settings")
    {
        return ProtocolAction::Settings;
    }

    if (path == L"EditBeforeCall")
    {
        return ProtocolAction::EditBeforeCall;
    }

    if (path.empty() && IsAddCallQuery(query))
    {
        return ProtocolAction::AddCall;
    }

    return ProtocolAction::Unhandled;
}

} // namespace CallsApp
