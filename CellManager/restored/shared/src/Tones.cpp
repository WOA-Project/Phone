/*++

Module Name:

    Tones.cpp

Abstract:

    The sounds of the phone service, see Tones.h.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Tones.h"
#include "LineShim.h"

extern HMODULE g_module;

namespace
{
const IID IID_AudioPlaybackEvents = {
    0xea16d84e, 0x97ca, 0x45fa, {0x95, 0x47, 0x54, 0xb2, 0xa0, 0x5f, 0x85, 0x96}};

const DWORD CancelTimeout = 5000;
const size_t ToneNameSize = 256;

enum PlaybackState
{
    PlaybackStopped = 0,
    PlaybackStarting = 1,
    PlaybackRunning = 2,
    PlaybackFinished = 3,
    PlaybackFailed = 4
};

using GetCountryTone = HRESULT(STDAPICALLTYPE *)(int type, DWORD country, PWSTR name, size_t size);
using GetDefaultTone = PCWSTR(STDAPICALLTYPE *)(int type);
using GetDigitTone = PCWSTR(STDAPICALLTYPE *)(WCHAR digit);

void StartTimer(PTP_TIMER timer, DWORD milliseconds)
{
    LARGE_INTEGER due;
    due.QuadPart = -static_cast<LONGLONG>(milliseconds) * 10000;
    FILETIME time = {due.LowPart, static_cast<DWORD>(due.HighPart)};
    SetThreadpoolTimer(timer, &time, 0, 0);
}
}

std::wstring CountryToneName(CountryTone tone, DWORD country)
{
    static const auto forCountry = PhoneUtilFunction<GetCountryTone>("Get3GPPInCallToneForTypeAndMcc");
    static const auto usual = PhoneUtilFunction<GetDefaultTone>("Get3GPPInCallToneDefault");

    WCHAR name[ToneNameSize] = L"";
    if ((country >= 1) && (country <= 999) && (forCountry != nullptr) &&
        SUCCEEDED(forCountry(tone, country, name, ARRAYSIZE(name))))
    {
        return name;
    }
    PCWSTR found = (usual != nullptr) ? usual(tone) : nullptr;
    return (found != nullptr) ? found : L"";
}

PlaybackEvents::PlaybackEvents() : m_finished(CreateEventW(nullptr, TRUE, TRUE, nullptr))
{
    InitializeCriticalSection(&m_lock);
}

PlaybackEvents::~PlaybackEvents()
{
    SafeRelease(m_playback);
    if (m_finished != nullptr)
    {
        CloseHandle(m_finished);
    }
    DeleteCriticalSection(&m_lock);
}

STDMETHODIMP PlaybackEvents::QueryInterface(REFIID iid, void **object)
{
    if ((object != nullptr) && (iid == IID_AudioPlaybackEvents))
    {
        *object = this;
        AddRef();
        return S_OK;
    }
    return Object::QueryInterface(iid, object);
}

STDMETHODIMP PlaybackEvents::OnNewState(int state)
{
    if ((state != PlaybackStopped) && (state != PlaybackFinished) && (state != PlaybackFailed))
    {
        return S_OK;
    }

    IAudioPlayback *playback;
    SetEvent(m_finished);
    {
        Lock lock(m_lock);
        playback = m_playback;
        m_playback = nullptr;
    }
    SafeRelease(playback);
    return S_OK;
}

STDMETHODIMP PlaybackEvents::Reserved4(UINT64)
{
    return S_OK;
}

STDMETHODIMP PlaybackEvents::Reserved5(UINT64)
{
    return S_OK;
}

bool PlaybackEvents::IsValid() const
{
    return m_finished != nullptr;
}

bool PlaybackEvents::IsPlaying()
{
    return WaitForSingleObject(m_finished, 0) == WAIT_TIMEOUT;
}

//
// A short sound can be over before the player has returned.
//
void PlaybackEvents::SetPlayback(IAudioPlayback *playback)
{
    Lock lock(m_lock);
    SafeRelease(m_playback);
    if ((playback != nullptr) && IsPlaying())
    {
        playback->AddRef();
        m_playback = playback;
    }
}

HRESULT PlaybackEvents::CancelIfPlaying()
{
    IAudioPlayback *playback;
    {
        Lock lock(m_lock);
        playback = m_playback;
        if (playback == nullptr)
        {
            return S_OK;
        }
        playback->AddRef();
    }

    HRESULT hr = playback->Cancel();
    if (SUCCEEDED(hr) && (WaitForSingleObject(m_finished, CancelTimeout) == WAIT_TIMEOUT))
    {
        hr = HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    }
    playback->Release();
    return hr;
}

void PlaybackEvents::Reset()
{
    ResetEvent(m_finished);
}

TonePlayer::TonePlayer() : m_queue(new WorkQueue), m_events(new PlaybackEvents)
{
}

TonePlayer::~TonePlayer()
{
    SafeRelease(m_player);
    m_events->Release();
    m_queue->Release();
}

void TonePlayer::Play(const std::wstring& sound)
{
    HRESULT hr = m_events->IsValid() ? S_OK : E_OUTOFMEMORY;
    if (SUCCEEDED(hr) && (m_player == nullptr))
    {
        hr = CreateAudioPlayer(&m_player);
    }
    if (SUCCEEDED(hr))
    {
        hr = m_events->CancelIfPlaying();
    }
    if (FAILED(hr))
    {
        return;
    }

    m_events->Reset();
    IAudioPlayback *playback = nullptr;
    hr = m_player->PlayEvent(sound.c_str(), nullptr, nullptr, m_events, &playback);
    if (SUCCEEDED(hr))
    {
        m_events->SetPlayback(playback);
    }
    else
    {
        m_events->OnNewState(PlaybackFailed);
    }
    SafeRelease(playback);
}

HRESULT TonePlayer::PlayEventSound(PCWSTR sound)
{
    if ((sound == nullptr) || (*sound == 0))
    {
        return E_INVALIDARG;
    }
    AddRef();
    struct Item : WorkItem
    {
        TonePlayer *Player;
        std::wstring Sound;
        Item(TonePlayer *player, PCWSTR sound) : Player(player), Sound(sound)
        {
        }
        ~Item()
        {
            Player->Release();
        }
        void Process() override
        {
            Player->Play(Sound);
        }
    };
    return m_queue->Add(new Item(this, sound));
}

HRESULT TonePlayer::PlayDtmf(WCHAR digit)
{
    static const auto nameOf = PhoneUtilFunction<GetDigitTone>("GetDtmfInCallToneTypeString");
    return (nameOf != nullptr) ? PlayEventSound(nameOf(digit)) : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
}

HRESULT TonePlayer::Cancel()
{
    AddRef();
    struct Item : WorkItem
    {
        TonePlayer *Player;
        explicit Item(TonePlayer *player) : Player(player)
        {
        }
        ~Item()
        {
            Player->Release();
        }
        void Process() override
        {
            Player->m_events->CancelIfPlaying();
        }
    };
    return m_queue->Add(new Item(this));
}

DigitSequence::DigitSequence(TonePlayer *player)
    : m_player(player), m_onTimer(CreateThreadpoolTimer(OnTimer, this, nullptr)),
      m_offTimer(CreateThreadpoolTimer(OffTimer, this, nullptr))
{
    InitializeCriticalSection(&m_lock);
    m_player->AddRef();
}

DigitSequence::~DigitSequence()
{
    Stop();
    if (m_onTimer != nullptr)
    {
        CloseThreadpoolTimer(m_onTimer);
    }
    if (m_offTimer != nullptr)
    {
        CloseThreadpoolTimer(m_offTimer);
    }
    m_player->Release();
    DeleteCriticalSection(&m_lock);
}

HRESULT DigitSequence::Play(PCWSTR digits, DWORD on, DWORD off)
{
    if ((m_onTimer == nullptr) || (m_offTimer == nullptr))
    {
        return E_OUTOFMEMORY;
    }
    Stop();
    if ((digits == nullptr) || (*digits == 0) || (on == 0) || (off == 0))
    {
        return S_OK;
    }
    if (wcsspn(digits, L"0123456789*#") != wcslen(digits))
    {
        return E_INVALIDARG;
    }

    Lock lock(m_lock);
    m_digits = digits;
    m_next = 0;
    m_on = on;
    m_off = off;
    m_playing = true;
    StartTimer(m_onTimer, 1);
    return S_OK;
}

//
// Each timer can start the other one, but not any more once nothing is to be played.
//
void DigitSequence::Stop()
{
    {
        Lock lock(m_lock);
        if (!m_playing)
        {
            return;
        }
        m_playing = false;
    }
    SetThreadpoolTimer(m_onTimer, nullptr, 0, 0);
    WaitForThreadpoolTimerCallbacks(m_onTimer, TRUE);
    SetThreadpoolTimer(m_offTimer, nullptr, 0, 0);
    WaitForThreadpoolTimerCallbacks(m_offTimer, TRUE);
    m_player->Cancel();
}

void CALLBACK DigitSequence::OnTimer(PTP_CALLBACK_INSTANCE, void *context, PTP_TIMER)
{
    DigitSequence *self = static_cast<DigitSequence *>(context);
    Lock lock(self->m_lock);
    if (self->m_playing && (self->m_next < self->m_digits.size()))
    {
        self->m_player->PlayDtmf(self->m_digits[self->m_next]);
        StartTimer(self->m_offTimer, self->m_on);
    }
}

void CALLBACK DigitSequence::OffTimer(PTP_CALLBACK_INSTANCE, void *context, PTP_TIMER)
{
    DigitSequence *self = static_cast<DigitSequence *>(context);
    Lock lock(self->m_lock);
    if (!self->m_playing)
    {
        return;
    }
    self->m_player->Cancel();
    self->m_next++;
    if (self->m_next < self->m_digits.size())
    {
        StartTimer(self->m_onTimer, self->m_off);
    }
    else
    {
        self->m_playing = false;
    }
}
