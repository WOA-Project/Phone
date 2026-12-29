/*++

Module Name:

    Profile.h

Abstract:

    The Bluetooth service class and service discovery data of the
    Phone Book Access server. These routines do not register a service.

--*/

#pragma once

#include "Request.h"

namespace phonebook
{
inline constexpr std::uint16_t ServiceId = 0x112f;        // Phonebook Access PSE
inline constexpr std::uint32_t ServiceClass = 0x80;       // COD_SERVICE_OBJECT_XFER

//
// Original complete SDP record. Return empty unless the listener has an
// assigned RFCOMM server channel in the range 1 through 30.
//
Bytes ServiceRecord(std::uint8_t channel);

//
// Encoded value only, for a provider that owns its service and protocol
// descriptors. Return empty for every attribute outside the PBAP pair.
//
Bytes ServiceAttribute(std::uint16_t id);
}
