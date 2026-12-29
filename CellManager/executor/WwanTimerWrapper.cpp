/*++

Module Name:

    WwanTimerWrapper.cpp

Abstract:

    Timers that are told apart by a number.

--*/

#include "pch.h"
#include "CellService.h"
#include "WwanTypes.h"
#include "WwanTimerWrapper.h"

WwanTimerWrapper::~WwanTimerWrapper()
{
    DeleteTimer();
}

ULONG WwanTimerWrapper::CreateTimer(const GUID *interfaceId, CALLBACK_ROUTINE callback)
{
    AcquireSRWLockExclusive(&m_lock);
    m_interfaceId = *interfaceId;
    m_callback = callback;
    m_isInitialized = true;
    ReleaseSRWLockExclusive(&m_lock);

    WwanLog::Info("WwanTimerWrapper::CreateTimer", interfaceId, L" Timer Creation Completed.");
    return ERROR_SUCCESS;
}

void WwanTimerWrapper::DeleteTimer()
{
    std::map<ULONG, std::unique_ptr<Timer>> timers;

    AcquireSRWLockExclusive(&m_lock);
    const bool wasInitialized = m_isInitialized;
    m_isInitialized = false;
    timers.swap(m_timers);
    ReleaseSRWLockExclusive(&m_lock);

    if (wasInitialized)
    {
        //
        // Not under the lock: the callback of a timer may wait for it.
        //
        for (const auto& timer : timers)
        {
            Close(timer.second.get());
        }
        WwanLog::Info("WwanTimerWrapper::DeleteTimer", nullptr, L" Timer Stop Completed");
        WwanLog::Info("WwanTimerWrapper::DeleteTimer", nullptr, L" Timer Deinitialization Completed");
    }
}

ULONG WwanTimerWrapper::StartTimer(ULONG timerId, int seconds)
{
    ULONG error = ERROR_SUCCESS;

    AcquireSRWLockExclusive(&m_lock);
    if (!m_isInitialized)
    {
        error = ERROR_INVALID_STATE;
    }
    else
    {
        try
        {
            std::unique_ptr<Timer>& timer = m_timers[timerId];
            if (timer == nullptr)
            {
                auto newTimer = std::make_unique<Timer>(Timer{this, timerId, nullptr});
                newTimer->Handle = CreateThreadpoolTimer(OnExpired, newTimer.get(), nullptr);
                if (newTimer->Handle == nullptr)
                {
                    error = GetLastError();
                    m_timers.erase(timerId);
                }
                else
                {
                    timer = std::move(newTimer);
                }
            }

            if (error == ERROR_SUCCESS)
            {
                ULARGE_INTEGER dueTime;
                dueTime.QuadPart = (ULONGLONG)(-(LONGLONG)seconds * 10000000);
                FILETIME fileTime = {dueTime.LowPart, dueTime.HighPart};
                SetThreadpoolTimer(timer->Handle, &fileTime, 0, 0);
            }
        }
        catch (const std::bad_alloc&)
        {
            m_timers.erase(timerId);
            error = ERROR_NOT_ENOUGH_MEMORY;
        }
    }
    ReleaseSRWLockExclusive(&m_lock);

    if (error != ERROR_SUCCESS)
    {
        WwanLog::Error(
            "WwanTimerWrapper::StartTimer", nullptr, L"Timer (ID = %d) Start failed [%d]", timerId, error);
        MicrosoftTelemetryAssertTriggeredNoArgs();
    }
    else
    {
        WwanLog::Info("WwanTimerWrapper::StartTimer", nullptr, L" Timer (ID = %d) Start Completed", timerId);
    }
    return error;
}

void WwanTimerWrapper::StopTimer(ULONG timerId)
{
    std::unique_ptr<Timer> timer;

    AcquireSRWLockExclusive(&m_lock);
    const auto found = m_timers.find(timerId);
    if (found != m_timers.end())
    {
        timer = std::move(found->second);
        m_timers.erase(found);
    }
    ReleaseSRWLockExclusive(&m_lock);

    if (timer != nullptr)
    {
        Close(timer.get());
    }
    WwanLog::Info("WwanTimerWrapper::StopTimer", nullptr, L" Timer (%d) Stop Completed", timerId);
}

void WwanTimerWrapper::Close(Timer *timer)
{
    SetThreadpoolTimer(timer->Handle, nullptr, 0, 0);
    WaitForThreadpoolTimerCallbacks(timer->Handle, TRUE);
    CloseThreadpoolTimer(timer->Handle);
}

void CALLBACK WwanTimerWrapper::OnExpired(PTP_CALLBACK_INSTANCE, void *context, PTP_TIMER)
{
    const Timer *timer = static_cast<const Timer *>(context);
    timer->Owner->m_callback(&timer->Owner->m_interfaceId, timer->Id);
}
