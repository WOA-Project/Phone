/*++

Module Name:

    SerialWorkQueue.h

Abstract:

    Runs functions one after another on a thread of its own, now or after some time. CSerialWorkQueue of the phone.

Environment:

    User mode, ARM64. Runs inside the Windows Audio service

--*/

#pragma once
#include <windows.h>
#include <functional>
#include <memory>

class SerialWorkQueue
{
    PTP_POOL m_pool = nullptr;
    PTP_CLEANUP_GROUP m_group = nullptr;
    TP_CALLBACK_ENVIRON m_environment;
    SRWLOCK m_lock = SRWLOCK_INIT; // against work that comes while the queue closes
    bool m_closed = true;

public:
    using Function = std::function<void()>;

    //
    // A function that runs once when its time is up. Deleting the timer waits for it.
    //
    class Timer
    {
        friend class SerialWorkQueue;
        PTP_TIMER m_timer = nullptr;
        Function m_function;

        static void CALLBACK Callback(PTP_CALLBACK_INSTANCE instance, void *context, PTP_TIMER timer);

    public:
        Timer() = default;
        Timer(const Timer&) = delete;
        Timer& operator=(const Timer&) = delete;
        ~Timer();
    };

    SerialWorkQueue() = default;
    SerialWorkQueue(const SerialWorkQueue&) = delete;
    SerialWorkQueue& operator=(const SerialWorkQueue&) = delete;
    ~SerialWorkQueue();

    HRESULT Open();
    void Close(); // waits for the function that runs and forgets the others

    HRESULT Add(Function function);
    HRESULT AddLater(DWORD milliseconds, Function function, std::unique_ptr<Timer>& timer);
};
