/*++

Module Name:

    Synchronizer.h

Abstract:

    Runs the work of a group of objects one piece after the other, without a
    thread of its own: whoever adds work while nothing runs, runs it.

--*/

#pragma once

class SynchronizedObject;

class Synchronizer
{
public:
    Synchronizer();

    void AddRef();
    void Release();

    //
    // Calls Dispatch of the object, now or after what is already queued.
    //
    void EnqueueEvent(SynchronizedObject *object, unsigned int eventId, void *arg1, void *arg2, void *arg3);

    //
    // The thread that runs the work, 0 if nothing runs.
    //
    DWORD GetOwnerThreadId() const { return m_ownerThreadId; }

    bool IsRunning() const { return *(const volatile bool *)&m_running; }

private:
    struct QueueRecord
    {
        SynchronizedObject *object;
        unsigned int eventId;
        void *arg1;
        void *arg2;
        void *arg3;
    };

    ~Synchronizer();

    volatile LONG m_refCount;           // 0x00
    CRITICAL_SECTION m_lock;            // 0x08
    bool m_running;                     // 0x30
    bool m_deleteWhenDone;              // 0x31
    std::deque<QueueRecord> m_queue;    // 0x38
    DWORD m_ownerThreadId;              // 0x60
};

class SynchronizedObject
{
public:
    //
    // Without a synchronizer the object makes its own.
    //
    explicit SynchronizedObject(Synchronizer *synchronizer);
    virtual ~SynchronizedObject();

    virtual void Dispatch(int eventId, void *arg1, void *arg2, void *arg3) = 0;
    virtual ULONG STDMETHODCALLTYPE AddRef() = 0;
    virtual ULONG STDMETHODCALLTYPE Release() = 0;

    Synchronizer *GetSynchronizer() const { return m_synchronizer; }

protected:
    void EnqueueEvent(unsigned int eventId, void *arg1 = nullptr, void *arg2 = nullptr, void *arg3 = nullptr)
    {
        m_synchronizer->EnqueueEvent(this, eventId, arg1, arg2, arg3);
    }

    bool IsSynchronized() const { return m_synchronizer->GetOwnerThreadId() == GetCurrentThreadId(); }

    Synchronizer *m_synchronizer;       // 0x08
};

namespace cellular
{
//
// A critical section held for as long as the object lives.
//
class SmartCriticalSection
{
public:
    explicit SmartCriticalSection(CRITICAL_SECTION *lock) : m_lock(lock), m_left(false)
    {
        EnterCriticalSection(m_lock);
    }

    ~SmartCriticalSection()
    {
        Leave();
    }

    void Leave()
    {
        if (!m_left)
        {
            LeaveCriticalSection(m_lock);
            m_left = true;
        }
    }

    SmartCriticalSection(const SmartCriticalSection&) = delete;
    SmartCriticalSection& operator=(const SmartCriticalSection&) = delete;

private:
    CRITICAL_SECTION *m_lock;
    bool m_left;
};
}
