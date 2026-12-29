/*++

Module Name:

    WwanTimerWrapper.h

Abstract:

    Timers that are told apart by a number.

--*/

#pragma once

//
// The original keeps them in the timer list of the WWAN service, which has the
// interface as context and the number of the timer as second parameter of the
// callback. Here each number is a timer of the thread pool.
//
class WwanTimerWrapper
{
public:
    typedef void (*CALLBACK_ROUTINE)(const GUID *interfaceId, ULONG timerId);

    WwanTimerWrapper() = default;
    ~WwanTimerWrapper();
    WwanTimerWrapper(const WwanTimerWrapper&) = delete;
    WwanTimerWrapper& operator=(const WwanTimerWrapper&) = delete;

    ULONG CreateTimer(const GUID *interfaceId, CALLBACK_ROUTINE callback);

    //
    // Stops all timers and waits for callbacks that already run.
    //
    void DeleteTimer();

    ULONG StartTimer(ULONG timerId, int seconds);
    void StopTimer(ULONG timerId);

private:
    struct Timer
    {
        WwanTimerWrapper *Owner;
        ULONG Id;
        PTP_TIMER Handle;
    };

    static void CALLBACK OnExpired(PTP_CALLBACK_INSTANCE instance, void *context, PTP_TIMER timer);
    static void Close(Timer *timer);

    SRWLOCK m_lock = SRWLOCK_INIT;
    std::map<ULONG, std::unique_ptr<Timer>> m_timers;
    GUID m_interfaceId = {};
    CALLBACK_ROUTINE m_callback = nullptr;
    bool m_isInitialized = false;
};
