/*++

Module Name:

    Folders.cpp

Abstract:

    Resolves phone book paths, listings and entry handles. The addresses
    refer to BluetoothPbapSvc.dll, ARM64 build 19041.1.

--*/

#include "Folders.h"

namespace phonebook
{
namespace
{
struct Book
{
    Folder parent;
    Folder folder;
    std::wstring_view leaf;
    std::wstring_view path;
};

//
// VirtualFolderMgr::Init (135A8). The SIM and local books have different providers.
//
const Book books[] =
{
    {Folder::Telecom,    Folder::Contacts,    L"pb",  L"telecom/pb.vcf"},
    {Folder::Telecom,    Folder::Incoming,    L"ich", L"telecom/ich.vcf"},
    {Folder::Telecom,    Folder::Outgoing,    L"och", L"telecom/och.vcf"},
    {Folder::Telecom,    Folder::Missed,      L"mch", L"telecom/mch.vcf"},
    {Folder::Telecom,    Folder::Combined,    L"cch", L"telecom/cch.vcf"},
    {Folder::SimTelecom, Folder::SimContacts, L"pb",  L"SIM1/telecom/pb.vcf"}
};

//
// All fixed names are ASCII. Avoid depending on the process locale.
//
wchar_t Lower(wchar_t c) noexcept
{
    return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c - L'A' + L'a') : c;
}

bool SameName(std::wstring_view a, std::wstring_view b) noexcept
{
    if (a.size() != b.size())
    {
        return false;
    }

    for (std::size_t i = 0; i < a.size(); ++i)
    {
        if (Lower(a[i]) != Lower(b[i]))
        {
            return false;
        }
    }

    return true;
}

Folder Parent(Folder current) noexcept
{
    if (current == Folder::Telecom || current == Folder::Sim1)
    {
        return Folder::Root;
    }

    if (current == Folder::SimTelecom)
    {
        return Folder::Sim1;
    }

    for (const auto& book : books)
    {
        if (book.folder == current)
        {
            return book.parent;
        }
    }

    return Folder::Invalid;
}

Folder ChildBook(Folder current, std::wstring_view name) noexcept
{
    //
    // Both CdDown (9858) and GetFullVcfName (9A48) use case-sensitive
    // prefixes at this level. No suffix is ever used as a path.
    //
    for (const auto& book : books)
    {
        if (book.parent == current && name.size() >= book.leaf.size() &&
            name.substr(0, book.leaf.size()) == book.leaf)
        {
            return book.folder;
        }
    }

    return Folder::Invalid;
}
}

//
// ParsePbapPacket selects up, root or down. CreateSetPhoneBookResponse
// (8DA0) leaves the cursor unchanged on failure.
//
bool Folders::SetPath(bool up, std::wstring_view name) noexcept
{
    Folder next = Folder::Invalid;

    if (up)
    {
        next = Parent(m_current);
    }
    else if (name.empty())
    {
        next = Folder::Root;
    }
    else if (name.find(L'\0') != std::wstring_view::npos)
    {
        return false;
    }
    else if (m_current == Folder::Root)
    {
        if (SameName(name, L"telecom"))
        {
            next = Folder::Telecom;
        }
        else if (SameName(name, L"sim1"))
        {
            next = Folder::Sim1;
        }
    }
    else if (m_current == Folder::Sim1)
    {
        //
        // 99B0..99BC enters state 8 for any non-empty child of state 7.
        //
        next = Folder::SimTelecom;
    }
    else
    {
        next = ChildBook(m_current, name);
    }

    if (next == Folder::Invalid)
    {
        return false;
    }

    m_current = next;
    return true;
}

//
// PullPhoneBook (8960) sends a full name to TakeVirtualFolderSnapshot (7DA0).
//
Folder Folders::PhoneBook(std::wstring_view name) noexcept
{
    for (const auto& book : books)
    {
        if (SameName(name, book.path))
        {
            return book.folder;
        }
    }

    return Folder::Invalid;
}

//
// PullVCardListing (8EC8) calls GetFullVcfName (9A48). The trim helper at
// 9E38 removes U+0020 only. At a leaf the name must be empty after trimming.
//
Folder Folders::Listing(std::wstring_view name) const noexcept
{
    if (name.find(L'\0') != std::wstring_view::npos)
    {
        return Folder::Invalid;
    }

    while (!name.empty() && name.front() == L' ')
    {
        name.remove_prefix(1);
    }

    while (!name.empty() && name.back() == L' ')
    {
        name.remove_suffix(1);
    }

    return name.empty() ? Entry() : ChildBook(m_current, name);
}

//
// CreatePullVCardEntryResponse (9200) prefers the active provider. Without
// a snapshot only states 2..6 and 9 are eligible for a new one.
//
Folder Folders::Entry(Folder snapshot) const noexcept
{
    const Folder selected = snapshot == Folder::Invalid ? m_current : snapshot;

    for (const auto& book : books)
    {
        if (book.folder == selected)
        {
            return selected;
        }
    }

    return Folder::Invalid;
}

bool Folders::Handle(std::wstring_view name, std::uint16_t& handle) noexcept
{
    //
    // 9200 parses the leading decimal digits within nine UTF-16 code units.
    // It checks the provider's range before passing a WORD to PullEntryFetcher.
    //
    if (name.empty() || name.size() > 9 || name.find(L'\0') != std::wstring_view::npos ||
        name.front() < L'0' || name.front() > L'9')
    {
        return false;
    }

    std::uint32_t value = 0;

    for (wchar_t c : name)
    {
        if (c < L'0' || c > L'9')
        {
            break;
        }

        value = value * 10u + static_cast<std::uint32_t>(c - L'0');

        if (value > UINT16_MAX)
        {
            return false;
        }
    }

    handle = static_cast<std::uint16_t>(value);
    return true;
}
}
