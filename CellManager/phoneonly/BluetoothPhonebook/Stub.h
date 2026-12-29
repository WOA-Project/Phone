/*++

Module Name:

    Stub.h

Abstract:

    The fields of a contact after aggregate resolution and the fallback
    vCard encoder used by the build 19041 phonebook server.

--*/

#pragma once

#include <cstdint>
#include <string>

namespace phonebook
{
struct StubContact
{
    std::string name;           // The N property lists family, given and middle names.
    std::string formattedName;
    std::string cell;
    std::string home;
    std::string work;
    std::string organization;
    std::string email;
};

//
// Pass the result of CardFilter. The fallback has no PHOTO property.
// Invalid UTF-8 or a line break in a selected value raises invalid_argument.
//
std::string EncodeStub(const StubContact& contact, std::uint64_t filter, bool version30);
}
