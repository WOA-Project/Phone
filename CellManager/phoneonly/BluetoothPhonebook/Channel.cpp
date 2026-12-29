/*++

Module Name:

    Channel.cpp

Abstract:

    Receives OBEX requests from an authenticated stream and waits for
    the user's decision before passing requests to the phonebook session.

--*/

#include "Channel.h"
#include <algorithm>

namespace phonebook
{
Channel::Channel(std::uint64_t user, Contacts& contacts, Choices& choices) noexcept :
    m_user(user),
    m_contacts(contacts),
    m_choices(choices)
{
}

//
// The listener in build 19041.1 (2AB48, 2ABA8) requires authentication
// and encryption. AcceptRfcommConnection (27760) checks pairing separately.
//
bool Channel::Valid(Link link) const noexcept
{
    return m_user && link.user == m_user && link.device && link.paired &&
           link.authenticated && link.encrypted;
}

std::uint32_t Channel::Open(Link link, bool listener) noexcept
{
    if (m_busy || m_id || !Valid(link) || m_next == UINT32_MAX)
    {
        return 0;
    }

    m_device = link.device;
    m_listener = listener;

    //
    // CObexServerSession::AddClientConnection (19790) assigns the ID locally.
    //
    m_id = ++m_next;
    return m_id;
}

void Channel::Reset() noexcept
{
    m_id = 0;
    m_waiting = false;
    m_device = 0;
    m_listener = false;
    m_input.clear();
    m_session.reset();
}

void Channel::Close(std::uint32_t id) noexcept
{
    if (!id || id != m_id)
    {
        return;
    }

    //
    // Snapshot destruction may call back into the owner. Block Open for
    // the whole teardown even when Close came directly from the transport.
    //
    const bool outer = !m_busy;
    m_busy = true;
    m_id = 0;
    m_consent.Stop();

    if (m_session)
    {
        m_session->Stop();
    }

    if (outer)
    {
        Reset();
        m_busy = false;
    }
}

void Channel::SignOut() noexcept
{
    m_user = 0;
    Close(m_id);
    m_consent.Stop();
}

Delivery Channel::Reject(Status status)
{
    Delivery response;
    response.output = {static_cast<std::uint8_t>(status), 0, 3};
    response.close = true;

    return response;
}

//
// Ignore completions from a previous connection. Close the current one
// if its authenticated identity changes while an operation is pending.
//
template <class Work>
Delivery Channel::Guard(std::uint32_t id, Link link, Work work)
{
    if (!id || id != m_id || m_busy)
    {
        return {};
    }

    if (!Valid(link) || link.device != m_device)
    {
        Close(id);
        return Reject(Status::Forbidden);
    }

    m_busy = true;
    Delivery result;

    try
    {
        result = work();
        if (!m_id)
        {
            //
            // The provider closed the connection or signed out during the call.
            //
            result.output.clear();
            result.prompt = {};
            result.close = true;
        }
    }
    catch (...)
    {
        Close(id);
        Reset();
        m_busy = false;
        throw;
    }

    if (result.close)
    {
        Reset();
    }

    m_busy = false;

    return result;
}

//
// Reset an unanswered choice before issuing a new prompt. The reset
// and the prompt have separate request numbers.
//
Delivery Channel::Complete(Reply reply, std::uint64_t nowMs)
{
    if (reply.result == Result::Recording && reply.save)
    {
        const auto staged = m_choices.Stage(reply.ticket, reply.choice);
        if (!m_id)
        {
            return {};
        }

        reply = m_consent.Commit(
            reply.ticket, nowMs, staged, staged,
            [this](Ticket destination, Choice choice) noexcept
            {
                m_choices.Publish(destination, choice);
            });
    }

    if (reply.result == Result::Ignored)
    {
        return {};
    }

    Delivery response;

    if (reply.result == Result::Pending)
    {
        m_waiting = true;
        response.prompt = reply;

        return response;
    }

    if (reply.result != Result::Approved && reply.result != Result::Empty)
    {
        return Reject(Status::Forbidden);
    }

    m_waiting = false;
    m_session.emplace(m_consent, reply.ticket, m_id, m_contacts);
    response.output = m_session->Exchange(m_input);
    m_input.clear();
    response.close = !m_session->Connected();

    return response;
}

Delivery Channel::Process(std::uint64_t nowMs)
{
    if (!m_session)
    {
        //
        // Validate CONNECT, its service and its binding before reading the
        // stored choice or prompting the user.
        //
        Request request;
        const auto status = ParseRequest(m_input.data(), m_input.size(), request);
        if (status != Status::Ok)
        {
            return Reject(status);
        }

        if (request.operation != Operation::Connect || request.hasConnection)
        {
            return Reject(Status::BadRequest);
        }

        Choice value{};
        const bool ok = m_choices.Read(m_user, m_device, value);
        if (!m_id)
        {
            return {};
        }

        return Complete(m_consent.Begin(m_user, m_device, nowMs, true, m_listener, value, ok), nowMs);
    }

    Delivery result;
    result.output = m_session->Exchange(m_input);
    m_input.clear();
    result.close = !m_session->Connected();

    return result;
}

Delivery Channel::Receive(std::uint32_t id, Link link, const std::uint8_t *data,
                          std::size_t length, std::uint64_t nowMs)
{
    return Guard(id, link, [&]() -> Delivery
    {
        if (m_waiting || !length)
        {
            return {};
        }

        if (!data)
        {
            return Reject(Status::BadRequest);
        }

        std::size_t consumed = 0;

        //
        // The socket delivers a stream. Bound the partial frame before any
        // allocation based on the advertised length, and never consume ahead.
        //
        const auto take = [&](std::size_t goal)
        {
            const auto count = (std::min)(goal - m_input.size(), length - consumed);
            m_input.insert(m_input.end(), data + consumed, data + consumed + count);
            consumed += count;
        };

        if (m_input.size() < 3)
        {
            take(3);
        }

        Delivery result;
        if (m_input.size() >= 3)
        {
            const auto size = (std::size_t{m_input[1]} << 8) | m_input[2];

            if (size < 3 || size > ReceiveLimit)
            {
                result = Reject(Status::BadRequest);
            }
            else
            {
                take(size);
                if (m_input.size() == size)
                {
                    result = Process(nowMs);
                }
            }
        }

        result.consumed = consumed;

        return result;
    });
}

Delivery Channel::Answer(std::uint32_t id, Link link, Ticket ticket, std::uint64_t nowMs,
                         Action action, bool photos)
{
    return Guard(id, link, [&]() -> Delivery
    {
        if (!m_waiting)
        {
            return {};
        }

        return Complete(m_consent.Respond(ticket, nowMs, action, photos), nowMs);
    });
}

Delivery Channel::Poll(std::uint32_t id, Link link, std::uint64_t nowMs)
{
    return Guard(id, link, [&]() -> Delivery
    {
        if (!m_waiting || m_consent.Poll(nowMs).result != Result::Refused)
        {
            return {};
        }

        return Reject(Status::Forbidden);
    });
}
}
