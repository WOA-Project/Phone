/*++

Module Name:

    ProtocolRoute.h

Abstract:

    The order of the app contract arguments and the page for a contact.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once

#include "Protocol.h"

#include <utility>

namespace Microsoft::Apps::Messaging
{
enum class ProtocolRoute
{
    Message,
    Contact,
    Addresses,
    List
};

//
// The presence of an argument decides the route, even when the value is empty.
// In particular, a missing contact must never fall through to Addresses.
//
inline ProtocolRoute
RouteForArguments(Arguments const &arguments)
{
    if (arguments.count(L"messageid"))
    {
        return ProtocolRoute::Message;
    }

    if (arguments.count(L"contactid"))
    {
        return ProtocolRoute::Contact;
    }

    if (arguments.count(L"addresses") || arguments.count(L"body"))
    {
        return ProtocolRoute::Addresses;
    }

    return ProtocolRoute::List;
}

enum class ContactPage
{
    Chat,
    Compose,
    ContactAddresses,
    Conversation
};

inline ContactPage
PageForContact(bool found,
               bool hasConversation,
               bool textLine,
               size_t phoneCount)
{
    if (!found)
    {
        return ContactPage::Conversation;
    }

    if (hasConversation)
    {
        return ContactPage::Chat;
    }

    if (textLine && phoneCount > 1)
    {
        return ContactPage::ContactAddresses;
    }

    return ContactPage::Compose;
}

//
// The reply box can already contain a draft or an edit made while the chat was
// loading. IsEmpty discounts whitespace, so also check the untrimmed text.
//
inline bool
UseProtocolBody(std::wstring const &body,
                bool hasDraft,
                bool boxEmpty,
                std::wstring const &text)
{
    return !body.empty() && !hasDraft && boxEmpty && text.empty();
}

//
// The phone reads ten messages at a time while looking for a specific
// message. A match ends the search even if the item is filtered from the
// list. The reader must also advance before we request another batch.
//
inline constexpr unsigned MessageSearchBatchSize = 10;

template <typename Item>
inline bool
AppendMessageBatch(std::wstring const &searchMessageId,
                   std::vector<Item> &messages,
                   std::vector<Item> batch)
{
    if (batch.empty() || (!messages.empty() && batch.back().id == messages.back().id))
    {
        return false;
    }

    bool more = !searchMessageId.empty() && batch.size() >= MessageSearchBatchSize &&
                !batch.back().id.empty();
    if (more)
    {
        for (auto const &message : batch)
        {
            if (message.id == searchMessageId)
            {
                more = false;
                break;
            }
        }
    }

    if (messages.empty())
    {
        messages = std::move(batch);
    }
    else
    {
        for (auto &message : batch)
        {
            messages.push_back(std::move(message));
        }
    }

    return more;
}

//
// The store supplies a contact id only for a thread keyed by contact. A matching
// phone number or display name alone cannot identify such a thread.
//
inline bool
MatchesContactThread(std::wstring const &contact,
                     std::wstring const &threadContact,
                     std::wstring const &conversation,
                     bool hidden)
{
    return !hidden && !conversation.empty() && !contact.empty() && contact == threadContact;
}

//
// The store resolves the participant key. A second read confirms that
// the same conversation still exists, with that kind of threading.
//
inline bool
MatchesParticipantThread(std::wstring const &candidate,
                         std::wstring const &conversation,
                         bool participants,
                         bool hidden)
{
    return participants && !hidden && !candidate.empty() && candidate == conversation;
}

//
// A line chosen in the window takes precedence over an arriving lookup. A known
// TransportId supplies the initial line before the usual most recent message rule.
//
template <typename Messages,
          typename Available>
inline std::wstring
InitialChatLine(std::wstring const &selected,
                std::wstring const &transport,
                Messages const &messages,
                Available available)
{
    if (!selected.empty() && available(selected))
    {
        return selected;
    }

    if (!transport.empty() && available(transport))
    {
        return transport;
    }

    for (auto const &message : messages)
    {
        if (!message.line.empty() && available(message.line))
        {
            return message.line;
        }
    }

    return {};
}
} // namespace Microsoft::Apps::Messaging
