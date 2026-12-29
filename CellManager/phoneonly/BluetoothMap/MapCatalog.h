/*++

Module Name:

    MapCatalog.h

Abstract:

    The folder cursor and object selection of the phone's Bluetooth message
    access server. These operations use only decoded OBEX header values.

--*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace BluetoothMap
{
//
// Identifiers in the folder table of BthMapSvc. The three directories
// above the message boxes all use the same invalid box number.
//
enum class Mailbox : std::uint32_t
{
    Inbox   = 0,
    Outbox  = 1,
    Sent    = 2,
    Draft   = 3,
    Deleted = 4,
    None    = 0xffffffff
};

struct Folder
{
    const Folder *Parent;
    const wchar_t *Name;
    Mailbox Box;
    const Folder *const *Children;
    std::size_t Count;
};

enum class Response : std::uint8_t
{
    Success  = 0x20,
    NotFound = 0x44
};

struct FolderListing
{
    //
    // A size request returns the full child count as application
    // parameter 11 hex. A regular request returns an XML body.
    //
    bool SizeOnly;
    std::uint16_t FolderCount;
    std::string Body;
};

class FolderCursor final
{
public:
    FolderCursor() noexcept;

    const Folder& Current() const noexcept
    {
        return *m_current;
    }

    //
    // Name is the decoded, terminated Name header. An absent header and
    // an empty one both select the root unless the parent flag is set.
    //
    Response SetPath(std::uint8_t flags, const wchar_t *name) noexcept;

    FolderListing List(std::uint16_t maximum = 1024, std::uint16_t offset = 0) const;

private:
    const Folder *m_current;
};

enum class Operation : std::uint8_t
{
    Put = 2,
    Get = 3
};

enum class Object
{
    Rejected,
    NotificationRegistration,
    MessageStatus,
    Message,
    UpdateInbox,
    FolderListing,
    MessagesListing
};

//
// Type is the decoded, terminated Type header. The caller retains the
// operation since PUT and GET share the message object.
//
Object SelectObject(Operation operation, const char *type) noexcept;
}
