/*++

Module Name:

    ModemWatch.cpp

Abstract:

    See ModemWatch.h.

Environment:

    User mode, ARM64. Runs inside the SMS router service

--*/

#include "ModemWatch.h"
#include "PhoneInterface.h"
#include <vector>

namespace
{
const DWORD SourcePnp = 4;
const DWORD InterfaceArrival = 0;
const DWORD InterfaceRemoval = 1;
}

void ModemWatch::Start(WwanNotificationCallback callback, void *context)
{
    Stop();
    AcquireSRWLockExclusive(&m_lock);
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, CellManagerKey, 0, KEY_READ, &m_key) == ERROR_SUCCESS)
    {
        m_changed = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        m_wait = (m_changed != nullptr) ? CreateThreadpoolWait(OnChange, this, nullptr) : nullptr;
        if ((m_wait != nullptr) && Arm())
        {
            m_callback = callback;
            m_context = context;
        }
    }
    ReleaseSRWLockExclusive(&m_lock);
}

void ModemWatch::Stop()
{
    AcquireSRWLockExclusive(&m_lock);
    const PTP_WAIT wait = m_wait;
    const HANDLE changed = m_changed;
    const HKEY key = m_key;
    m_wait = nullptr;
    m_changed = nullptr;
    m_key = nullptr;
    m_callback = nullptr;
    m_context = nullptr;
    m_waiting.clear();
    ReleaseSRWLockExclusive(&m_lock);

    if (wait != nullptr)
    {
        SetThreadpoolWait(wait, nullptr, nullptr);
        WaitForThreadpoolWaitCallbacks(wait, TRUE);
        CloseThreadpoolWait(wait);
    }
    if (key != nullptr)
    {
        RegCloseKey(key);
    }
    if (changed != nullptr)
    {
        CloseHandle(changed);
    }
}

void ModemWatch::Add(const GUID& interfaceId)
{
    AcquireSRWLockExclusive(&m_lock);
    if (m_callback != nullptr)
    {
        try
        {
            m_waiting.insert(interfaceId);
        }
        catch (const std::bad_alloc&)
        {
            // the modem stays as it is until it comes again
        }
    }
    ReleaseSRWLockExclusive(&m_lock);
}

bool ModemWatch::Remove(const GUID& interfaceId)
{
    AcquireSRWLockExclusive(&m_lock);
    const bool wasWaiting = (m_waiting.erase(interfaceId) != 0);
    ReleaseSRWLockExclusive(&m_lock);
    return wasWaiting;
}

//
// A change only sets the event once. With the lock held.
//
bool ModemWatch::Arm()
{
    if (RegNotifyChangeKeyValue(m_key, TRUE, REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_LAST_SET | REG_NOTIFY_THREAD_AGNOSTIC,
                                m_changed, TRUE) != ERROR_SUCCESS)
    {
        return false;
    }
    SetThreadpoolWait(m_wait, m_changed, nullptr);
    return true;
}

VOID CALLBACK ModemWatch::OnChange(PTP_CALLBACK_INSTANCE, void *context, PTP_WAIT, TP_WAIT_RESULT)
{
    ModemWatch *const watch = static_cast<ModemWatch *>(context);
    AcquireSRWLockExclusive(&watch->m_lock);
    if (watch->m_wait != nullptr)
    {
        watch->Arm(); // before looking, so that no change is lost
    }
    ReleaseSRWLockExclusive(&watch->m_lock);

    try
    {
        watch->Tell();
    }
    catch (const std::bad_alloc&)
    {
        // with the next change
    }
}

//
// The router asks about the modem from inside the callback, so the lock is free by then.
//
void ModemWatch::Tell()
{
    AcquireSRWLockShared(&m_lock);
    const WwanNotificationCallback callback = m_callback;
    void *const context = m_context;
    std::vector<GUID> found;
    try
    {
        for (const GUID& interfaceId : m_waiting)
        {
            if (HasCan(interfaceId))
            {
                found.push_back(interfaceId);
            }
        }
    }
    catch (const std::bad_alloc&)
    {
        ReleaseSRWLockShared(&m_lock);
        throw;
    }
    ReleaseSRWLockShared(&m_lock);

    if (!found.empty() && HasCellularApi())
    {
        for (const GUID& interfaceId : found)
        {
            //
            // Two changes in a row come on two threads
            //
            if (!Remove(interfaceId))
            {
                continue;
            }
            WwanNotification notification = {SourcePnp, InterfaceRemoval, interfaceId, 0, nullptr};
            callback(&notification, context);
            notification.Code = InterfaceArrival;
            callback(&notification, context);
        }
    }
}
