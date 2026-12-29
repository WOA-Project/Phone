/*++

Module Name:

    WorkQueue.cpp

Abstract:

    Commands that run one after another on a thread of the thread pool. This is the queue of
    PhoneTopology in audiosrv.dll 23595.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "WorkQueue.h"

WorkQueue::WorkQueue()
{
    InitializeCriticalSection(&m_lock);
}

WorkQueue::~WorkQueue()
{
    DeleteCriticalSection(&m_lock);
}

HRESULT WorkQueue::Add(WorkItem *item)
{
    if (item == nullptr)
    {
        return E_OUTOFMEMORY;
    }

    Lock lock(m_lock);
    if (!m_running)
    {
        AddRef();
        if (!TrySubmitThreadpoolCallback(ThreadProc, this, nullptr))
        {
            const DWORD error = GetLastError();
            Release();
            lock.Leave();
            delete item;
            return HRESULT_FROM_WIN32(error);
        }
        m_running = true;
    }
    if (m_last != nullptr)
    {
        m_last->Next = item;
    }
    else
    {
        m_first = item;
    }
    m_last = item;
    return S_OK;
}

void CALLBACK WorkQueue::ThreadProc(PTP_CALLBACK_INSTANCE, void *context)
{
    const auto queue = static_cast<WorkQueue *>(context);
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    queue->Run();
    queue->Release();
    if (SUCCEEDED(hr))
    {
        CoUninitialize();
    }
}

void WorkQueue::Run()
{
    for (;;)
    {
        WorkItem *item;
        {
            Lock lock(m_lock);
            item = m_first;
            if (item == nullptr)
            {
                m_running = false;
                return;
            }
        }

        item->Process();

        {
            Lock lock(m_lock);
            m_first = item->Next;
            if (m_first == nullptr)
            {
                m_last = nullptr;
            }
        }
        delete item;
    }
}
