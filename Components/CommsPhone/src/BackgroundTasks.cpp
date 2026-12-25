/*++

Module Name:

    BackgroundTasks.cpp

Abstract:

    The tasks that run without a window: missed calls, voicemail, and changes of the lines.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "WindowsPhone.h"
#include "VoicemailTrigger.h"

namespace CallsApp
{
static wchar_t const *const taskNames[] = {L"CallHistoryChanged", L"NewVoicemailMessage"};

static Windows::ApplicationModel::Background::IBackgroundTrigger ^
MakeTrigger(wchar_t const *name)
{
    if (name == taskNames[0])
    {
        return ref new Windows::ApplicationModel::Background::PhoneTrigger(
            Background::PhoneTriggerType::CallHistoryChanged, false);
    }
    try
    {
        return ref new Windows::ApplicationModel::Background::PhoneTrigger(
            Background::PhoneTriggerType::NewVoicemailMessage, false);
    }
    catch (Platform::InvalidArgumentException ^)
    {
    } // current builds of Windows
    IUnknown *object = nullptr;
    __abi_ThrowIfFailed(CreateVoicemailTrigger(&object));
    auto trigger = dynamic_cast<Windows::ApplicationModel::Background::IBackgroundTrigger ^>(
        reinterpret_cast<Platform::Object ^>(object));
    object->Release();
    return trigger;
}

void
RegisterTasks()
{
    using namespace Windows::ApplicationModel::Background;
    std::vector<std::wstring> present;
    try
    {
        for (auto registered : BackgroundTaskRegistration::AllTasks)
        {
            present.push_back(Std(registered->Value->Name));
        }
    }
    catch (Platform::Exception ^)
    {
        return;
    }
    for (auto name : taskNames)
    {
        if (std::find(present.begin(), present.end(), name) != present.end())
        {
            continue;
        }
        try
        {
            auto builder = ref new BackgroundTaskBuilder();
            builder->Name = ref new String(name);
            builder->SetTrigger(MakeTrigger(name));
            builder->Register();
        }
        catch (Platform::Exception ^)
        {
        } // the lists still follow the phone while the app is open
    }
}

//
// The new messages of all lines
//
static task<int>
CountVoicemail()
{
    return create_task(PhoneCallManager::RequestStoreAsync())
        .then(
            [](PhoneCallStore ^store)
            {
                auto watcher = store->RequestLineWatcher();
                auto ids = std::make_shared<std::vector<Platform::Guid>>();
                concurrency::task_completion_event<void> done;
                watcher->LineAdded +=
                    ref new WF::TypedEventHandler<PhoneLineWatcher ^, PhoneLineWatcherEventArgs ^>(
                        [ids](PhoneLineWatcher ^, PhoneLineWatcherEventArgs ^args)
                        { ids->push_back(args->LineId); });
                watcher->EnumerationCompleted +=
                    ref new WF::TypedEventHandler<PhoneLineWatcher ^, Platform::Object ^>(
                        [done](PhoneLineWatcher ^, Platform::Object ^) { done.set(); });
                watcher->Start();
                return create_task(done).then(
                    [watcher, ids]
                    {
                        watcher->Stop();
                        std::vector<task<PhoneLine ^>> lines;
                        for (auto id : *ids)
                        {
                            lines.push_back(create_task(PhoneLine::FromIdAsync(id)));
                        }
                        return concurrency::when_all(lines.begin(), lines.end());
                    });
            })
        .then(
            [](std::vector<PhoneLine ^> lines)
            {
                int count = 0;
                for (auto line : lines)
                {
                    if (line && line->Voicemail)
                    {
                        count += (std::max)(line->Voicemail->MessageCount, 0);
                    }
                }
                return count;
            });
}

static void
TellVoicemail(int count)
{
    if (count)
    {
        ShowVoicemail(count);
    }
    UpdateTile(-1, count);
}

static task<void>
ReadMissedCalls()
{
    return create_task(PhoneCallHistoryManager::RequestStoreAsync(
                           PhoneCallHistoryStoreAccessType::AllEntriesReadWrite))
        .then(
            [](PhoneCallHistoryStore ^store)
            {
                return store ? create_task(store->GetEntryReader()->ReadBatchAsync())
                             : concurrency::task_from_result<
                                   WFC::IVectorView<PhoneCallHistoryEntry ^> ^>(nullptr);
            })
        .then(
            [](WFC::IVectorView<PhoneCallHistoryEntry ^> ^entries)
            {
                if (!entries)
                {
                    return;
                }
                std::vector<Call> missed;
                for (auto entry : entries)
                {
                    if (!entry->IsSeen && (entry->IsMissed || entry->IsSuppressed))
                    {
                        missed.push_back(ReadCall(entry));
                    }
                }
                TellMissedCalls(missed);
            });
}

bool
RunTask(Windows::ApplicationModel::Activation::BackgroundActivatedEventArgs ^args)
{
    auto instance = args->TaskInstance;
    auto name = Std(instance->Task->Name);
    auto deferral = instance->GetDeferral();
    if (name == taskNames[1])
    {
        auto details = dynamic_cast<Background::PhoneNewVoicemailMessageTriggerDetails ^>(
            instance->TriggerDetails);
        if (details)
        {
            TellVoicemail(details->VoicemailCount);
            deferral->Complete();
            return true;
        }
        //
        // Current builds of Windows no longer have the class of the details.
        //
        CountVoicemail().then(
            [deferral](task<int> count)
            {
                try
                {
                    TellVoicemail(count.get());
                }
                catch (Platform::Exception ^)
                {
                }
                deferral->Complete();
            });
        return true;
    }
    if (name != taskNames[0])
    {
        deferral->Complete();
        return false;
    }
    ReadMissedCalls().then(
        [deferral](task<void> done)
        {
            try
            {
                done.get();
            }
            catch (Platform::Exception ^)
            {
            }
            deferral->Complete();
        });
    return true;
}

} // namespace CallsApp
