/*++

Module Name:

    Request.cpp

Abstract:

    Decodes one complete OBEX packet for the Bluetooth phone book server.
    The addresses refer to BluetoothPbapSvc.dll, ARM64 build 19041.1.

--*/

#include "Request.h"
#include <cstring>
#include <utility>

namespace phonebook
{
namespace
{
using Byte = std::uint8_t;

std::uint16_t Read16(const Byte *p) noexcept
{
    return static_cast<std::uint16_t>((p[0] << 8) | p[1]);
}

//
// A view is local to this parse. Even an empty header has a non-null data
// pointer, which distinguishes an empty Name from an omitted Name.
//
struct Field
{
    const Byte *data = nullptr;
    std::size_t size = 0;
};

//
// ObexParser::ParseTypeAndLength / Next, 0x1bf98 / 0x1c100. Lengths of
// Unicode and byte sequences include their three-byte header.
//
bool NextField(const Byte *data, std::size_t remaining, Field& field, std::size_t& width)
{
    const auto kind = data[0] & 0xc0;

    if (kind >= 0x80)
    {
        width = kind == 0x80 ? 2 : 5;

        if (width > remaining)
        {
            return false;
        }

        field = {data + 1, width - 1};
        return true;
    }

    if (remaining < 3)
    {
        return false;
    }

    width = Read16(data + 1);

    if (width < 3 || width > remaining)
    {
        return false;
    }

    field = {data + 3, width - 3};

    //
    // CObexServerSession::_ParseOBEXPacket, 0x1a198, accepts a header of
    // length 3 for the empty Unicode string. Others end in a UTF-16 zero.
    //
    return kind != 0 || !field.size || (!(field.size % 2) && !Read16(data + width - 2));
}

//
// Decode the big-endian UTF-16 Name without the final terminator.
// A high surrogate must always be followed by a low surrogate.
//
Status DecodeName(Field value, std::wstring& name)
{
    if (!value.size)
    {
        return Status::Ok;
    }

    const auto units = value.size / 2 - 1;

    if (units >= 260)
    {
        return Status::NotAcceptable;
    }

    bool needLow = false;

    for (std::size_t i = 0; i < units; ++i)
    {
        const auto unit = Read16(value.data + 2 * i);
        const bool low = unit >= 0xdc00 && unit <= 0xdfff;

        if (!unit || needLow != low)
        {
            return Status::BadRequest;
        }

        needLow = unit >= 0xd800 && unit <= 0xdbff;
        name.push_back(static_cast<wchar_t>(unit));
    }

    return needLow ? Status::BadRequest : Status::Ok;
}

//
// Commands are ASCII case insensitive. Some peers include the final NUL
// in the byte sequence. Always compare the entire remaining value.
//
bool IsType(Field value, const char *type)
{
    if (value.size && !value.data[value.size - 1])
    {
        --value.size;
    }

    if (std::strlen(type) != value.size)
    {
        return false;
    }

    for (std::size_t i = 0; i < value.size; ++i)
    {
        const int c = value.data[i];

        if ((c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c) != type[i])
        {
            return false;
        }
    }

    return true;
}

//
// The original converts SearchValue with MultiByteToWideChar(CP_UTF8).
// Retain the UTF-8 text here. Reject malformed or embedded NUL data so a
// provider cannot end up applying a shorter or empty search by accident.
//
bool ReadSearch(const Byte *p, std::size_t length, std::string& search)
{
    if (length && !p[length - 1])
    {
        --length;
    }

    std::size_t i = 0;

    while (i < length)
    {
        const auto lead = p[i++];

        if (!lead || (lead >= 0x80 && lead < 0xc2) || lead > 0xf4)
        {
            return false;
        }

        if (lead < 0x80)
        {
            continue;
        }

        const std::size_t tails = lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : 3;

        if (tails > length - i ||
            (lead == 0xe0 && p[i] < 0xa0) || (lead == 0xed && p[i] >= 0xa0) ||
            (lead == 0xf0 && p[i] < 0x90) || (lead == 0xf4 && p[i] >= 0x90))
        {
            return false;
        }

        for (std::size_t j = 0; j < tails; ++j)
        {
            if ((p[i++] & 0xc0) != 0x80)
            {
                return false;
            }
        }
    }

    search.assign(reinterpret_cast<const char *>(p), length);
    return true;
}

//
// ParseAppParams (0x52f0). Call sites at 0x5a50, 0x6020 and 0x6110
// provide different destinations. Ignore extensions and fields for other
// operations. Reject ambiguous or malformed applicable fields instead of
// reverting to defaults, particularly the unlimited count and full filter.
//
Status Parameters(Field field, Request& request)
{
    const bool listing = request.operation == Operation::PullListing;
    const bool entry = request.operation == Operation::PullEntry;
    bool seen[8] = {};
    std::size_t pos = 0;

    while (pos < field.size)
    {
        if (field.size - pos < 2)
        {
            return Status::BadRequest;
        }

        const auto tag = field.data[pos++];
        const auto length = field.data[pos++];

        if (length > field.size - pos)
        {
            return Status::BadRequest;
        }

        const auto p = field.data + pos;
        pos += length;

        if (!tag || tag > 7 || (tag < 4 && !listing) || (tag < 6 && entry) || (tag > 5 && listing))
        {
            continue;
        }

        if (seen[tag])
        {
            return Status::BadRequest;
        }

        seen[tag] = true;

        switch (tag)
        {
        case 1:
        case 3:
            if (length != 1 || *p > 2)
            {
                return Status::BadRequest;
            }

            (tag == 1 ? request.order : request.searchAttribute) = *p;
            break;

        case 2:
            if (!ReadSearch(p, length, request.search))
            {
                return Status::BadRequest;
            }
            break;

        case 4:
        case 5:
            if (length != 2)
            {
                return Status::BadRequest;
            }

            (tag == 4 ? request.maxCount : request.offset) = Read16(p);
            break;

        case 6:
            if (length != 8)
            {
                return Status::BadRequest;
            }

            for (unsigned i = 0; i < 8; ++i)
            {
                request.filter = (request.filter << 8) | p[i];
            }

            break;

        case 7:
            if (length != 1 || *p > 1)
            {
                return Status::BadRequest;
            }

            request.format = *p;
            break;
        }
    }

    return Status::Ok;
}

Status Decode(const Byte *data, std::size_t length, Request& request)
{
    if (!data || length < 3)
    {
        return Status::BadRequest;
    }

    if (length > ReceiveLimit)
    {
        return Status::TooLarge;
    }

    if (Read16(data + 1) != length)
    {
        return Status::BadRequest;
    }

    //
    // ObexParser constructor 0x1be70 and ObexRequest::Parse 0x56d0.
    //
    std::size_t start = 3;

    switch (data[0])
    {
    case 0x80:
        start = 7;

        if (length < start)
        {
            return Status::BadRequest;
        }

        request.operation = Operation::Connect;
        request.maxPacket = Read16(data + 5);

        if (data[4] || request.maxPacket < 255)
        {
            return Status::NotAcceptable;
        }
        break;

    case 0x81:
        request.operation = Operation::Disconnect;
        break;

    case 0x83:
        break;

    case 0x85:
        start = 5;

        if (length < start)
        {
            return Status::BadRequest;
        }

        if ((data[3] & 0xfe) != 2 || data[4])
        {
            return Status::NotAcceptable;
        }

        request.operation = Operation::SetPath;
        request.up = (data[3] & 1) != 0;
        break;

    case 0xff:
        request.operation = Operation::Abort;
        break;

    case 0x02:
    case 0x82:
    case 0x03:
        return Status::BadRequest; // PUT or non-final GET

    default:
        return Status::NotImplemented;
    }

    Field name, type, app, target;

    for (std::size_t pos = start; pos < length;)
    {
        Field field;
        std::size_t width = 0;

        if (!NextField(data + pos, length - pos, field, width))
        {
            return Status::BadRequest;
        }

        Field *slot = nullptr;

        switch (data[pos])
        {
        case 0x01:
            slot = &name;
            break;

        case 0x42:
            slot = &type;
            break;

        case 0x46:
            slot = &target;
            break;

        case 0x4c:
            slot = &app;
            break;

        case 0x4d:
        case 0x4e:
            return Status::NotImplemented; // No OBEX authentication exchange.

        case 0xcb:
            if (pos != start)
            {
                return Status::BadRequest;
            }

            request.hasConnection = true;
            request.connection = (std::uint32_t(Read16(field.data)) << 16) | Read16(field.data + 2);
            break;
        }

        if (slot)
        {
            if (slot->data)
            {
                return Status::BadRequest;
            }

            *slot = field;
        }

        pos += width;
    }

    if (request.operation == Operation::Connect)
    {
        //
        // ParseConnectPacket (0x5878) carries Target into Who. This server
        // is PBAP only, so require a match before starting consent.
        //
        return target.size == sizeof(PbapTarget) && !std::memcmp(target.data, PbapTarget, sizeof(PbapTarget))
            ? Status::Ok : Status::NotAcceptable;
    }

    if (request.operation == Operation::Disconnect || request.operation == Operation::Abort)
    {
        return Status::Ok;
    }

    if (request.operation == Operation::SetPath)
    {
        return request.up ? Status::Ok : DecodeName(name, request.name);
    }

    //
    // ParsePbapPacket (0x5a50). A continuation is explicit here so other
    // parse failures can never resume a transfer.
    //
    if (!type.data)
    {
        //
        // Only the bare GET and GET with exactly one Connection ID can
        // resume data. No ignored fields may turn into a continuation.
        //
        if (length != start + (request.hasConnection ? 5u : 0u))
        {
            return Status::BadRequest;
        }

        request.operation = Operation::Continue;
        return Status::Ok;
    }

    if (IsType(type, "x-bt/phonebook"))
    {
        request.operation = Operation::PullPhoneBook;
    }
    else if (IsType(type, "x-bt/vcard-listing"))
    {
        request.operation = Operation::PullListing;
    }
    else if (IsType(type, "x-bt/vcard"))
    {
        request.operation = Operation::PullEntry;
    }
    else
    {
        return Status::NotImplemented;
    }

    if (!name.data && request.operation != Operation::PullListing)
    {
        return Status::BadRequest;
    }

    const auto status = DecodeName(name, request.name);
    return status == Status::Ok ? Parameters(app, request) : status;
}
}

//
// Publish the request only after every applicable field has been decoded.
//
Status ParseRequest(const Byte *data, std::size_t length, Request& result)
{
    result = {};

    Request decoded;
    const auto status = Decode(data, length, decoded);

    if (status == Status::Ok)
    {
        result = std::move(decoded);
    }

    return status;
}
}
