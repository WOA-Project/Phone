/*++

Module Name:

    BackgroundTasks.cpp

Abstract:

    The tasks that run without a window: new messages and the answers to them.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Items.h"
#include "Notifications.h"
#include "Texts.h"
#include "Tiles.h"

namespace Microsoft::Apps::Messaging
{
namespace WAB = Windows::ApplicationModel::Background;

static wchar_t const *const taskNames[] = {
    L"ChatMessageNotification",
    L"ToastNotificationAction",
    L"ToastNotificationHistoryChanged",
    L"RcsEndUserMessageAvailable",
};

static WAB::IBackgroundTrigger ^
MakeTrigger(wchar_t const *name)
{
    if (name == taskNames[0])
    {
        return ref new WAB::ChatMessageNotificationTrigger();
    }
    if (name == taskNames[1])
    {
        return ref new WAB::ToastNotificationActionTrigger();
    }
    if (name == taskNames[3])
    {
        return ref new WAB::RcsEndUserMessageAvailableTrigger();
    }
    return ref new WAB::ToastNotificationHistoryChangedTrigger();
}

void
RegisterTasks()
{
    std::set<std::wstring> present;
    try
    {
        for (auto registered : WAB::BackgroundTaskRegistration::AllTasks)
        {
            present.insert(Std(registered->Value->Name));
        }
    }
    catch (Platform::Exception ^)
    {
        return;
    }
    for (auto name : taskNames)
    {
        if (present.count(name))
        {
            continue;
        }
        try
        {
            auto builder = ref new WAB::BackgroundTaskBuilder();
            builder->Name = ref new String(name);
            builder->SetTrigger(MakeTrigger(name));
            builder->Register();
        }
        catch (Platform::Exception ^)
        {
            Note(name);
        } // the lists still follow the messages while the app is open
    }
}

static Task<void>
OnMessage(WAC::ChatMessageNotificationTriggerDetails ^details)
{
    auto toast = details->ShouldDisplayToast;
    auto id = Std(details->ChatMessage->Id);
    if (!co_await Store().Open())
    {
        co_return;
    }
    auto found = co_await Store().GetMessage(id);
    if (toast && !found.empty() && !found[0].quiet)
    {
        co_await ShowMessage(found[0]);
    }
    co_await UpdateBadge();
}

/*++

Routine Description:

    An answer that was written into the notification goes to everybody in the conversation.

--*/

static Task<void>
OnAnswer(Windows::UI::Notifications::ToastNotificationActionTriggerDetail ^details)
{
    auto arguments = ReadArguments(Std(details->Argument));
    auto typed = dynamic_cast<String ^>(details->UserInput->HasKey(L"QuickActionInput")
                                            ? details->UserInput->Lookup(L"QuickActionInput")
                                            : nullptr);
    if (arguments[L"type"] != L"reply" || typed->IsEmpty() || !co_await Store().Open())
    {
        co_return;
    }
    auto found = co_await Store().GetConversation(arguments[L"conversationid"]);
    if (found.empty())
    {
        co_return;
    }
    Message message;
    message.line = arguments[L"transportid"];
    message.to = found[0].people;
    message.body = Std(typed);
    if (found[0].group)
    {
        message.conversation = found[0].id;
    }
    CurrentLines() = co_await Store().Lines();
    message.rcs = co_await ServiceCarries(message, true, found[0].group, false);
    co_await SendAll(message);
    co_await Store().MarkRead(found[0].id);
    RemoveMessages(found[0].id);
    co_await UpdateBadge();
}

//
// The user cleared the notifications: the messages are still unread but no longer new.
//
static Task<void>
OnHistory(Windows::UI::Notifications::ToastNotificationHistoryChangedTriggerDetail ^details)
{
    using Windows::UI::Notifications::ToastHistoryChangedType;
    if (details->ChangeType == ToastHistoryChangedType::Cleared && co_await Store().Open())
    {
        co_await Store().MarkSeen();
        co_await UpdateBadge();
    }
}

static Task<void>
Run(Object ^details)
{
    if (auto message = dynamic_cast<WAC::ChatMessageNotificationTriggerDetails ^>(details))
    {
        co_await OnMessage(message);
    }
    else if (auto notice = dynamic_cast<WAC::RcsEndUserMessageAvailableTriggerDetails ^>(details))
    {
        ShowNotice(notice->Title, notice->Text);
    }
    else if (auto answer =
                 dynamic_cast<Windows::UI::Notifications::ToastNotificationActionTriggerDetail ^>(
                     details))
    {
        co_await OnAnswer(answer);
    }
    else if (auto history = dynamic_cast<
                 Windows::UI::Notifications::ToastNotificationHistoryChangedTriggerDetail ^>(
                 details))
    {
        co_await OnHistory(history);
    }
}

void
RunTask(Windows::ApplicationModel::Activation::BackgroundActivatedEventArgs ^args)
{
    auto instance = args->TaskInstance;
    auto deferral = instance->GetDeferral();
    Run(instance->TriggerDetails)
        .then(
            [deferral](Task<void> done)
            {
                try
                {
                    done.get();
                }
                catch (Platform::Exception ^)
                {
                }
                catch (std::exception const &)
                {
                }
                deferral->Complete();
            });
}
} // namespace Microsoft::Apps::Messaging
