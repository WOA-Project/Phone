/*++

Module Name:

    SerialWorkQueue.cpp

Abstract:

    Runs functions one after another on a thread of its own, now or after some time. CSerialWorkQueue of the phone.

Environment:

    User mode, ARM64. Runs inside the Windows Audio service

--*/

#include "SerialWorkQueue.h"
#include <exception>

namespace
{
HRESULT LastError()
{
    const DWORD error = GetLastError();
    return (error != ERROR_SUCCESS) ? HRESULT_FROM_WIN32(error) : E_FAIL;
}

void Run(const SerialWorkQueue::Function& function)
{
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    try
    {
        function();
    }
    catch (const std::exception&)
    {
        // Out of memory. The audio service goes on without this change.
    }
    if (SUCCEEDED(hr))
    {
        CoUninitialize();
    }
}
}

SerialWorkQueue::~SerialWorkQueue()
{
    Close();
}

HRESULT SerialWorkQueue::Open()
{
    m_pool = CreateThreadpool(nullptr);
    if (m_pool == nullptr)
    {
        return LastError();
    }
    m_group = CreateThreadpoolCleanupGroup();
    if ((m_group == nullptr) || !SetThreadpoolThreadMinimum(m_pool, 1))
    {
        const HRESULT hr = LastError();
        Close();
        return hr;
    }
    SetThreadpoolThreadMaximum(m_pool, 1);
    InitializeThreadpoolEnvironment(&m_environment);
    SetThreadpoolCallbackPool(&m_environment, m_pool);
    SetThreadpoolCallbackCleanupGroup(&m_environment, m_group, [](void *context, void *) {
        delete static_cast<Function *>(context);
    });

    AcquireSRWLockExclusive(&m_lock);
    m_closed = false;
    ReleaseSRWLockExclusive(&m_lock);
    return S_OK;
}

void SerialWorkQueue::Close()
{
    AcquireSRWLockExclusive(&m_lock);
    const bool wasClosed = m_closed;
    m_closed = true;
    ReleaseSRWLockExclusive(&m_lock);

    if (m_group != nullptr)
    {
        if (!wasClosed)
        {
            CloseThreadpoolCleanupGroupMembers(m_group, TRUE, nullptr);
            DestroyThreadpoolEnvironment(&m_environment);
        }
        CloseThreadpoolCleanupGroup(m_group);
        m_group = nullptr;
    }
    if (m_pool != nullptr)
    {
        CloseThreadpool(m_pool);
        m_pool = nullptr;
    }
}

HRESULT SerialWorkQueue::Add(Function function)
{
    auto stored = std::make_unique<Function>(std::move(function));
    HRESULT hr = S_OK;
    AcquireSRWLockShared(&m_lock);
    if (m_closed)
    {
        hr = E_ABORT;
    }
    else if (TrySubmitThreadpoolCallback(
                 [](PTP_CALLBACK_INSTANCE, void *context) {
                     const std::unique_ptr<Function> call(static_cast<Function *>(context));
                     Run(*call);
                 },
                 stored.get(), &m_environment))
    {
        stored.release();
    }
    else
    {
        hr = LastError();
    }
    ReleaseSRWLockShared(&m_lock);
    return hr;
}

HRESULT SerialWorkQueue::AddLater(DWORD milliseconds, Function function, std::unique_ptr<Timer>& timer)
{
    auto created = std::make_unique<Timer>();
    created->m_function = std::move(function);
    HRESULT hr = S_OK;
    AcquireSRWLockShared(&m_lock);
    if (m_closed)
    {
        hr = E_ABORT;
    }
    else
    {
        //
        // Not in the cleanup group, since the timer belongs to the caller, who deletes it before the pool goes
        //
        TP_CALLBACK_ENVIRON environment;
        InitializeThreadpoolEnvironment(&environment);
        SetThreadpoolCallbackPool(&environment, m_pool);
        created->m_timer = CreateThreadpoolTimer(Timer::Callback, created.get(), &environment);
        if (created->m_timer == nullptr)
        {
            hr = LastError();
        }
        DestroyThreadpoolEnvironment(&environment);
    }
    ReleaseSRWLockShared(&m_lock);
    if (FAILED(hr))
    {
        return hr;
    }

    ULARGE_INTEGER due;
    due.QuadPart = static_cast<ULONGLONG>(-10000LL * static_cast<LONGLONG>(milliseconds));
    FILETIME time = {due.LowPart, due.HighPart};
    SetThreadpoolTimer(created->m_timer, &time, 0, 0);
    timer = std::move(created);
    return S_OK;
}

void CALLBACK SerialWorkQueue::Timer::Callback(PTP_CALLBACK_INSTANCE, void *context, PTP_TIMER)
{
    Run(static_cast<Timer *>(context)->m_function);
}

SerialWorkQueue::Timer::~Timer()
{
    if (m_timer != nullptr)
    {
        SetThreadpoolTimer(m_timer, nullptr, 0, 0);
        WaitForThreadpoolTimerCallbacks(m_timer, TRUE);
        CloseThreadpoolTimer(m_timer);
    }
}
