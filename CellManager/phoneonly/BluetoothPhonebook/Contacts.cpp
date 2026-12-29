/*++

Module Name:

    Contacts.cpp

Abstract:

    Selects and sorts contacts for a phone book snapshot. The addresses
    refer to ContactProvider in BluetoothPbapSvc.dll, ARM64 build 19041.1.

--*/

#include "Contacts.h"
#include "Listing.h"
#include <algorithm>
#include <string_view>
#include <utility>

namespace phonebook
{
namespace
{
//
// ContactProvider::ShouldInclude (ECA8). Fold ASCII
// letters only and trim spaces on the candidate, leaving the query intact.
//
char Upper(char c) noexcept
{
    return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
}

bool SameLetter(char a, char b) noexcept
{
    return Upper(a) == Upper(b);
}

bool Prefix(std::string_view candidate, std::string_view search) noexcept
{
    while (!candidate.empty() && candidate.front() == ' ')
    {
        candidate.remove_prefix(1);
    }

    while (!candidate.empty() && candidate.back() == ' ')
    {
        candidate.remove_suffix(1);
    }

    return candidate.size() >= search.size() &&
           std::equal(search.begin(), search.end(), candidate.begin(), SameLetter);
}

std::string StripNumber(const std::string& value)
{
    std::string number;

    for (const auto c : value)
    {
        if (c != ' ' && c != '(' && c != ')' && c != '-' && c != '+')
        {
            number += c;
        }
    }

    return number;
}

bool NumberMatches(const std::string& candidate, const std::string& stripped)
{
    if (stripped.empty() || candidate.empty())
    {
        return false;
    }

    const auto number = StripNumber(candidate);

    if (std::search(number.begin(), number.end(), stripped.begin(), stripped.end(),
                    SameLetter) != number.end())
    {
        return true;
    }

    //
    // A longer query can include a prefix absent from the stored number.
    //
    return stripped.size() >= number.size() && detail::CheckText(number, true) > 5 &&
           stripped.compare(stripped.size() - number.size(), number.size(), number) == 0;
}

//
// ShouldIncludeAggregate (EA98) stops on the first matching constituent.
// GetContacts (E240) delegates number queries to FindAllMatchingAggregates.
// Without PIM we use the provider's own number comparison on supplied fields.
// Neither this nor the ordinal [DisplayName] ordering models PIM locale rules.
//
bool Matches(const ContactRow& row, const std::string& search, bool byNumber)
{
    if (byNumber)
    {
        const auto match = [&](const std::string& number)
        {
            return NumberMatches(number, search);
        };

        return match(row.card.cell) || match(row.card.home) || match(row.card.work) ||
               std::any_of(row.numbers.begin(), row.numbers.end(), match);
    }

    if (Prefix(row.card.formattedName, search))
    {
        return true;
    }

    std::string_view fields = row.card.name;

    while (!fields.empty())
    {
        const auto end = fields.find(';');

        if (Prefix(fields.substr(0, end), search))
        {
            return true;
        }

        if (end == std::string_view::npos)
        {
            break;
        }

        fields.remove_prefix(end + 1);
    }

    return std::any_of(row.names.begin(), row.names.end(), [&](const std::string& name)
    {
        return Prefix(name, search);
    });
}

//
// PickAttributeToShow (DF28) uses the resolved aggregate label, with this
// exact fallback on missing data. Input cards carry the label in FN.
//
std::string_view Label(const ContactRow& row) noexcept
{
    if (row.card.formattedName.empty())
    {
        return "(Unknown)";
    }

    return row.card.formattedName;
}

//
// AggregateComparator (10030) compares UTF-16 code units case sensitively.
// Valid UTF-8 already sorts in scalar order. Move U+E000..FFFF after the
// supplementary characters, whose high surrogates sort before U+E000.
//
unsigned Ordinal(unsigned char byte) noexcept
{
    return byte == 0xee || byte == 0xef ? byte + 7u : byte;
}

bool Before(std::string_view a, std::string_view b) noexcept
{
    return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y)
    {
        return Ordinal(static_cast<unsigned char>(x)) < Ordinal(static_cast<unsigned char>(y));
    });
}

