/*++

Module Name:

    Request.h

Abstract:

    Bluetooth phone book requests. The decoded fields remain valid after
    the caller releases the OBEX packet.

--*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace phonebook
{
using Bytes = std::vector<std::uint8_t>;

//
// PBAP Target in wire order. CreateAcceptConnectionResponse (19041 RVA
// 0x6978) returns the selected Target as Who and advertises 1024 bytes.
//
inline constexpr std::uint8_t PbapTarget[16] =
{
    0x79, 0x61, 0x35, 0xf0, 0xf0, 0xc5, 0x11, 0xd8,
    0x09, 0x66, 0x08, 0x00, 0x20, 0x0c, 0x9a, 0x66
};

inline constexpr std::uint16_t ReceiveLimit = 1024;

enum class Operation
{
    Invalid,
    Connect,
    Disconnect,
    Abort,
    PullPhoneBook,
    SetPath,
    PullListing,
    PullEntry,
    Continue
};

enum class Status : std::uint8_t
{
    Continue         = 0x90,
    Ok               = 0xa0,
    BadRequest       = 0xc0,
    Unauthorized     = 0xc1,
    Forbidden        = 0xc3,
    NotFound         = 0xc4,
    NotAcceptable    = 0xc6,
    Precondition     = 0xcc,
    TooLarge         = 0xcd,
    UnsupportedMedia = 0xcf,
    InternalError    = 0xd0,
    NotImplemented   = 0xd1,
    Unavailable      = 0xd3
};

struct Request
{
    Operation operation = Operation::Invalid;
    std::uint16_t maxPacket = 0;
    bool hasConnection = false;
    std::uint32_t connection = 0;
    bool up = false;
    std::wstring name;
    std::uint16_t maxCount = UINT16_MAX;
    std::uint16_t offset = 0;
    std::uint64_t filter = 0;
    std::uint8_t format = 0;
    std::uint8_t order = 0;
    std::uint8_t searchAttribute = 0;
    std::string search;
};

Status ParseRequest(const std::uint8_t *data, std::size_t length, Request& result);
}
