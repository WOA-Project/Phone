/*++

Module Name:

    Profile.cpp

Abstract:

    Builds the service discovery record and individual profile attributes
    of the Windows 10 build 19041 phonebook server.

--*/

#include "Profile.h"
#include <iterator>

namespace phonebook
{
namespace
{
//
// 19041 defaults at 21FB4..22058. PBAP 1.1, local repository only.
//
constexpr std::uint8_t descriptor[] = {0x35, 8, 0x35, 6, 0x19, 0x11, 0x30, 0x09, 1, 1};
constexpr std::uint8_t repositories[] = {0x08, 1};
}

Bytes ServiceAttribute(std::uint16_t id)
{
    switch (id)
    {
    case 0x0009:
        return Bytes(std::begin(descriptor), std::end(descriptor));

    case 0x0314:
        return Bytes(std::begin(repositories), std::end(repositories));

    default:
        return {};
    }
}

//
// PublishPSEServiceRecord (289D0) assembles the attributes at 28C38.
// An empty service name omits both the language base and the name.
//
Bytes ServiceRecord(std::uint8_t channel)
{
    if (!channel || channel > 30)
    {
        return {};
    }

    Bytes record
    {
        0x35, 0x30,
        0x09, 0, 1, 0x35, 3, 0x19, static_cast<std::uint8_t>(ServiceId >> 8),
        static_cast<std::uint8_t>(ServiceId & 0xff),
        0x09, 0, 4, 0x35, 0x11,
        0x35, 3, 0x19, 1, 0,                   // L2CAP
        0x35, 5, 0x19, 0, 3, 0x08, channel,    // RFCOMM
        0x35, 3, 0x19, 0, 8,                   // OBEX
        0x09, 0, 9
    };

    record.insert(record.end(), std::begin(descriptor), std::end(descriptor));
    record.insert(record.end(), {0x09, 3, 0x14});
    record.insert(record.end(), std::begin(repositories), std::end(repositories));

    return record;
}
}
