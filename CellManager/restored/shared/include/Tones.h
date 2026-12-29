/*++

Module Name:

    Tones.h

Abstract:

    The sounds of the phone service until 23595: PhoneTonesPlayer, CAudioPlaybackEvents and
    DTMFToneSequence. They were gone in 25346. AudioSes.dll still has the player behind them.

    The sounds themselves are event sounds of Windows ("ms-winsoundevent:..."). Desktop Windows
    never had those of the phone, without them nothing is heard.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include "WorkQueue.h"
#include <string>

//
// From AudioSes.dll
//
struct IAudioPlayback : IUnknown
{
    virtual void STDMETHODCALLTYPE Reserved3() = 0;
    virtual void STDMETHODCALLTYPE Reserved4() = 0;
    virtual void STDMETHODCALLTYPE Reserved5() = 0;
    virtual HRESULT STDMETHODCALLTYPE Cancel() = 0; // 6
};

struct IAudioPlaybackEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnNewState(int state) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE Reserved4(UINT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE Reserved5(UINT64) = 0;
};

struct IAudioPlayer : IUnknown
{
    virtual void STDMETHODCALLTYPE Reserved3() = 0;
    virtual void STDMETHODCALLTYPE Reserved4() = 0;
    virtual void STDMETHODCALLTYPE Reserved5() = 0;
    virtual HRESULT STDMETHODCALLTYPE PlayEvent(LPCWSTR sound, LPCWSTR text, float *volume,
                                                IAudioPlaybackEvents *events, IAudioPlayback **playback) = 0; // 6
};

// AudioPlayer.cpp
HRESULT CreateAudioPlayer(IAudioPlayer **player);

//
// Knows whether a sound is playing.
//
class PlaybackEvents : public Object<IAudioPlaybackEvents>
{
    const HANDLE m_finished;
    CRITICAL_SECTION m_lock;
    IAudioPlayback *m_playback = nullptr;

    ~PlaybackEvents();

public:
    PlaybackEvents();
    STDMETHODIMP QueryInterface(REFIID iid, void **object) override;
    STDMETHODIMP OnNewState(int state) override;
    STDMETHODIMP Reserved4(UINT64) override;
    STDMETHODIMP Reserved5(UINT64) override;

    bool IsValid() const;
    bool IsPlaying();
    void SetPlayback(IAudioPlayback *playback);
    HRESULT CancelIfPlaying();
    void Reset();
};

//
// Plays one sound at a time: a new one ends the old one. No call waits.
//
class TonePlayer : public Object<IUnknown>
{
    WorkQueue *const m_queue;
    PlaybackEvents *const m_events;
    IAudioPlayer *m_player = nullptr; // used by the queue only

    ~TonePlayer();
    void Play(const std::wstring& sound);

public:
    TonePlayer();
    HRESULT PlayEventSound(PCWSTR sound);
    HRESULT PlayDtmf(WCHAR digit);
    HRESULT Cancel();
};

//
// Digits one after another
//
class DigitSequence
{
    TonePlayer *const m_player;
    CRITICAL_SECTION m_lock;
    PTP_TIMER m_onTimer;
    PTP_TIMER m_offTimer;
    std::wstring m_digits;
    size_t m_next = 0;
    DWORD m_on = 0;
    DWORD m_off = 0;
    bool m_playing = false;

    static void CALLBACK OnTimer(PTP_CALLBACK_INSTANCE instance, void *context, PTP_TIMER timer);
    static void CALLBACK OffTimer(PTP_CALLBACK_INSTANCE instance, void *context, PTP_TIMER timer);

public:
    explicit DigitSequence(TonePlayer *player);
    ~DigitSequence();
    DigitSequence(const DigitSequence&) = delete;
    DigitSequence& operator=(const DigitSequence&) = delete;

    HRESULT Play(PCWSTR digits, DWORD on, DWORD off); // milliseconds
    void Stop();
};

//
// Names of tones. They are in the PhoneUtil.dll beside this module, that of Windows lost them.
//
enum CountryTone
{
    ToneBusy = 1,
    ToneRingback = 2
};

std::wstring CountryToneName(CountryTone tone, DWORD country); // 1 to 999, others: the usual tone
