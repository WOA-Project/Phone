/*++

Module Name:

    TaskSetup.cpp

Abstract:

    Registers the background tasks and the app itself as the one that gets new messages.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "State.h"
#include "Tasks.h"
#include "Tiles.h"

namespace Microsoft::Apps::Messaging
{
namespace WAB = Windows::ApplicationModel::Background;

wchar_t const TimerTask[] = L"TimerBackgroundTask";
wchar_t const LineTask[] = L"PhoneLinePropertyChangedBackgroundTask";
wchar_t const ServicingTask[] = L"ServicingCompleteBackgroundTask";
wchar_t const TimeZoneTask[] = L"TimeZoneChangedBackgroundTask";

static wchar_t const MessageTask[] = L"ChatMessageNotification";
static wchar_t const IsDefault[] = L"HasRegisteredAsDefaultApp";
static unsigned const TimerMinutes = 15; // Windows does not take less

static WAB::IBackgroundTaskRegistration ^
FindTask(wchar_t const *name)
{
    for (auto registered : WAB::BackgroundTaskRegistration::AllTasks)
    {
        if (registered->Value->Name == ref new String(name))
        {
            return registered->Value;
        }
    }
    return nullptr;
}

static void
Register(wchar_t const *name,
         std::function<WAB::IBackgroundTrigger ^()> trigger)
{
    try
    {
        if (!FindTask(name))
        {
            auto builder = ref new WAB::BackgroundTaskBuilder();
            builder->Name = ref new String(name);
            builder->SetTrigger(trigger());
            builder->Register();
        }
    }
    catch (Platform::Exception ^error)
    {
        Note((std::wstring(name) + L" " + std::to_wstring(error->HResult)).c_str());
    } // the lists still follow the messages while the app is open
}

static void
Unregister(wchar_t const *name)
{
    if (auto task = FindTask(name))
    {
        task->Unregister(false);
    }
}

static Task<bool>
MayRunTasks()
{
    using Status = WAB::BackgroundAccessStatus;
    auto status = co_await WAB::BackgroundExecutionManager::RequestAccessAsync();
    co_return status != Status::Unspecified && status != Status::DeniedBySystemPolicy &&
        status != Status::DeniedByUser && static_cast<int>(status) != 3; // the old Denied
}

static void
RegisterMessageTask()
{
    Register(MessageTask, [] { return ref new WAB::ChatMessageNotificationTrigger(); });
}

Task<void>
RegisterTasks()
{
    if (!co_await MayRunTasks())
    {
        Note(L"no background tasks allowed");
        co_return;
    }
    RegisterMessageTask();
    Register(L"ToastNotificationHistoryChanged",
             [] { return ref new WAB::ToastNotificationHistoryChangedTrigger(); });
    Register(L"ToastNotificationAction",
             [] { return ref new WAB::ToastNotificationActionTrigger(); });
    Register(L"RcsEndUserMessageAvailable",
             [] { return ref new WAB::RcsEndUserMessageAvailableTrigger(); });
    Register(TimeZoneTask, []
             { return ref new WAB::SystemTrigger(WAB::SystemTriggerType::TimeZoneChange, false); });
    Register(ServicingTask, []
             { return ref new WAB::SystemTrigger(WAB::SystemTriggerType::ServicingComplete, false); });
    if (!IsSet(IsDefault, false))
    {
        Register(TimerTask, [] { return ref new WAB::TimeTrigger(TimerMinutes, false); });
    }
}

Task<void>
WatchLines(bool watch)
{
    if (!watch)
    {
        Unregister(LineTask);
    }
    else if (co_await MayRunTasks())
    {
        Register(LineTask,
                 []
                 {
                     return ref new WAB::PhoneTrigger(
                         Windows::ApplicationModel::Calls::Background::PhoneTriggerType::LineChanged,
                         false);
                 });
    }
}

Task<void>
EnsureDefault()
{
    auto const notFound = static_cast<int>(0x80070490); // ERROR_NOT_FOUND
    if (IsSet(IsDefault, false))
    {
        co_return;
    }
    auto done = false;
    try
    {
        done = co_await Store().BecomeDefault(false);
    }
    catch (Platform::Exception ^error)
    {
        Note((L"not the default app " + std::to_wstring(error->HResult)).c_str());
        if (error->HResult == notFound)
        {
            RegisterMessageTask(); // Windows only takes an app that has this task
        }
    }
    if (done)
    {
        Unregister(TimerTask);
        Unregister(LineTask);
        SetSetting(IsDefault, true);
    }
}

Task<void>
SetUp()
{
    if (!co_await Store().Open())
    {
        co_return;
    }
    co_await RegisterTasks();
    co_await EnsureDefault();
    auto hasLine = false;
    try
    {
        hasLine = co_await Store().BecomeDefault(true);
    }
    catch (Platform::Exception ^error)
    {
        Note((L"not the default app " + std::to_wstring(error->HResult)).c_str());
    }
    if (hasLine && (co_await Store().Lines()).size() > 1 && !co_await LinkTiles(false))
    {
        Note(L"the tiles stay linked");
    }
    co_await RemovePrivateData();
}
} // namespace Microsoft::Apps::Messaging
