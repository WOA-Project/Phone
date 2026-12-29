/*++

Module Name:

    Stub.cpp

Abstract:

    Encodes a contact as a vCard when the native contact provider is
    unavailable. The model takes synthetic UTF-8 fields as input.

--*/

#include "Stub.h"
#include "Listing.h"

namespace phonebook
{
namespace
{
//
// GetPbapName (10FF8), plain contacts only. There is no override number.
//
std::string ContactName(const StubContact& contact)
{
    if (!contact.name.empty())
    {
        return contact.name;
    }

    if (!contact.cell.empty())
    {
        return contact.cell;
    }

    if (!contact.home.empty())
    {
        return contact.home;
    }

    if (!contact.work.empty())
    {
        return contact.work;
    }

    return "(unknown)";
}
}

//
// EncodeVCardUsingStub (12548). Fields are pre-resolved synthetic UTF-8 strings.
// No call timestamps, owner overrides, registry options or native providers.
//
std::string EncodeStub(const StubContact& contact, std::uint64_t filter, bool version30)
{
    //
    // AppendVC (10CF0), default VCardGenStubVC3Flavor = 3. Reject embedded
    // line breaks before rendering a property. The original escapes commas
    // and semicolons throughout each v3 value, including the N separators.
    //
    std::string card;
    const auto append = [&](const char *key, const std::string& value, bool number = false)
    {
        const auto units = detail::CheckText(value, true);
        if (!units || (number && units <= 1))
        {
            return false;
        }

        card += key;

        for (const char c : value)
        {
            if (version30 && (c == ',' || c == ';'))
            {
                card += '\\';
            }

            card += c;
        }

        card += version30 ? "\n" : "\r\n";

        return true;
    };

    append("BEGIN:", "VCARD");
    append("VERSION:", version30 ? "3.0" : "2.1");
    append("N:", ContactName(contact));

    if (version30 || (filter & (1u << 1)))
    {
        append("FN:", contact.formattedName);
    }

    const bool cell = append("TEL;CELL;VOICE:", contact.cell, true);
    const bool home = append("TEL;HOME;VOICE:", contact.home, true);
    const bool work = append("TEL;WORK;VOICE:", contact.work, true);

    if (!cell && !home && !work)
    {
        card += version30 ? "TEL:\n" : "TEL:\r\n";
    }

    //
    // Optional property selectors at 39C54 and 39C50.
    //
    if (filter & (1u << 16))
    {
        append("ORG:", contact.organization);
    }

    if (filter & (1u << 8))
    {
        append("EMAIL;TYPE=internet:", contact.email);
    }

    append("END:", "VCARD");

    return card;
}
}
