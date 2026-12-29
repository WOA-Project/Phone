/*++

Module Name:

    WorkQueue.cpp

Abstract:

    Works off posted calls one after the other on a thread of the thread pool. See DeferredCall.h.

Environment:

    User mode, ARM64

--*/

#include "DeferredCall.h"
#include "EventSinks.h"
#include <list>

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;

namespace
{
//
// A call can offer this to hear that it was thrown out of the queue without having run
//
MIDL_INTERFACE("16f7789f-46bb-4124-aba3-266a56d464c2")
IDroppedCall : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnDropped(IUnknown *context) = 0; // 3
};

class WorkQueue
    : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IWorkQueue>
{
public:
    ~WorkQueue();
    HRESULT Initialize();

    IFACEMETHODIMP Clear() override;
    IFACEMETHODIMP ClearAndWait() override;
    IFACEMETHODIMP Shutdown() override;
    IFACEMETHODIMP Wait() override;
    IFACEMETHODIMP Post(IDeferredCall *call, IUnknown *context) override;

private:
    struct Entry
    {
        ComPtr<IDeferredCall> Call;
        ComPtr<IUnknown> Context;
    };

    static void CALLBACK OnWork(PTP_CALLBACK_INSTANCE instance, void *context, PTP_WORK work);
    void Run();
    void DropAll(bool forever);

    CriticalSection m_lock;
    std::list<Entry> m_entries;
    Entry *m_running = nullptr;
    bool m_submitted = false;
    bool m_shutDown = false;
    PTP_WORK m_work = nullptr;
};
}

HRESULT CreateWorkQueue(IWorkQueue **queue)
{
    ComPtr<WorkQueue> made = Make<WorkQueue>();
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = made->Initialize();
    if (FAILED(hr))
    {
        return hr;
    }
    *queue = made.Detach();
    return S_OK;
}

//
// The owner has to call Shutdown before the last Release. The work holds no reference.
//
WorkQueue::~WorkQueue()
{
    if (m_work != nullptr)
    {
        CloseThreadpoolWork(m_work);
    }
}

HRESULT WorkQueue::Initialize()
{
    m_work = CreateThreadpoolWork(OnWork, this, nullptr);
    return m_work != nullptr ? S_OK : HRESULT_FROM_WIN32(GetLastError());
}

IFACEMETHODIMP WorkQueue::Post(IDeferredCall *call, IUnknown *context)
{
    ScopedLock lock(m_lock);
    if (m_shutDown)
    {
        return HRESULT_FROM_WIN32(ERROR_CANCELLED);
    }
    try
    {
        m_entries.push_back({ call, context });
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }
    if (!m_submitted)
    {
        SubmitThreadpoolWork(m_work);
        m_submitted = true;
    }
    return S_OK;
}

IFACEMETHODIMP WorkQueue::Clear()
{
    DropAll(false);
    return S_OK;
}

IFACEMETHODIMP WorkQueue::ClearAndWait()
{
    DropAll(false);
    return Wait();
}

IFACEMETHODIMP WorkQueue::Shutdown()
{
    DropAll(true);
    return Wait();
}

IFACEMETHODIMP WorkQueue::Wait()
{
    if (m_work != nullptr)
    {
        WaitForThreadpoolWorkCallbacks(m_work, FALSE);
    }
    return S_OK;
}

void CALLBACK WorkQueue::OnWork(PTP_CALLBACK_INSTANCE, void *context, PTP_WORK)
{
    //
    // With no other reference the queue is being destroyed
    //
    WorkQueue *queue = static_cast<WorkQueue*>(context);
    if (queue->AddRef() > 1)
    {
        queue->Run();
        queue->Release();
    }
}

void WorkQueue::Run()
{
    Entry running;
    EnterCriticalSection(m_lock.Get());
    while (!m_entries.empty())
    {
        running = m_entries.front();
        m_entries.pop_front();
        m_running = &running;
        LeaveCriticalSection(m_lock.Get());

        running.Call->Run(running.Context.Get());

        EnterCriticalSection(m_lock.Get());
    }
    m_running = nullptr;
    m_submitted = false;
    LeaveCriticalSection(m_lock.Get());
}

//
// The call that runs is asked to stop, those that wait are told that they will not run
//
void WorkQueue::DropAll(bool forever)
{
    std::list<Entry> dropped;
    {
        ScopedLock lock(m_lock);
        if (forever)
        {
            m_shutDown = true;
        }
        dropped.swap(m_entries);
        if (m_running != nullptr)
        {
            m_running->Call->Cancel(m_running->Context.Get());
        }
    }
    for (const Entry &entry : dropped)
    {
        ComPtr<IDroppedCall> call;
        if (SUCCEEDED(entry.Call.As(&call)))
        {
            call->OnDropped(entry.Context.Get());
        }
    }
}