class Selection final : public Snapshot
{
public:
    std::size_t Size() const noexcept override
    {
        return entries.size();
    }

    std::size_t FirstHandle() const noexcept override
    {
        return first;
    }

    std::string Name(std::size_t index) const override
    {
        return entries.at(index).label;
    }

    std::string Card(std::size_t index, std::uint64_t filter, bool version30) const override
    {
        return EncodeStub(entries.at(index).card, filter, version30);
    }

    //
    // GetVCardAt (F9E0) supplies just the name and number for special rows.
    //
    void Special(const StubContact& row, const std::string& label)
    {
        StubContact resolved;
        resolved.name = label;
        resolved.formattedName = label;
        resolved.cell = row.cell;
        entries.push_back({label, std::move(resolved)});
    }

    struct Entry
    {
        std::string label;
        StubContact card;
    };

    std::size_t first = 0;
    std::vector<Entry> entries;
};

const std::string& SpecialName(const StubContact& contact)
{
    return contact.formattedName.empty() ? contact.name : contact.formattedName;
}
}

//
// TakeSnapshot (E8F0) and GetContacts (E240). An empty authorized session
// bypasses this source entirely. StubContact has no photos to retain or emit.
//
std::unique_ptr<Snapshot> ContactBook::Open(Ticket identity, bool, const Request& query)
{
    if (!m_user || identity.user != m_user || !identity.device || !identity.request ||
        query.order > 2 || query.searchAttribute > 2)
    {
        return nullptr;
    }

    auto result = std::make_unique<Selection>();
    const auto& assistantName = SpecialName(assistant);
    const bool includeAssistant = !assistantName.empty() && !assistant.cell.empty();

    if (rows.empty() && !includeAssistant)
    {
        return result;
    }

    const bool filtering = !query.search.empty();
    const bool byNumber = filtering && query.searchAttribute == 1;

    detail::CheckText(query.search, true);
    const auto search = byNumber ? StripNumber(query.search) : query.search;
    const auto& ownerName = SpecialName(owner);

    if (!filtering || (byNumber ? NumberMatches(owner.cell, search) : Prefix(ownerName, search)))
    {
        result->Special(owner, ownerName);
    }
    else
    {
        //
        // GetCount (F7E0) and GetNextListing (FD80) reserve handle zero for the owner.
        //
        result->first = 1;
    }

    //
    // This special entry uses wcsstr(query, configured value) in both branches.
    //
    if (includeAssistant &&
        (!filtering || query.search.find(byNumber ? assistant.cell : assistantName) != std::string::npos))
    {
        result->Special(assistant, assistantName);
    }

    const auto key = [byNumber](const ContactRow& row) -> std::string_view
    {
        if (!byNumber && !row.displayName.empty())
        {
            return row.displayName;
        }

        return Label(row);
    };

    std::vector<const ContactRow *> selected;

    for (const auto& row : rows)
    {
        if (filtering && !Matches(row, search, byNumber))
        {
            continue;
        }

        detail::CheckText(row.card.formattedName, true);

        if (!byNumber && query.order == 1)
        {
            detail::CheckText(row.displayName, true);
        }

        selected.push_back(&row);
    }

    if (query.order == 1)
    {
        //
        // Preserve the supplied order for equal keys and leave the special
        // entries in front. Orders 0 and 2 use the original enumeration.
        //
        std::stable_sort(selected.begin(), selected.end(),
            [&](const ContactRow *a, const ContactRow *b)
            {
                return Before(key(*a), key(*b));
            });
    }

    //
    // Materialize only selected aggregates. An intervening source edit must
    // never make an old listing handle refer to a newly added contact.
    //
    for (const auto row : selected)
    {
        result->entries.push_back({std::string(Label(*row)), row->card});
    }

    return result;
}
}
