/*++

Module Name:

    Protocol.h

Abstract:

    Navigation arguments accepted from the two Messaging protocols.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once

#include <map>
#include <string>
#include <vector>

namespace Microsoft::Apps::Messaging
{
using Arguments = std::map<std::wstring, std::wstring>;

/*++

Routine Description:

    The application contract uses an underscore between addresses. Empty entries do not
    identify a participant. Keep the order supplied by the caller.

--*/

inline std::vector<std::wstring>
ProtocolAddresses(std::wstring const &text)
{
    std::vector<std::wstring> result;

    size_t start = 0;
    while (start < text.size())
    {
        auto end = text.find(L'_', start);
        if (end != start)
        {
            result.push_back(text.substr(start, end - start));
        }

        if (end == std::wstring::npos)
        {
            break;
        }

        start = end + 1;
    }

    return result;
}

/*++

Routine Description:

    ReadArguments supplies decoded values and lower case keys. The SMS link takes its recipients
    from the URI. The chat link takes them from its Addresses argument instead. Only the app's
    own activation path understands the conversation id in a notification.

--*/

inline Arguments
ProtocolArguments(std::wstring const &scheme,
                  std::wstring const &address,
                  Arguments const &query)
{
    Arguments result;

    auto copy = [&](wchar_t const *key)
    {
        auto found = query.find(key);
        if (found != query.end())
        {
            result.insert(*found);
        }
    };

    if (scheme == L"sms")
    {
        copy(L"body");
        result.emplace(L"addresses", address);
    }
    else if (scheme == L"ms-chat")
    {
        copy(L"transportid");
        copy(L"contactid");
        copy(L"addresses");
        copy(L"body");
        copy(L"messageid");
    }

    return result;
}
} // namespace Microsoft::Apps::Messaging
