/*++

Module Name:

    VerbPicker.h

Abstract:

    Parameters and results of the People picker in CallsCore. The caller
    supplies the localized title, line capability and result data. These
    routines do not launch an application or open a contact store.

Environment:

    Windows Runtime app, ARM64 (C++/CX), and offline native tests.

--*/

#pragma once

#include <initializer_list>
#include <string>

namespace CallsApp
{
namespace VerbPicker
{

constexpr wchar_t Uri[] = L"ms-people:verbpicker?";
constexpr wchar_t Family[] = L"Microsoft.People_8wekyb3d8bbwe";
constexpr wchar_t FavoritesTitle[] = L"IDS_FAVORITES_CONTACTCHOOSER_TITLE";

/*++

Routine Description:

    Emit the ValueSet in the order used by CallsCore. The phonebook
    passes an empty title. Favorites passes the localized resource.

    The capability is DoesCellularLineExist. The neighboring property,
    DoesLineSupportingDialExist, is a different check.

--*/

template <typename Writer>
void
WriteParameters(Writer &writer,
                bool cellularLineExists,
                std::wstring const &title)
{
    if (!title.empty())
    {
        writer.Text(L"PickerTitle", title);
    }

    if (cellularLineExists)
    {
        writer.Strings(L"DesiredFields", {L"Voip", L"PhoneNumber"});
    }
    else
    {
        writer.Strings(L"DesiredFields", {L"Voip"});
    }

    writer.Strings(L"InvokeOptions", {L"SkypeSearchEnabled", L"GALSearchEnabled"});
    writer.Null(L"FilterByPackageFamilyName");
    writer.Text(L"RelevanceContext", L"PhoneCallTo");
}

enum class Kind
{
    None,
    Phone,
    Voip
};

struct Selection
{
    Kind kind = Kind::None;

    std::wstring contactId;
    std::wstring verb;
    std::wstring number;
    std::wstring family;
    bool video = false;
};

inline bool
HasPhoneNumber(Selection const &selection)
{
    return selection.kind == Kind::Phone && !selection.number.empty();
}

/*++

Routine Description:

    A failed or empty result yields no selection. In a populated result
    the presence of PackageFamilyNames chooses the VoIP path. It reads
    only the first family and never interprets PhoneNumber or VerbType.

    The reader performs required lookups. A missing required key or an
    empty package array must not silently produce a phone selection.

--*/

template <typename Reader>
Selection
ReadSelection(Reader const &reader)
{
    Selection result;

    if (!reader.Succeeded() || reader.Empty())
    {
        return result;
    }

    result.contactId = reader.Text(L"ContactId");
    if (reader.Contains(L"PackageFamilyNames"))
    {
        result.kind = Kind::Voip;
        result.family = reader.FirstString(L"PackageFamilyNames");
    }
    else
    {
        result.kind = Kind::Phone;
        result.number = reader.Text(L"PhoneNumber");
        result.verb = reader.Text(L"VerbType");
        result.video = result.verb == L"VideoCall";
    }

    return result;
}

} // namespace VerbPicker
} // namespace CallsApp
