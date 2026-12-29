/*++

Module Name:

    WorkQueue.h

Abstract:

    Commands that run one after another on a thread of the thread pool.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include "Object.h"
#include <exception>
#include <memory>
#include <type_traits>
#include <utility>

class Lock
{
    CRITICAL_SECTION *m_section;

public:
    explicit Lock(CRITICAL_SECTION& section) : m_section(&section)
    {
        EnterCriticalSection(m_section);
    }

    ~Lock()
    {
        Leave();
    }

    void Leave()
    {
        if (m_section != nullptr)
        {
            LeaveCriticalSection(m_section);
            m_section = nullptr;
        }
    }
};

//
// Runs commands one after another on a thread of the thread pool. A command stays in the
// list until it is done.
//
struct WorkItem
{
    WorkItem *Next = nullptr;
    virtual ~WorkItem() = default;
    virtual void Process() = 0;
};

class WorkQueue : public Object<IUnknown>
{
    CRITICAL_SECTION m_lock;
    WorkItem *m_first = nullptr;
    WorkItem *m_last = nullptr;
    bool m_running = false;

    ~WorkQueue();
    static void CALLBACK ThreadProc(PTP_CALLBACK_INSTANCE instance, void *context);
    void Run();

public:
    WorkQueue();
    HRESULT Add(WorkItem *item); // takes the item, also if it fails

    //
    // Calls the function for each waiting command, the newest first, until it returns true.
    //
    template <class Function>
    bool FindNewest(Function function)
    {
        Lock lock(m_lock);
        bool found = false;
        for (WorkItem *end = nullptr; !found && (end != m_first);)
        {
            WorkItem *item = m_first;
            while (item->Next != end)
            {
                item = item->Next;
            }
            found = function(item);
            end = item;
        }
        return found;
    }

    template <class Function>
    HRESULT AddFunction(Function function)
    {
        struct Item : WorkItem
        {
            Function Call;
            explicit Item(Function&& call) : Call(static_cast<Function&&>(call))
            {
            }
            void Process() override
            {
                Call();
            }
        };
        return Add(new (std::nothrow) Item(static_cast<Function&&>(function)));
    }
};

//
// Runs a function on a thread that may wait.
//
template <class Function>
HRESULT RunLater(Function&& function)
{
    using Stored = std::decay_t<Function>;
    auto stored = std::make_unique<Stored>(std::forward<Function>(function));
    const auto callback = [](PTP_CALLBACK_INSTANCE instance, void *context) {
        CallbackMayRunLong(instance);
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        std::unique_ptr<Stored> call(static_cast<Stored *>(context));
        try
        {
            (*call)();
        }
        catch (const std::exception&)
        {
        }
        call.reset();
        if (SUCCEEDED(hr))
        {
            CoUninitialize();
        }
    };
    if (!TrySubmitThreadpoolCallback(callback, stored.get(), nullptr))
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    stored.release();
    return S_OK;
}

template <class T>
struct Reference // for functions that run later
{
    T *Object;

    explicit Reference(T *object) : Object(object)
    {
        if (Object != nullptr)
        {
            Object->AddRef();
        }
    }
    Reference(const Reference& other) : Reference(other.Object)
    {
    }
    Reference& operator=(const Reference&) = delete;
    ~Reference()
    {
        SafeRelease(Object);
    }
};
