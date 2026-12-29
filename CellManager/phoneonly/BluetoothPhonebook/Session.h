/*++

Module Name:

    Session.h

Abstract:

    An in-memory phonebook session and its read-only view of the user's
    contacts. The caller serializes requests and supplies the transport
    and the contact provider.

--*/

#pragma once

#include "Consent.h"
#include "Folders.h"
#include "Request.h"
#include <memory>

namespace phonebook
{
//
// Handles address the complete snapshot, independent of the requested page.
//
struct Snapshot
{
    virtual ~Snapshot() = default;
    virtual std::size_t Size() const noexcept = 0;

    virtual std::size_t FirstHandle() const noexcept
    {
        return 0;
    }

    virtual std::string Name(std::size_t index) const = 0;
    virtual std::string Card(std::size_t index, std::uint64_t filter, bool version30) const = 0;
};

struct Contacts
{
    virtual ~Contacts() = default;

    //
    // Query only the user's contact repository. The source must honor the photo
    // restriction even when it caches or prepares records ahead of the encoder.
    //
    virtual std::unique_ptr<Snapshot> Open(Ticket identity, bool photos, const Request& query) = 0;
};

//
// One instance per accepted transport. The consent authority and provider must
// outlive the session. A ticket can open at most one session on that authority.
// Stop on loss of pairing, sign-out or withdrawal of consent, before any more I/O.
//
class Session final
{
public:
    Session(Consent& consent, Ticket ticket, std::uint32_t connection, Contacts& contacts,
            std::uint16_t limit = 0) noexcept;

    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    Bytes Exchange(const Bytes& packet);
    void Stop() noexcept;
    bool Connected() const noexcept;

private:
    Bytes Dispatch(const Request& request);
    Bytes Pull(const Request& request);
    Bytes Next();
    Bytes Fail(Status status);
    void Flush() noexcept;
    bool Fetch();
    bool Current() const noexcept;

    Consent& m_consent;
    const Ticket m_ticket;
    const std::uint32_t m_connection;
    Contacts& m_contacts;
    const std::uint16_t m_limit;

    bool m_connected = false;
    bool m_stopped = false;
    bool m_busy = false;
    bool m_empty = true;
    bool m_photos = false;
    std::size_t m_capacity = 0;

    Folders m_folders{};
    std::unique_ptr<Snapshot> m_snapshot;
    Request m_query{};
    std::size_t m_total = 0;
    std::size_t m_first = 0;

    //
    // Packetizer state. Never stage a whole phonebook to answer one GET.
    //
    enum class Part
    {
        Idle,
        Head,
        Records,
        Done
    };

    Part m_part = Part::Idle;
    bool m_listing = false;
    bool m_version30 = false;
    std::uint64_t m_filter = 0;
    std::size_t m_index = 0;
    std::size_t m_left = 0;
    std::string m_item;
    std::size_t m_cursor = 0;
};
}
