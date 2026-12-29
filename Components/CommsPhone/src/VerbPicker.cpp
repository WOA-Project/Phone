/*++

Module Name:

    VerbPicker.cpp

Abstract:

    Launch the People picker for the phonebook or speed dial. Keep the
    user's selected number, contact and voice or video verb together.

Environment:

    Windows Runtime app, ARM64 (C++/CX).

--*/

#include "ViewModelHelpers.h"
#include "VerbPickerAdapter.h"

namespace CallsApp
{
namespace VerbPicker
{

using concurrency::task;
using Windows::ApplicationModel::Calls::PhoneCallMedia;
using Windows::ApplicationModel::Calls::PhoneDialOptions;
using Windows::ApplicationModel::Calls::PhoneLine;
using Windows::System::Launcher;
using Windows::System::LaunchUriResult;

using AddFavorite = std::function<void(Selection const &, std::wstring const &)>;
using CompareNumbers = BOOL(WINAPI *)(PCWSTR, PCWSTR, BOOL);

static void
AddNumber(Selection const &selection,
          AddFavorite const &add)
{
    auto store = Phone().PickerContactStore();
    if (!store)
    {
        return;
    }

    create_task(store->GetContactAsync(Str(selection.contactId)))
        .then(
            [selection, add](task<Contact ^> lookup)
            {
                try
                {
                    auto contact = lookup.get();
                    auto name = contact ? contact->DisplayName : Text(L"IDS_UNKNOWN_CALLERID");
                    add(selection, ReadText(name));
                }
                catch (Platform::Exception ^)
                {
                    Note(L"Speed dial contact lookup failed");
                }
            },
            concurrency::task_continuation_context::use_current());
}

/*++

Routine Description:

    CallsCore attaches the raw contact whose phone field matches the
    selected number. If the optional lookup fails, the original code
    continues with just the selected number and media.

--*/

static task<Contact ^>
FindDialContact(Selection const &selection)
{
    static const HMODULE module =
        LoadLibraryExW(L"PhoneUtil.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    static const auto compare = module ? reinterpret_cast<CompareNumbers>(
                                             GetProcAddress(module, "ComparePhoneNumbers"))
                                       : nullptr;

    auto store = Phone().PickerContactStore();
    if (!store || !compare)
    {
        return concurrency::task_from_result<Contact ^>(nullptr);
    }

    auto context = concurrency::task_continuation_context::use_current();
    return create_task(store->GetContactAsync(Str(selection.contactId)))
        .then(
            [store, selection, context](Contact ^aggregate) -> task<Contact ^>
            {
                if (!aggregate)
                {
                    return concurrency::task_from_result<Contact ^>(nullptr);
                }

                auto raw = store->AggregateContactManager->FindRawContactsAsync(aggregate);
                return create_task(raw).then(
                    [selection](WFC::IVectorView<Contact ^> ^contacts) -> Contact ^
                    {
                        for (auto contact : contacts)
                        {
                            for (auto phone : contact->Phones)
                            {
                                auto number = phone->Number;
                                if (number && compare(number->Data(), selection.number.c_str(),
                                                      FALSE))
                                {
                                    return contact;
                                }
                            }
                        }

                        return nullptr;
                    },
                    context);
            },
            context);
}

static void
DialNumber(PhoneLine ^line,
           Selection const &selection,
           Contact ^contact)
{
    try
    {
        auto options = ref new PhoneDialOptions();
        options->Number = Str(selection.number);
        options->Media = selection.video ? PhoneCallMedia::AudioAndVideo : PhoneCallMedia::Audio;
        if (contact)
        {
            options->Contact = contact;
        }

        line->DialWithOptions(options);
    }
    catch (Platform::Exception ^)
    {
        Note(L"Phonebook line could not dial the selected number");
    }
}

static void
DialSelection(Selection const &selection)
{
    auto id = Platform::Guid(App()->OutgoingPhoneLineId());
    auto context = concurrency::task_continuation_context::use_current();

    create_task(PhoneLine::FromIdAsync(id))
        .then(
            [selection, context](task<PhoneLine ^> opened)
            {
                PhoneLine ^line = nullptr;

                try
                {
                    line = opened.get();
                }
                catch (Platform::Exception ^)
                {
                    Note(L"Phonebook line unavailable");
                }

                if (!line)
                {
                    return;
                }

                auto lookup = concurrency::task_from_result<Contact ^>(nullptr);
                try
                {
                    lookup = FindDialContact(selection);
                }
                catch (Platform::Exception ^)
                {
                    Note(L"Phonebook contact lookup unavailable");
                }

                lookup.then(
                    [line, selection](task<Contact ^> found)
                    {
                        Contact ^contact = nullptr;
                        try
                        {
                            contact = found.get();
                        }
                        catch (Platform::Exception ^)
                        {
                            Note(L"Phonebook contact lookup failed");
                        }

                        DialNumber(line, selection, contact);
                    },
                    context);
            },
            context);
}

/*++

Routine Description:

    Both commands use the same targeted URI and value set. An empty
    result makes no change. A provider selection requires the separate
    CallsPresenters path. Its remote ID must never reach the phone line.

--*/

static void
LaunchPicker(AddFavorite const &add)
{
    try
    {
        auto title = add ? Text(FavoritesTitle) : nullptr;
        auto request = PrepareRequest(App()->DoesCellularLineExist(), title);
        auto launch = Launcher::LaunchUriForResultsAsync(request.uri, request.options,
                                                         request.data);
        create_task(launch).then(
            [add](task<LaunchUriResult ^> completed)
            {
                try
                {
                    auto selection = ReadSelection(Response{completed.get()});
                    if (!HasPhoneNumber(selection))
                    {
                        return;
                    }

                    if (add)
                    {
                        AddNumber(selection, add);
                    }
                    else
                    {
                        DialSelection(selection);
                    }
                }
                catch (Platform::Exception ^)
                {
                    Note(L"People picker result unavailable");
                }
            },
            concurrency::task_continuation_context::use_current());
    }
    catch (Platform::Exception ^)
    {
        Note(L"People picker unavailable");
    }
}

void
LaunchPhonebook()
{
    LaunchPicker(nullptr);
}

void
LaunchFavorites(AddFavorite add)
{
    LaunchPicker(add);
}

} // namespace VerbPicker
} // namespace CallsApp
