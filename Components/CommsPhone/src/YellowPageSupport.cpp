/*++

Module Name:

    YellowPageSupport.cpp

Abstract:

    Recover LocalYellowPageSettings and the phone's provider discovery
    sequence. URI support and the user's enable switch are independent.

Environment:

    Windows Runtime app, ARM64 (C++/CX).

--*/

#include "YellowPageSupport.h"

namespace CallsApp
{
using Windows::Storage::ApplicationData;
using Windows::Storage::ApplicationDataCreateDisposition;
using Windows::System::Launcher;
using Windows::System::LaunchQuerySupportStatus;
using Windows::System::LaunchQuerySupportType;

static std::wstring
ReadString(WFC::IPropertySet ^values,
           String ^key)
{
    if (!values->HasKey(key))
    {
        return {};
    }

    auto text = safe_cast<String ^>(values->Lookup(key));
    return text ? Std(text) : std::wstring();
}

YellowPagePreference
ReadYellowPagePreference()
{
    auto local = ApplicationData::Current->LocalSettings;
    auto name = ref new String(YellowPageContainer);
    YellowPagePreference result;

    if (local->Containers->HasKey(name))
    {
        auto values = local->Containers->Lookup(name)->Values;
        auto enabled = ref new String(YellowPageEnabledKey);
        if (values->HasKey(enabled))
        {
            result.enabled = safe_cast<Platform::IBox<bool> ^>(values->Lookup(enabled))->Value;
        }

        result.provider.family = ReadString(values, ref new String(YellowPageFamilyKey));
        result.provider.name = ReadString(values, ref new String(YellowPageNameKey));
    }
    else if (local->Values->HasKey(L"YellowPageApp"))
    {
        //
        // Earlier ports used an empty family to record an explicit None.
        // Keep that choice when moving to the original settings container.
        //
        result.provider.family = ReadString(local->Values, L"YellowPageApp");
        result.enabled = !result.provider.family.empty();
        if (result.enabled)
        {
            result.provider.name = ReadString(local->Values, L"YellowPageAppName");
        }
    }

    return result;
}

void
WriteYellowPagePreference(YellowPagePreference const &preference)
{
    auto local = ApplicationData::Current->LocalSettings;
    auto container = local->CreateContainer(ref new String(YellowPageContainer),
                                            ApplicationDataCreateDisposition::Always);
    auto values = container->Values;
    values->Insert(ref new String(YellowPageEnabledKey),
                   WF::PropertyValue::CreateBoolean(preference.enabled));
    values->Insert(ref new String(YellowPageFamilyKey), Str(preference.provider.family));
    values->Insert(ref new String(YellowPageNameKey), Str(preference.provider.name));
}

static bool
SameProvider(YellowPageProvider const &a,
             YellowPageProvider const &b)
{
    return a.family == b.family && a.name == b.name;
}

/*++

Routine Description:

    Query the scheme first. Validate a saved package only if the scheme is
    supported. Fall back to the first handler when the package is missing.
    The settings picker also needs the complete list in registration order.

--*/

concurrency::task<YellowPageStatus>
QueryYellowPageSupport(bool includeHandlers)
{
    auto status = std::make_shared<YellowPageStatus>();
    status->preference = ReadYellowPagePreference();

    auto uri = ref new WF::Uri(ref new String(YellowPageBaseUri));
    auto context = concurrency::task_continuation_context::use_current();
    auto query = Launcher::QueryUriSupportAsync(uri, LaunchQuerySupportType::Uri);

    return concurrency::create_task(query)
        .then(
            [status, uri](LaunchQuerySupportStatus result) -> concurrency::task<bool>
            {
                status->available = result == LaunchQuerySupportStatus::Available;
                auto const &family = status->preference.provider.family;
                if (!status->available || family.empty())
                {
                    return concurrency::task_from_result(false);
                }

                auto target = Launcher::QueryUriSupportAsync(uri, LaunchQuerySupportType::Uri,
                                                              Str(family));
                return concurrency::create_task(target).then(
                    [](LaunchQuerySupportStatus support)
                    {
                        return support == LaunchQuerySupportStatus::Available;
                    });
            },
            context)
        .then(
            [status, includeHandlers, context](bool selected) -> concurrency::task<bool>
            {
                if (!status->available || (selected && !includeHandlers))
                {
                    return concurrency::task_from_result(selected);
                }

                auto handlers = Launcher::FindUriSchemeHandlersAsync(ref new String(YellowPageScheme));
                return concurrency::create_task(handlers).then(
                    [status, selected](WFC::IVectorView<Windows::ApplicationModel::AppInfo ^> ^apps)
                    {
                        for (auto app : apps)
                        {
                            auto name = app->DisplayInfo->DisplayName;
                            status->handlers.push_back(
                                {Std(app->PackageFamilyName), name ? Std(name) : std::wstring()});
                        }

                        return selected;
                    },
                    context);
            },
            context)
        .then(
            [status](bool selected)
            {
                auto current = ReadYellowPagePreference();
                if (current.enabled != status->preference.enabled ||
                    !SameProvider(current.provider, status->preference.provider))
                {
                    //
                    // The picker changed while a query was outstanding.
                    //
                    status->preference = current;
                    return *status;
                }

                auto resolved = ResolveYellowPageProvider(*status, selected);
                if (!SameProvider(current.provider, resolved.provider))
                {
                    WriteYellowPagePreference(resolved);
                }

                status->preference = resolved;
                return *status;
            },
            context);
}

} // namespace CallsApp
