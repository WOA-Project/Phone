/*++

Module Name:

    Folders.h

Abstract:

    Virtual folders and entry handles in a Bluetooth phone book session.
    The session checks access to the selected folder.

--*/

#pragma once

#include <cstdint>
#include <string_view>

namespace phonebook
{
//
// Values 0..9 follow VirtualFolderMgr in the 19041 ARM64 server.
//
enum class Folder
{
    Root,
    Telecom,
    Contacts,
    Incoming,
    Outgoing,
    Missed,
    Combined,
    Sim1,
    SimTelecom,
    SimContacts,
    Invalid
};

class Folders final
{
public:
    Folder Current() const noexcept
    {
        return m_current;
    }

    //
    // SETPATH is the only operation that moves the cursor.
    //
    bool SetPath(bool up, std::wstring_view name) noexcept;
    static Folder PhoneBook(std::wstring_view name) noexcept;
    Folder Listing(std::wstring_view name) const noexcept;

    //
    // Pass only a still-valid snapshot from this session. The caller checks
    // authorization and provider-specific handle bounds after resolution.
    //
    Folder Entry(Folder snapshot = Folder::Invalid) const noexcept;
    static bool Handle(std::wstring_view name, std::uint16_t& handle) noexcept;

private:
    Folder m_current = Folder::Root;
};
}
