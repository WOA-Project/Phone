/*++

Module Name:

    Session.cpp

Abstract:

    Handles OBEX requests for the contact repository and divides the
    responses into packets as in the build 19041 phonebook server.

--*/

#include "Session.h"
#include "Listing.h"
#include <algorithm>
#include <new>
#include <stdexcept>

namespace phonebook
{
namespace
{
using Byte = std::uint8_t;

void Put16(Bytes& bytes, std::size_t offset, std::size_t value)
{
    bytes[offset] = static_cast<Byte>(value >> 8);
    bytes[offset + 1] = static_cast<Byte>(value);
}

Bytes Simple(Status status)
{
    return {static_cast<Byte>(status), 0, 3};
}

//
// ObexResponse::CreateAcceptConnectionResponse (6978), wire order at 19E1C.
//
Bytes Accept(std::uint32_t id)
{
    Bytes result{0xa0, 0, 31, 0x10, 0, 0, 0, 0xcb, 0, 0, 0, 0, 0x4a, 0, 19};
    Put16(result, 5, ReceiveLimit);
    Put16(result, 8, id >> 16);
    Put16(result, 10, id);
    result.insert(result.end(), PbapTarget, PbapTarget + sizeof(PbapTarget));

    return result;
}

Bytes SizeOnly(std::uint16_t size)
{
    Bytes result{0xa0, 0, 10, 0x4c, 0, 7, 8, 2, 0, 0};
    Put16(result, 8, size);

    return result;
}

//
// Session::TakeVirtualFolderSnapshot (7DA0). Search and order affect handle
// assignment. Paging, optional vCard fields and format do not.
//
bool SameSelection(const Request& a, const Request& b) noexcept
{
    return a.order == b.order && a.searchAttribute == b.searchAttribute && a.search == b.search;
}
}

Session::Session(Consent& consent, Ticket ticket, std::uint32_t connection, Contacts& contacts,
                 std::uint16_t limit) noexcept :
    m_consent(consent),
    m_ticket(ticket),
    m_connection(connection),
    m_contacts(contacts),
    m_limit(limit)
{
    m_stopped = !connection || !m_consent.Claim(ticket, m_empty, m_photos);
}

bool Session::Current() const noexcept
{
    return !m_stopped && m_consent.Current(m_ticket);
}

bool Session::Connected() const noexcept
{
    return m_connected && Current();
}

//
// FlushStates (7C98) forgets the fetcher and snapshot, retaining the folder.
//
void Session::Flush() noexcept
{
    m_part = Part::Idle;
    m_snapshot.reset();
    m_total = m_first = 0;
    m_query = {};
    m_index = m_left = m_cursor = 0;
    std::string{}.swap(m_item);
}

void Session::Stop() noexcept
{
    m_stopped = true;
    m_connected = false;
    m_photos = false;

    //
    // A provider can report cancellation from inside a fetch. Do not release
    // the provider's snapshot until the callback has unwound.
    //
    if (!m_busy)
    {
        Flush();
    }
}

Bytes Session::Fail(Status status)
{
    Flush();
    return Simple(status);
}

Bytes Session::Exchange(const Bytes& packet)
{
    if (m_busy)
    {
        return Simple(Status::Unavailable);
    }

    if (!Current())
    {
        Stop();
        return Simple(Status::Forbidden);
    }

    m_busy = true;
    Bytes result;

    try
    {
        Request request;
        const Status status = ParseRequest(packet.data(), packet.size(), request);
        result = status == Status::Ok ? Dispatch(request) : Fail(status);
    }
    catch (const std::bad_alloc&)
    {
        m_busy = false;
        Stop();
        return Simple(Status::Unavailable);
    }
    catch (...)
    {
        m_busy = false;
        Stop();
        return Simple(Status::InternalError);
    }

    m_busy = false;

    //
    // Cancellation or a change of user or device during Open, Name or
    // Card invalidates the response, including bytes already assembled.
    //
    if (!Current())
    {
        Stop();
        return Simple(Status::Forbidden);
    }

    if (!m_connected)
    {
        Stop();
    }

    return result;
}

Bytes Session::Dispatch(const Request& request)
{
    if (request.hasConnection && request.connection != m_connection)
    {
        return Fail(Status::Forbidden);
    }

    if (!m_connected)
    {
        if (request.operation != Operation::Connect)
        {
            return Fail(Status::Precondition);
        }

        //
        // Session constructor (7B00). The parser already enforces a 255-byte minimum.
        //
        m_capacity = (std::min<std::size_t>)(request.maxPacket, 12000) - 15;
        m_connected = true;
        return Accept(m_connection);
    }

    //
    // Session::CreateResponse (80D8). A new request never inherits queued body bytes.
    //
    switch (request.operation)
    {
    case Operation::Continue:
        return Next();

    case Operation::Disconnect:
        m_connected = false;
        Flush();
        return Simple(Status::Ok);

    case Operation::Abort:
        Flush();
        return Simple(Status::Ok);

    case Operation::SetPath:
        Flush();
        return Simple(m_folders.SetPath(request.up, request.name) ? Status::Ok : Status::NotFound);

    case Operation::PullPhoneBook:
    case Operation::PullListing:
    case Operation::PullEntry:
        return Pull(request);

    default:
        return Fail(Status::BadRequest);
    }
}

Bytes Session::Pull(const Request& request)
{
    const bool entry = request.operation == Operation::PullEntry;
    const bool listing = request.operation == Operation::PullListing;

    if (m_part != Part::Idle)
    {
        Flush();
    }

    const auto folder =
        entry ? m_folders.Entry(m_snapshot ? Folder::Contacts : Folder::Invalid) :
        listing ? m_folders.Listing(request.name) : Folders::PhoneBook(request.name);
    if (folder == Folder::Invalid)
    {
        return Fail(entry ? Status::Precondition : Status::NotFound);
    }

    //
    // Consent covers contacts and optional photos. Refuse history and
    // SIM requests here, including queries for the repository size.
    //
    if (folder != Folder::Contacts)
    {
        return Fail(Status::Forbidden);
    }

    if (!m_empty && (!m_snapshot || (!entry && (!m_total || !SameSelection(request, m_query)))))
    {
        Flush();
        if (!Current())
        {
            return Simple(Status::Forbidden);
        }

        m_query = request;
        m_snapshot = m_contacts.Open(m_ticket, m_photos, m_query);
        if (!Current() || !m_snapshot)
        {
            return Fail(Status::Unavailable);
        }

        m_total = m_snapshot->Size();
        if (!Current())
        {
            return Fail(Status::Forbidden);
        }

        m_first = m_snapshot->FirstHandle();
        if (!Current())
        {
            return Fail(Status::Forbidden);
        }

        if (m_first > UINT16_MAX || m_total > (std::size_t{65536} - m_first))
        {
            return Fail(Status::TooLarge);
        }
    }

    if (entry)
    {
        //
        // CreatePullVCardEntryResponse (9200). A filtered-out owner can leave
        // the first listed handle at 1 even though the page begins at index 0.
        //
        std::uint16_t handle = 0;
        if (!m_snapshot || !Folders::Handle(request.name, handle))
        {
            return Fail(Status::NotFound);
        }

        if (handle < m_first || handle - m_first >= m_total)
        {
            return Fail(Status::NotFound);
        }

        m_index = handle - m_first;
        m_left = 1;
    }
    else
    {
        const auto page = SelectPage(m_total, request.maxCount, request.offset, m_limit);
        if (!page.valid)
        {
            return Fail(Status::NotFound);
        }

        if (page.sizeOnly)
        {
            return SizeOnly(page.size);
        }

        m_index = page.first;
        m_left = page.count;
    }

    m_listing = listing;
    m_version30 = request.format == 1;
    m_filter = CardFilter(request.filter, m_photos, m_version30);
    m_part = listing ? Part::Head : Part::Records;
    return Next();
}

//
// Fetch at most one more complete record. A single record can span several
// GETs. Empty sessions can still return a valid empty listing and size.
//
bool Session::Fetch()
{
    if (m_part == Part::Head)
    {
        m_item += ListingHead();
        m_part = Part::Records;
    }

    if (m_left)
    {
        if (!Current() || !m_snapshot || m_empty)
        {
            return false;
        }

        const auto index = m_index++;
        --m_left;

        if (m_listing)
        {
            const auto handle = static_cast<std::uint32_t>(m_first + index);
            m_item += ListingItem(handle, m_snapshot->Name(index));
        }
        else
        {
            const auto card = m_snapshot->Card(index, m_filter, m_version30);
            if (card.empty())
            {
                return false;
            }

            m_item += card;
        }
    }

    if (!m_left)
    {
        if (m_listing)
        {
            m_item += ListingFoot();
        }

        m_part = Part::Done;
    }

    return Current();
}

Bytes Session::Next()
{
    if (m_part == Part::Idle)
    {
        return Fail(Status::NotAcceptable);
    }

    //
    // Packetizer::GetNextPacket (6DA0). Finish the item crossing the packing
    // threshold. Drain every slice of this batch before requesting another.
    //
    if (m_cursor == m_item.size())
    {
        m_item.clear();
        m_cursor = 0;

        const auto threshold = m_capacity >= 300 ? m_capacity - 150 : m_capacity;
        do
        {
            if (!Fetch())
            {
                return Fail(Status::InternalError);
            }
        } while (m_part != Part::Done && m_item.size() < threshold);
    }

    const auto length = (std::min)(m_capacity, m_item.size() - m_cursor);
    const bool last = m_part == Part::Done && length == m_item.size() - m_cursor;

    Bytes packet
    {
        static_cast<Byte>(last ? Status::Ok : Status::Continue), 0, 0,
        static_cast<Byte>(last ? 0x49 : 0x48), 0, 0
    };

    Put16(packet, 1, length + 6);
    Put16(packet, 4, length + 3);

    const char *data = m_item.data() + m_cursor;
    packet.insert(packet.end(), data, data + length);
    m_cursor += length;

    if (last)
    {
        m_part = Part::Idle;
        std::string{}.swap(m_item);
        m_cursor = 0;
    }

    return packet;
}
}
