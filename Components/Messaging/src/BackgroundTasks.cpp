/*++

Module Name:

    BackgroundTasks.cpp

Abstract:

    What the tasks do that Windows starts without a window: new messages and the answers to them,
    a line that changed, a new version of the app and a new time zone.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Items.h"
#include "Notifications.h"
#include "Sync.h"
#include "Tasks.h"
#include "Texts.h"
#include "Tiles.h"

namespace Microsoft::Apps::Messaging
{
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

/*++

Routine Description:

    Only runs with one tile for each SIM: the name of a line that is new, has another name or
    another state of the network.

--*/

static Task<void>
OnLine(Windows::ApplicationModel::Calls::Background::PhoneLineChangedTriggerDetails ^details)
{
    using namespace Windows::ApplicationModel::Calls::Background;
    if (IsSet(L"IsLinkedMode", true))
    {
        co_return;
    }
    if (details->ChangeType != PhoneLineChangeKind::Added &&
        !details->HasLinePropertyChanged(PhoneLineProperties::DisplayName) &&
        !details->HasLinePropertyChanged(PhoneLineProperties::NetworkState))
    {
        Note(L"nothing of the line that the tiles show");
        co_return;
    }
    if (co_await Store().Open())
    {
        co_await RefreshTiles();
    }
}

/*++

Routine Description:

    The app was updated. The original also switches the sync of messages off here, because its
    servers were about to go.

--*/

static Task<void>
OnServiced()
{
    try
    {
        if (co_await Store().Open())
        {
            co_await RefreshTiles();
        }
        co_await Windows::ApplicationModel::Background::BackgroundExecutionManager::
            RequestAccessAsync();
    }
    catch (Platform::Exception ^error)
    {
        Note((L"after the update " + std::to_wstring(error->HResult)).c_str());
    }
    if (Sync().IsPresent())
    {
        co_await Sync().SetOn(false);
    }
}

static Task<void>
Run(String ^name,
    Object ^details)
{
    if (name == ref new String(TimerTask))
    {
        co_await EnsureDefault();
    }
    else if (name == ref new String(ServicingTask))
    {
        co_await OnServiced();
    }
    else if (name == ref new String(TimeZoneTask))
    {
        Store().Tell(Change::Clock, L"");
    }
    else if (auto line = dynamic_cast<
                 Windows::ApplicationModel::Calls::Background::PhoneLineChangedTriggerDetails ^>(
                 details))
    {
        co_await OnLine(line);
    }
    else if (auto message = dynamic_cast<WAC::ChatMessageNotificationTriggerDetails ^>(details))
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
    Note((L"task " + Std(instance->Task->Name)).c_str());
    Run(instance->Task->Name, instance->TriggerDetails)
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
