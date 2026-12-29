/*++

Module Name:

    Listing.h

Abstract:

    Selects a page of contacts and formats its vCard listing from a
    snapshot supplied by the session.

--*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace phonebook
{
struct Page
{
    bool valid;
    bool sizeOnly;
    std::uint16_t size;    // Advertised size of the whole snapshot.
    std::size_t first;
    std::size_t count;
};

Page SelectPage(std::size_t total, std::uint16_t maxCount, std::uint16_t offset,
                std::uint16_t hardLimit = 0) noexcept;

//
// Input is the numeric value of the big-endian wire filter. The result is the
// effective optional property mask. Never interpret a zero result as "all".
//
std::uint64_t CardFilter(std::uint64_t requested, bool photos, bool version30) noexcept;

const char *ListingHead() noexcept;
const char *ListingFoot() noexcept;
std::string ListingItem(std::uint32_t handle, const std::string& utf8Name);

namespace detail
{
//
// The stand-in receives UTF-8 where the service received UTF-16. Check the
// boundary before serializing text and return its original UTF-16 unit count.
//
std::size_t CheckText(const std::string& text, bool singleLine);
}
}
