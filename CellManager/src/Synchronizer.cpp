/*++

Module Name:

    Synchronizer.cpp

Abstract:

    The queue that keeps the work of the CellManager objects in order.

--*/

#include "pch.h"

Synchronizer::Synchronizer() :
    m_refCount(1), m_lock{}, m_running(false), m_deleteWhenDone(false), m_ownerThreadId(0)
{
    InitializeCriticalSection(&m_lock);
}

Synchronizer::~Synchronizer()
{
    DeleteCriticalSection(&m_lock);
}

void Synchronizer::AddRef()
{
    InterlockedIncrement(&m_refCount);
}

void Synchronizer::Release()
{
    if (InterlockedDecrement(&m_refCount) == 0)
    {
        //
        // The last object may go while its own work runs. Then EnqueueEvent
        // deletes the synchronizer when the queue is empty.
        //
        EnterCriticalSection(&m_lock);
        bool running = m_running;
        m_deleteWhenDone = running;
        LeaveCriticalSection(&m_lock);
        if (!running)
        {
            delete this;
        }
    }
}

void Synchronizer::EnqueueEvent(
    SynchronizedObject *object, unsigned int eventId, void *arg1, void *arg2, void *arg3)
{
    bool deleteThis = false;

    object->AddRef();
    EnterCriticalSection(&m_lock);
    if (m_running)
    {
        m_queue.push_back({object, eventId, arg1, arg2, arg3});
    }
    else
    {
        m_running = true;
        m_ownerThreadId = GetCurrentThreadId();
        LeaveCriticalSection(&m_lock);

        object->Dispatch((int)eventId, arg1, arg2, arg3);
        object->Release();

        EnterCriticalSection(&m_lock);
        while (!m_queue.empty())
        {
            QueueRecord record = m_queue.front();
            m_queue.pop_front();
            LeaveCriticalSection(&m_lock);

            record.object->Dispatch((int)record.eventId, record.arg1, record.arg2, record.arg3);
            record.object->Release();

            EnterCriticalSection(&m_lock);
        }
        deleteThis = m_deleteWhenDone;
        m_running = false;
        m_ownerThreadId = 0;
    }
    LeaveCriticalSection(&m_lock);
    if (deleteThis)
    {
        delete this;
    }
}

SynchronizedObject::SynchronizedObject(Synchronizer *synchronizer) :
    m_synchronizer(synchronizer)
{
    if (synchronizer != nullptr)
    {
        synchronizer->AddRef();
    }
    else
    {
        m_synchronizer = new (std::nothrow) Synchronizer();
    }
}

SynchronizedObject::~SynchronizedObject()
{
    m_synchronizer->Release();
}
