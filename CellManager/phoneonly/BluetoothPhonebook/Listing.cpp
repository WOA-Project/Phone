/*++

Module Name:

    Listing.cpp

Abstract:

    Applies the phone book size limit and vCard filter and formats listing
    entries. The addresses refer to BluetoothPbapSvc.dll, ARM64 build 19041.1.

--*/

#include "Listing.h"
#include <algorithm>
#include <stdexcept>

namespace phonebook
{
//
// Session::GetAdvertisedPhoneBookSize (7D48), SetCurrentIndex (8600),
// Packetizer::Reset (6D28) and Config::GetPhoneBookSizeHardLimit (4820).
//
Page SelectPage(std::size_t total, std::uint16_t maxCount, std::uint16_t offset,
                std::uint16_t hardLimit) noexcept
{
    if (!hardLimit)
    {
        hardLimit = UINT16_MAX;
    }

    //
    // Saturate an oversized stand-in snapshot before narrowing. The native
    // service narrows the provider's result before applying the hard limit.
    //
    const auto size = static_cast<std::uint16_t>((std::min<std::size_t>)(total, hardLimit));

    if (!maxCount)
    {
        return {true, true, size, 0, 0};
    }

    if (offset && offset >= total)
    {
        return {false, false, 0, 0, 0};
    }

    //
    // The limit also caps packetizer rows. An offset positions the underlying
    // snapshot, so do not subtract it from the per-request cap.
    //
    const auto limit = (std::min)(maxCount, hardLimit);
    return {true, false, size, offset, (std::min<std::size_t>)(total - offset, limit)};
}

//
// VCardGenWrapper::GetFilter (13488) and EncodeVCardUsingVCGen (11DB8).
//
std::uint64_t CardFilter(std::uint64_t requested, bool photos, bool version30) noexcept
{
    //
    // Test all eight bytes against the zero constant at 39C48 before the
    // VCGen call narrows the mask. Only plain contacts enter this path, so
    // there is no override number that would clear TEL in the native wrapper.
    //
    auto mask = requested ? static_cast<std::uint32_t>(requested) : UINT32_MAX;

    if (!photos)
    {
        mask &= ~(1u << 3);
    }

    if (version30)
    {
        mask &= ~(1u << 17);
    }

    return mask;
}

//
// Session::GetListingHeadFoot (8C28). The DTD and element use different case.
//
const char *ListingHead() noexcept
{
    return "<?xml version=\"1.0\"?>\r\n"
           "<!DOCTYPE vcard-listing SYSTEM \"vcard-listing.dtd\">\r\n"
           "<vCard-listing version=\"1.0\">\r\n";
}

const char *ListingFoot() noexcept
{
    return "</vCard-listing>\r\n";
}

//
// Count UTF-16 code units while checking the XML character range. A vCard
// property must also fit on one logical line.
//
std::size_t detail::CheckText(const std::string& text, bool singleLine)
{
    std::size_t units = 0;

    for (std::size_t i = 0; i < text.size();)
    {
        const auto lead = static_cast<unsigned char>(text[i++]);
        std::uint32_t scalar = lead;

        if (lead >= 0x80)
        {
            if (lead < 0xc2 || lead > 0xf4)
            {
                throw std::invalid_argument("PBAP UTF-8 lead");
            }

            const unsigned extra = lead < 0xe0 ? 1u : lead < 0xf0 ? 2u : 3u;
            scalar &= 0x3fu >> extra;

            for (unsigned j = 0; j < extra; ++j)
            {
                if (i == text.size() || (text[i] & 0xc0) != 0x80)
                {
                    throw std::invalid_argument("PBAP UTF-8 continuation");
                }

                scalar = (scalar << 6) | (static_cast<unsigned char>(text[i++]) & 0x3fu);
            }

            if ((extra == 2 && scalar < 0x800) || (extra == 3 && scalar < 0x10000) ||
                (scalar >= 0xd800 && scalar <= 0xdfff) || scalar > 0x10ffff)
            {
                throw std::invalid_argument("PBAP UTF-8 scalar");
            }
        }

        if ((scalar < 0x20 && scalar != 9 && scalar != 10 && scalar != 13) ||
            scalar == 0xfffe || scalar == 0xffff)
        {
            throw std::invalid_argument("PBAP XML character");
        }

        if (singleLine && (scalar == 10 || scalar == 13 || scalar == 0x85 ||
                           scalar == 0x2028 || scalar == 0x2029))
        {
            throw std::invalid_argument("PBAP vCard line break");
        }

        units += scalar > 0xffff ? 2u : 1u;
    }

    return units;
}

//
// VirtualFolder::GetListingItem (CED0), XMLEscapeChars (CB90). ContactProvider
// uses the current snapshot index as the handle, including the owner at zero.
//
std::string ListingItem(std::uint32_t handle, const std::string& utf8Name)
{
    if (handle > 999999)
    {
        throw std::out_of_range("PBAP handle");
    }

    detail::CheckText(utf8Name, false);
    std::string row = "<card handle=\"" + std::to_string(handle) + ".vcf\" name=\"";

    for (const char c : utf8Name)
    {
        switch (c)
        {
        case '"':
            row += "&quot;";
            break;

        case '&':
            row += "&amp;";
            break;

        case '\'':
            row += "&apos;";
            break;

        case '<':
            row += "&lt;";
            break;

        case '>':
            row += "&gt;";
            break;

        default:
            row += c;
            break;
        }
    }

    row += "\"/>\r\n";
    return row;
}
}
