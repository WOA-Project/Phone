/*++

Module Name:

    Channel.h

Abstract:

    A phonebook connection for a single user. The host supplies the link
    state and the choice recorded for the device. Calls are serialized.

--*/

#pragma once

#include "Session.h"
#include <optional>

namespace phonebook
{
struct Link
{
    std::uint64_t user = 0;
    std::uint64_t device = 0;
    bool paired = false;
    bool authenticated = false;
    bool encrypted = false;
};

struct Choices
{
    virtual ~Choices() = default;
    virtual bool Read(std::uint64_t user, std::uint64_t device, Choice& value) noexcept = 0;

    //
    // Stage both required fields together in memory. Publish must be a synchronous
    // no-fail operation without callbacks. A cancelled proposal is never published.
    //
    virtual bool Stage(Ticket ticket, Choice value) noexcept = 0;
    virtual void Publish(Ticket ticket, Choice value) noexcept = 0;
};

struct Delivery
{
    std::size_t consumed = 0;
    Reply prompt{};
    Bytes output;
    bool close = false;
};

class Channel final
{
public:
    Channel(std::uint64_t user, Contacts& contacts, Choices& choices) noexcept;

    ~Channel()
    {
        SignOut();
    }

    //
    // Returns a unique nonzero connection ID, or zero if the link is
    // invalid or the channel is already in use.
    //
    std::uint32_t Open(Link link, bool listener) noexcept;

    //
    // Consumes at most one frame. Keep the remaining bytes until the
    // response is handled and pause reads while a prompt is pending.
    // A zero length does nothing. Call Close on EOF, read cancellation
    // or an idle timeout.
    //
    Delivery Receive(std::uint32_t id, Link link, const std::uint8_t *data,
                     std::size_t length, std::uint64_t nowMs);

    Delivery Answer(std::uint32_t id, Link link, Ticket ticket, std::uint64_t nowMs,
                    Action action, bool photos = false);

    Delivery Poll(std::uint32_t id, Link link, std::uint64_t nowMs);

    void Close(std::uint32_t id) noexcept;
    void SignOut() noexcept;

private:
    template <class Work>
    Delivery Guard(std::uint32_t id, Link link, Work work);

    bool Valid(Link link) const noexcept;
    Delivery Complete(Reply reply, std::uint64_t nowMs);
    Delivery Process(std::uint64_t nowMs);
    Delivery Reject(Status status);
    void Reset() noexcept;

    std::uint64_t m_user;
    Contacts& m_contacts;
    Choices& m_choices;
    Consent m_consent;

    std::uint32_t m_next = 0;
    std::uint32_t m_id = 0;
    std::uint64_t m_device = 0;
    bool m_listener = false;
    bool m_waiting = false;
    bool m_busy = false;

    Bytes m_input;
    std::optional<Session> m_session;
};
}
