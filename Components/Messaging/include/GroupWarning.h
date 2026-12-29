/*++

Module Name:

    GroupWarning.h

Abstract:

    Select the original group text warning for a Messaging send request.
    The caller supplies the selected transport's configuration and state.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <vector>

namespace Microsoft::Apps::Messaging::GroupWarning
{

inline constexpr wchar_t ConfigurationKey[] = L"MmsGroupTextWarningRequired";
inline constexpr wchar_t SettingKey[] = L"GroupTextWarningShown";
inline constexpr bool DefaultRequired = false;

//
// The native manager accepts the two fixed phone IDs separately. For
// other IDs it reads the decimal prefix of the UTF-8 transport name.
//
inline bool
InTextRange(char const *name)
{
    auto number = std::atoi(name);
    return number >= 101 && number <= 200;
}

/*++

Routine Description:

    The line manager counts each accepted text line. It appends RCS
    lines only when their transport has no line yet. HasMultiLine is
    recorded before the fallback and external lines are added.

--*/

inline bool
HasMultiLine(std::vector<std::wstring> text,
             std::vector<std::wstring> const &rcs)
{
    for (auto const &id : rcs)
    {
        if (std::find(text.begin(), text.end(), id) == text.end())
        {
            text.push_back(id);
        }
    }

    return text.size() > 1;
}

inline bool
Applies(std::size_t recipientCount,
        bool required)
{
    return recipientCount > 1 && required;
}

struct Dialog
{
    wchar_t const *title;
    wchar_t const *content;
    wchar_t const *send;
    wchar_t const *cancel;
};

/*++

Routine Description:

    Compose and reply use the same test. A non-null result means the
    caller records the warning for this transport before showing it.
    Canceling the message leaves that record in place.

--*/

inline Dialog const *
DialogFor(std::size_t recipientCount,
          bool required,
          bool shownForTransport,
          bool hasMultiLine)
{
    if (!Applies(recipientCount, required) || shownForTransport)
    {
        return nullptr;
    }

    static Dialog const single = {
        L"GroupTextWarning_Title",
        L"GroupTextWarning_MessageSingleSim",
        L"GroupTextWarning_SendButton",
        L"GroupTextWarning_CancelButton"
    };

    static Dialog const multiple = {
        L"GroupTextWarning_Title",
        L"GroupTextWarning_MessageMultiSim",
        L"GroupTextWarning_SendButton",
        L"GroupTextWarning_CancelButton"
    };

    return hasMultiLine ? &multiple : &single;
}

} // namespace Microsoft::Apps::Messaging::GroupWarning
