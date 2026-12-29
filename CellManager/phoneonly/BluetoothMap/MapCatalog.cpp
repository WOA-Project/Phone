/*++

Module Name:

    MapCatalog.cpp

Abstract:

    Resolve message folders and object types in the order used by the
    ARM64 16299 server. See research/notes/MAPCONTRACTS.md.

--*/

#include "MapCatalog.h"

#include <cstdio>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <stdexcept>

namespace BluetoothMap
{
namespace
{
//
// Folder and child tables at 2A068 through 2A1DF. Deleted comes before
// Draft in the child table, despite its higher message box number.
//
extern const Folder Root;
extern const Folder Telecom;
extern const Folder Messages;

const Folder Inbox   = {&Messages, L"inbox",   Mailbox::Inbox,   nullptr, 0};
const Folder Outbox  = {&Messages, L"outbox",  Mailbox::Outbox,  nullptr, 0};
const Folder Sent    = {&Messages, L"sent",    Mailbox::Sent,    nullptr, 0};
const Folder Deleted = {&Messages, L"deleted", Mailbox::Deleted, nullptr, 0};
const Folder Draft   = {&Messages, L"draft",   Mailbox::Draft,   nullptr, 0};

const Folder *const Boxes[] = {&Inbox, &Outbox, &Sent, &Deleted, &Draft};
const Folder *const Services[] = {&Messages};
const Folder *const Directories[] = {&Telecom};

const Folder Messages = {&Telecom, L"msg",     Mailbox::None, Boxes,       std::size(Boxes)};
const Folder Telecom  = {&Root,    L"telecom", Mailbox::None, Services,    std::size(Services)};
const Folder Root     = {nullptr,  L"",        Mailbox::None, Directories, std::size(Directories)};

struct ObjectType
{
    Operation Request;
    const char *Type;
    Object Handler;
};

//
// MAPServerConnection chooses an object from the Type header at ED30
// for PUT and F230 for GET. Event reports travel in the other direction.
//
const ObjectType Types[] =
{
    {Operation::Put, "x-bt/MAP-NotificationRegistration", Object::NotificationRegistration},
    {Operation::Put, "x-bt/messageStatus",                Object::MessageStatus},
    {Operation::Put, "x-bt/message",                      Object::Message},
    {Operation::Put, "x-bt/MAP-messageUpdate",            Object::UpdateInbox},
    {Operation::Get, "x-obex/folder-listing",             Object::FolderListing},
    {Operation::Get, "x-bt/MAP-msg-listing",             Object::MessagesListing},
    {Operation::Get, "x-bt/message",                      Object::Message}
};
}

FolderCursor::FolderCursor() noexcept :
    m_current(&Root)
{
}

Response FolderCursor::SetPath(std::uint8_t flags, const wchar_t *name) noexcept
{
    //
    // EA70 moves up before looking for a child. If the lookup fails,
    // the cursor remains at that parent.
    //
    const bool up = (flags & 1) != 0;

    if (up && m_current->Parent)
    {
        m_current = m_current->Parent;
    }

    if (!name || !*name)
    {
        if (!up)
        {
            m_current = &Root;
        }

        return Response::Success;
    }

    //
    // 11C70 compares one level of names. A path containing a separator
    // does not name a child of the current folder.
    //
    for (std::size_t i = 0; i < m_current->Count; ++i)
    {
        const Folder *child = m_current->Children[i];

        if (_wcsicmp(name, child->Name) == 0)
        {
            m_current = child;
            return Response::Success;
        }
    }

    return Response::NotFound;
}

FolderListing FolderCursor::List(std::uint16_t maximum, std::uint16_t offset) const
{
    //
    // 11E74 and 11FAC. A zero maximum suppresses the body. The offset
    // has no effect on a size request.
    //
    FolderListing listing = {};

    if (!maximum)
    {
        listing.SizeOnly = true;
        listing.FolderCount = static_cast<std::uint16_t>(m_current->Count);
        return listing;
    }

    //
    // The six literals start at 2A80. Keep the original line endings
    // and the space before the slash in empty elements.
    //
    listing.Body = "<?xml version=\"1.0\"?>\r\n"
                   "<!DOCTYPE folder-listing SYSTEM \"obex-folder-listing.dtd\">\r\n"
                   "<folder-listing version=\"1.0\">\r\n";

    if (m_current->Parent)
    {
        listing.Body += "<parent-folder />\r\n";
    }

    //
    // 12060 counts only children. The parent precedes every page in
    // a non-root directory, even when the offset is beyond the end.
    //
    const auto end = static_cast<std::size_t>(offset) + maximum;

    for (std::size_t i = offset; i < m_current->Count && i < end; ++i)
    {
        char row[64];
        const auto *child = m_current->Children[i];
        const int length = std::snprintf(row, sizeof(row), "<folder name=\"%ls\" />\r\n", child->Name);

        if (length < 0 || static_cast<std::size_t>(length) >= sizeof(row))
        {
            throw std::length_error("MAP folder name");
        }

        listing.Body.append(row, static_cast<std::size_t>(length));
    }

    listing.Body += "</folder-listing>\r\n";
    return listing;
}

Object SelectObject(Operation operation, const char *type) noexcept
{
    if (type)
    {
        for (const auto& entry : Types)
        {
            if (operation == entry.Request && _stricmp(type, entry.Type) == 0)
            {
                return entry.Handler;
            }
        }
    }

    return Object::Rejected;
}
}
