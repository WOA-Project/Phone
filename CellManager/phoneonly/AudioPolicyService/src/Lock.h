/*++

Module Name:

    Lock.h

Abstract:

    Hold a lock until the end of the block.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>

class Lock
{
    CRITICAL_SECTION& m_section;

public:
    explicit Lock(CRITICAL_SECTION& section) : m_section(section)
    {
        EnterCriticalSection(&m_section);
    }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
    ~Lock()
    {
        LeaveCriticalSection(&m_section);
    }
};

class SharedLock
{
    SRWLOCK& m_lock;

public:
    explicit SharedLock(SRWLOCK& lock) : m_lock(lock)
    {
        AcquireSRWLockShared(&m_lock);
    }
    SharedLock(const SharedLock&) = delete;
    SharedLock& operator=(const SharedLock&) = delete;
    ~SharedLock()
    {
        ReleaseSRWLockShared(&m_lock);
    }
};

class ExclusiveLock
{
    SRWLOCK& m_lock;

public:
    explicit ExclusiveLock(SRWLOCK& lock) : m_lock(lock)
    {
        AcquireSRWLockExclusive(&m_lock);
    }
    ExclusiveLock(const ExclusiveLock&) = delete;
    ExclusiveLock& operator=(const ExclusiveLock&) = delete;
    ~ExclusiveLock()
    {
        ReleaseSRWLockExclusive(&m_lock);
    }
};
