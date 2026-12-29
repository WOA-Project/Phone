/*++

Module Name:

    VerbPickerAdapter.h

Abstract:

    Project the People picker parameters and results onto Windows Runtime
    types. No launcher, store request or navigation is issued here.

Environment:

    Windows Runtime app, ARM64 (C++/CX).

--*/

#pragma once

#include "Pch.h"
#include "VerbPicker.h"

namespace CallsApp
{
namespace VerbPicker
{

namespace Contacts = Windows::ApplicationModel::Contacts;

inline std::wstring
ReadText(String ^value)
{
    return value ? Std(value) : std::wstring();
}

struct Parameters
{
    WFC::ValueSet ^values = ref new WFC::ValueSet();

    void
    Text(wchar_t const *key,
         std::wstring const &value)
    {
        values->Insert(ref new String(key), Str(value));
    }

    void
    Strings(wchar_t const *key,
            std::initializer_list<wchar_t const *> entries)
    {
        auto array = ref new Platform::Array<String ^>(static_cast<unsigned>(entries.size()));
        unsigned index = 0;

        for (auto entry : entries)
        {
            array[index++] = ref new String(entry);
        }

        values->Insert(ref new String(key), WF::PropertyValue::CreateStringArray(array));
    }

    void
    Null(wchar_t const *key)
    {
        values->Insert(ref new String(key), nullptr);
    }
};

struct Request
{
    WF::Uri ^uri;
    Windows::System::LauncherOptions ^options;
    WFC::ValueSet ^data;
};

inline Request
PrepareRequest(bool cellularLineExists,
               String ^title)
{
    Request request;
    Parameters parameters;

    request.uri = ref new WF::Uri(ref new String(Uri));
    request.options = ref new Windows::System::LauncherOptions();
    request.options->TargetApplicationPackageFamilyName = ref new String(Family);

    WriteParameters(parameters, cellularLineExists, ReadText(title));
    request.data = parameters.values;
    return request;
}

struct Response
{
    Windows::System::LaunchUriResult ^result;

    bool
    Succeeded() const
    {
        return result && result->Status == Windows::System::LaunchUriStatus::Success;
    }

    bool
    Empty() const
    {
        return !result->Result || result->Result->Size == 0;
    }

    bool
    Contains(wchar_t const *key) const
    {
        return result->Result->HasKey(ref new String(key));
    }

    std::wstring
    Text(wchar_t const *key) const
    {
        auto value = result->Result->Lookup(ref new String(key));
        return ReadText(safe_cast<String ^>(value));
    }

    std::wstring
    FirstString(wchar_t const *key) const
    {
        auto value = result->Result->Lookup(ref new String(key));
        auto strings = safe_cast<Platform::IBoxArray<String ^> ^>(value)->Value;
        return ReadText(strings[0]);
    }
};

void
LaunchPhonebook();

void
LaunchFavorites(std::function<void(Selection const &, std::wstring const &)> add);

} // namespace VerbPicker
} // namespace CallsApp
