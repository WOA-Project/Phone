/*++

Module Name:

    IncomingCallRingtoneManagerObject.h

Abstract:

    The class behind IRingtoneManager

Environment:

    User mode, ARM64

--*/

#pragma once
#include <wrl/client.h>
#include "EventSinks.h"
#include "IncomingCallRingtoneManager.h"
#include "OneShotTimer.h"
#include "PhoneSettings.h"
#include "PresenterObject.h"
#include "RingtonePlayer.h"
#include "Text.h"

class IncomingCallRingtoneManager
    : public PresenterObject<IRingtoneManager, ICallInfoItemListener, IOneShotTimerEvents>
{
public:
    IncomingCallRingtoneManager() = default;
    HRESULT Initialize(ICallInfoItem *incoming, ICallInfoItem *current, IPresenterDispatcher *dispatcher); // slot 11  18005e4e0

    IFACEMETHODIMP QueryInterface(REFIID iid, void **object) override;

    IFACEMETHODIMP Shutdown() override;
    IFACEMETHODIMP Advise(IRingtoneManagerEvents *events) override;
    IFACEMETHODIMP Unadvise(IRingtoneManagerEvents *events) override;
    IFACEMETHODIMP Stop() override;
    IFACEMETHODIMP SetCurrentCall(ICallInfoItem *call) override;
    IFACEMETHODIMP_(BOOL) IsRinging() override;
    IFACEMETHODIMP Ring(ICallInfoItem *call) override;

    IFACEMETHODIMP OnCallInfoChanged(ICallInfoItem *item, CallInfoChange change) override;
    IFACEMETHODIMP OnTimer(IOneShotTimer *timer) override;

private:
    enum class State : DWORD
    {
        Idle = 0,           // or the first timer runs
        LookingUp = 1,      // the second timer runs
        Playing = 2,
        Stopped = 3,
        ShutDown = 4,
    };

    enum class Sound : DWORD
    {
        OfCaller = 0,       // the call has a ringtone of its own
        Default = 1,
        CallWaiting = 2,    // there is another call
        None = 3,
    };

    ~IncomingCallRingtoneManager();

    HRESULT SetIncomingCall(ICallInfoItem *call, bool isFirst);                 // 18005e660
    void ForgetIncomingCall();                                                  // 18005e8e8
    HRESULT NotifyRinging();                                                    // slot 13  18005ef30
    HRESULT HandleCallChange(ICallInfoItem *item, CallInfoChange change);       // 18005f2c0
    HRESULT Refresh();                                                          // slot 17  18005ff90

    HRESULT StartDelayTimer();                                                  // 18005f790
    HRESULT StartWaitTimer();                                                   // 18005f880
    HRESULT CreateTimer(DWORD milliseconds, Microsoft::WRL::ComPtr<IOneShotTimer> &timer); // slots 14, 15
    void StopTimer(Microsoft::WRL::ComPtr<IOneShotTimer> &timer);               // 18005fb20, 18005fbc8
    void HandleTimer(IOneShotTimer *timer);                                     // slot 16  18005f580
    void OnDelayOver();                                                         // 18005f970
    void OnWaitOver();                                                          // 18005fa50

    HRESULT GetSound(ICallInfoItem *call, Sound *sound, Text *ringtone);        // slot 18  18005fc70
    bool CanPlayNow();                                                          // slot 19  18005fe10
    bool IsOnLineOfCurrentCall();                                               // 18005feb0
    HRESULT GetCallWaitingTone(const GUID *line, Text *tone);                   // 1800609e0
    HRESULT GetVoiceText(Text *text);
    HRESULT Play();                                                             // 180060150
    HRESULT PlaySound(PCWSTR sound, const Text &ringtone, const Text &voiceText);
    HRESULT StopSound();                                                        // 180060870

    Microsoft::WRL::ComPtr<ICallInfoItem> m_incoming;                           // 0x028
    Microsoft::WRL::ComPtr<ICallInfoItem> m_current;                            // 0x030
    Microsoft::WRL::ComPtr<IOneShotTimer> m_delayTimer;                         // 0x038
    Microsoft::WRL::ComPtr<IOneShotTimer> m_waitTimer;                          // 0x040
    ShellSettings m_shellSettings;                                              // 0x048
    TestSettings m_testSettings;                                                // 0x3a0
    BOOL m_areListenersTold = FALSE;                                            // 0x770
    State m_state = State::Idle;                                                // 0x774
    Sound m_sound = Sound::None;                                                // 0x778
    CriticalSection m_lock;                                                     // 0x780
    Microsoft::WRL::ComPtr<IPresenterDispatcher> m_dispatcher;                  // 0x7a8
    Microsoft::WRL::ComPtr<IRingtonePlayer> m_player;                           // 0x7b0
    BOOL m_isShutDown = TRUE;                                                   // 0x7b8
    EventSinks<IRingtoneManagerEvents> m_sinks;                                 // 0x7c0
};
