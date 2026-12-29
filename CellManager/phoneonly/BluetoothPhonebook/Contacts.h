/*++

Module Name:

    Contacts.h

Abstract:

    Supplies resolved contact aggregates to the phone book session. The
    selection uses only the rows held in memory.

--*/

#pragma once

#include "Session.h"
#include "Stub.h"

namespace phonebook
{
struct ContactRow
{
    StubContact card;

    //
    // Search fields from the individual contacts that formed this aggregate.
    // These can make the aggregate match but never appear in the rendered card.
    //
    std::vector<std::string> names;
    std::vector<std::string> numbers;
    std::string displayName;    // Optional [DisplayName] sort key if different from FN.
};

class ContactBook final : public Contacts
{
public:
    explicit ContactBook(std::uint64_t user) noexcept :
        m_user(user)
    {
    }

    //
    // Supply only resolved name and cell for the owner and optional assistant.
    // If the assistant lacks either field the extra entry is absent.
    //
    StubContact owner;
    StubContact assistant;
    std::vector<ContactRow> rows;

    //
    // One immutable selection per query. Name / Card take zero-based indices.
    // Consent and ticket lifetime checks belong to Session.
    //
    std::unique_ptr<Snapshot> Open(Ticket identity, bool photos, const Request& query) override;

private:
    const std::uint64_t m_user;
};
}
