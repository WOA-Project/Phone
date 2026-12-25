/*++

Module Name:

    ViewModelParts.cpp

Abstract:

    What the view models have in common: navigation, the phone, messages and links.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "ViewModelHelpers.h"

namespace CallsApp
{
Navigation &
Go()
{
    static Navigation navigation;
    return navigation;
}

IPhone &
Phone()
{
    static auto phone = CreatePhone();
    return *phone;
}

CallsAppViewModel ^
App()
{
    static auto app = ref new CallsAppViewModel();
    return app;
}

std::wstring
Escape(std::wstring const &text)
{
    return Std(WF::Uri::EscapeComponent(Str(text)));
}

void
ShowMessage(String ^title,
            std::wstring const &text,
            String ^close)
{
    auto dialog = ref new ViewsUtils::CallsContentDialog();
    dialog->Title = title;
    dialog->Content = Str(text);
    dialog->CloseButtonText = close;
    try
    {
        dialog->ShowAsync();
    }
    catch (Platform::Exception ^)
    {
    } // only one at a time
}

void
AskToDelete(wchar_t const *title,
            wchar_t const *text,
            wchar_t const *confirm,
            wchar_t const *cancel,
            std::function<void()> action)
{
    auto dialog = ref new ViewsUtils::CallsContentDialog();
    dialog->Title = Text(title);
    dialog->Content = Text(text);
    dialog->PrimaryButtonText = Text(confirm);
    dialog->SecondaryButtonText = Text(cancel);
    try
    {
        create_task(dialog->ShowAsync())
            .then(
                [action](concurrency::task<WUXC::ContentDialogResult> result)
                {
                    try
                    {
                        if (result.get() == WUXC::ContentDialogResult::Primary)
                        {
                            action();
                        }
                    }
                    catch (Platform::Exception ^)
                    {
                    }
                },
                concurrency::task_continuation_context::use_current());
    }
    catch (Platform::Exception ^)
    {
    }
}

void
Launch(std::wstring const &text)
{
    using namespace Windows::System;
    auto uri = ref new WF::Uri(Str(text));
    create_task(Launcher::QueryUriSupportAsync(uri, LaunchQuerySupportType::Uri))
        .then(
            [uri](concurrency::task<LaunchQuerySupportStatus> query)
            {
                auto status = LaunchQuerySupportStatus::Available;
                try
                {
                    status = query.get();
                }
                catch (Platform::Exception ^)
                {
                }
                if (status == LaunchQuerySupportStatus::AppNotInstalled ||
                    status == LaunchQuerySupportStatus::NotSupported)
                {
                    ShowMessage(nullptr, Std(Text(L"IDS_MESSAGEBOXCONTENT_APPNOTEXIST")),
                                Text(L"IDS_OK_CONFIRM"));
                }
                else
                {
                    Launcher::LaunchUriAsync(uri);
                }
            },
            concurrency::task_continuation_context::use_current());
}

} // namespace CallsApp
