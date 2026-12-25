/*++

Module Name:

    PrivateData.cpp

Abstract:

    Removes the messages, calls and contacts that Skype left behind. It was a part of this app until
    the Anniversary Update.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "State.h"
#include "Tasks.h"

namespace Microsoft::Apps::Messaging
{
static wchar_t const Removed[] = L"PrivateTransportDataRemoved";
static wchar_t const Failures[] = L"PrivateTransportDataRemovalFailureCount";
static unsigned const MostFailures = 10;

static Task<bool>
Succeeds(Task<void> work,
         wchar_t const *what)
{
    try
    {
        co_await work;
        co_return true;
    }
    catch (Platform::Exception ^error)
    {
        Note((std::wstring(what) + L" not removed " + std::to_wstring(error->HResult)).c_str());
    }
    co_return false;
}

Task<void>
RemovePrivateData()
{
    auto counted = dynamic_cast<Platform::IBox<unsigned> ^>(Setting(Failures));
    auto failures = counted ? counted->Value : 0;
    if (IsSet(Removed, false) || failures >= MostFailures)
    {
        co_return;
    }
    //
    // Each of them is tried, whatever happens to the others.
    //
    auto messages = co_await Succeeds(Store().DeletePrivateMessages(), L"messages");
    auto calls = co_await Succeeds(Store().DeleteOwnCalls(), L"calls");
    auto contacts = co_await Succeeds(Store().DeleteOwnContacts(), L"contacts");
    if (messages && calls && contacts)
    {
        SetSetting(Removed, true);
    }
    else
    {
        SetSetting(Failures, ref new Platform::Box<unsigned>(failures + 1));
    }
}
} // namespace Microsoft::Apps::Messaging
