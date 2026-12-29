/*++

Module Name:

    RingtonePlayer.cpp

Abstract:

    Plays the ringtone with the sound player of audioses.dll, as build 19041 has it

Environment:

    User mode, ARM64

--*/

#include <memory>
#include <wrl/client.h>
#include "PhoneSettings.h"
#include "Platform.h"
#include "PresenterObject.h"
#include "RingtonePlayer.h"

using Microsoft::WRL::ComPtr;

namespace
{
const CLSID CLSID_AudioPlayerFacade = {
    0xdad220c1, 0xb1a2, 0x43a8, {0x8b, 0x11, 0x51, 0xc3, 0xef, 0xf0, 0x50, 0x53}};

//
// The shell asks for silence with it, for example at a press of the volume key. The name is not known.
//
const ULONGLONG StateSilenceRingtone = 0x418A063EA3BC7875;

struct SoundPlayerParameters
{
    DWORD Size;             // 0x00
    DWORD Category;         // 0x04
    GUID Session;           // 0x08
    DWORD Values18[6];      // 0x18
    BYTE Unknown30[256];    // 0x30
};
static_assert(sizeof(SoundPlayerParameters) == 0x130, "SoundPlayerParameters");

const DWORD CategoryRingtone = 6;

struct IPlayingSound : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Slot3() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot4() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot5() = 0;
    virtual HRESULT STDMETHODCALLTYPE Stop() = 0;                                           //  6
};

struct __declspec(uuid("81ef556b-a13d-4f0c-b88e-5eded83750f7")) __declspec(novtable) ISoundPlayer : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Slot3() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot4() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot5() = 0;
    virtual HRESULT STDMETHODCALLTYPE Play(PCWSTR sound, PCWSTR file, void *value3, void *value4,
                                           IPlayingSound **playing) = 0;                    //  6
    virtual HRESULT STDMETHODCALLTYPE PlayStream(PCWSTR sound, IUnknown *stream, void *value3, void *value4,
                                                 IPlayingSound **playing) = 0;              //  7
};

struct __declspec(uuid("21d4fba9-6c76-4aca-b694-48c7c67f61db")) __declspec(novtable) IAudioPlayerFacade : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE CreateSoundPlayer(REFIID iid, void **player,
                                                        const SoundPlayerParameters *parameters) = 0; //  3
    virtual HRESULT STDMETHODCALLTYPE Slot4() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot5() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot6() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot7() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot8() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot9() = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateSpokenText(REFIID iid, PCWSTR text, void **stream) = 0; // 10
};

const IID IID_SpokenText = {
    0xaa66e9d1, 0xa5a6, 0x435d, {0x86, 0x77, 0x15, 0x5e, 0x8a, 0x01, 0xee, 0x9f}};

//
// A second id of the player. Which of the two is that of the interface is not known.
//
const IID IID_RingtonePlayerToo = {
    0x8022080b, 0x9e33, 0x417d, {0x99, 0x13, 0xc1, 0xd6, 0xa2, 0xce, 0x61, 0x85}};

class RingtonePlayer : public PresenterObject<IRingtonePlayer>
{
public:
    RingtonePlayer() = default;
    HRESULT Initialize();

    IFACEMETHODIMP QueryInterface(REFIID iid, void **object) override;
    IFACEMETHODIMP PlayEvent(PCWSTR sound) override;
    IFACEMETHODIMP Ring(PCWSTR sound, PCWSTR ringtone, PCWSTR voiceText) override;
    IFACEMETHODIMP Stop() override;
    IFACEMETHODIMP PlayCallResponse() override;

private:
    ~RingtonePlayer();
    HRESULT RingWithVoice(PCWSTR ringtone, PCWSTR voiceText);
    static HRESULT StopSound(ComPtr<IPlayingSound> &sound);
    void ReleasePlaying();
    static NTSTATUS NTAPI OnSilence(ULONGLONG state, ULONG stamp, const GUID *type, void *context, const void *data,
                                    ULONG size);

    ComPtr<IAudioPlayerFacade> m_facade;        // 0x20
    ComPtr<ISoundPlayer> m_player;              // 0x28
    ComPtr<IPlayingSound> m_playing;            // 0x30
    ComPtr<IPlayingSound> m_playingVoice;       // 0x38
    std::unique_ptr<PhoneSettings> m_settings;  // 0x40
    void *m_silenceSubscription = nullptr;      // 0x48
};

RingtonePlayer::~RingtonePlayer()
{
    if (m_silenceSubscription != nullptr)
    {
        UnsubscribeShellState(m_silenceSubscription);
    }
}

HRESULT RingtonePlayer::Initialize()
{
    std::unique_ptr<PhoneSettings> settings(new (std::nothrow) PhoneSettings);
    if (settings == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = settings->Start();
    if (FAILED(hr))
    {
        return hr;
    }
    m_settings = std::move(settings);

    hr = CreateAudioClass(CLSID_AudioPlayerFacade, IID_PPV_ARGS(&m_facade));
    if (FAILED(hr))
    {
        return hr;
    }

    SoundPlayerParameters parameters = {};
    parameters.Size = sizeof(parameters);
    parameters.Category = CategoryRingtone;
    parameters.Session = {0xa9ef3fd9, 0x4240, 0x455e, {0xa4, 0xd5, 0xf2, 0xb3, 0x30, 0x18, 0x87, 0xb2}};
    parameters.Values18[0] = 0x10000;
    parameters.Values18[1] = 40;
    parameters.Values18[2] = 500;
    parameters.Values18[3] = 10000;
    parameters.Values18[4] = 250;
    parameters.Values18[5] = 12;
    hr = m_facade->CreateSoundPlayer(IID_PPV_ARGS(&m_player), &parameters);
    if (FAILED(hr))
    {
        return hr;
    }

    //
    // It rings too if this fails
    //
    SubscribeShellState(&m_silenceSubscription, StateSilenceRingtone, 0, OnSilence, this, nullptr, 0, 0);
    return S_OK;
}

IFACEMETHODIMP RingtonePlayer::QueryInterface(REFIID iid, void **object)
{
    return PresenterObject::QueryInterface(iid == IID_RingtonePlayerToo ? __uuidof(IRingtonePlayer) : iid, object);
}

IFACEMETHODIMP RingtonePlayer::PlayEvent(PCWSTR sound)
{
    ReleasePlaying();
    HRESULT hr = m_player->Play(sound, nullptr, nullptr, nullptr, &m_playing);
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP RingtonePlayer::Ring(PCWSTR sound, PCWSTR ringtone, PCWSTR voiceText)
{
    if (ringtone != nullptr && ringtone[0] == L'\0')
    {
        ringtone = nullptr;
    }

    DWORD isVoiceWanted;
    HRESULT hr = m_settings->IncomingCallAnnounceEnabled.Get(&isVoiceWanted);
    if (FAILED(hr))
    {
        return hr;
    }
    ReleasePlaying();
    if (voiceText != nullptr && isVoiceWanted != 0)
    {
        return RingWithVoice(ringtone, voiceText);
    }
    hr = m_player->Play(sound, ringtone, nullptr, nullptr, &m_playing);
    return FAILED(hr) ? hr : S_OK;
}

HRESULT RingtonePlayer::RingWithVoice(PCWSTR ringtone, PCWSTR voiceText)
{
    ComPtr<IUnknown> voice;
    HRESULT hr = m_facade->CreateSpokenText(IID_SpokenText, voiceText, reinterpret_cast<void**>(voice.GetAddressOf()));
    if (FAILED(hr))
    {
        return hr;
    }
    hr = m_player->Play(L"ms-winsoundevent:RingForVoiceText", ringtone, nullptr, nullptr, &m_playing);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = m_player->PlayStream(L"ms-winsoundevent:RingVoiceText", voice.Get(), nullptr, nullptr, &m_playingVoice);
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP RingtonePlayer::Stop()
{
    HRESULT hr = StopSound(m_playing);
    if (FAILED(hr))
    {
        return hr;
    }
    return StopSound(m_playingVoice);
}

//
// A sound that cannot be stopped is kept
//
HRESULT RingtonePlayer::StopSound(ComPtr<IPlayingSound> &sound)
{
    if (sound != nullptr)
    {
        HRESULT hr = sound->Stop();
        if (FAILED(hr))
        {
            return hr;
        }
        sound.Reset();
    }
    return S_OK;
}

IFACEMETHODIMP RingtonePlayer::PlayCallResponse()
{
    HRESULT hr = m_player->Play(L"ms-winsoundevent:OnCallResponse", nullptr, nullptr, nullptr, nullptr);
    return FAILED(hr) ? hr : S_OK;
}

void RingtonePlayer::ReleasePlaying()
{
    m_playing.Reset();
    m_playingVoice.Reset();
}

//
// On a thread of the system, with no lock against the other functions. The original has none either.
//
NTSTATUS NTAPI RingtonePlayer::OnSilence(ULONGLONG, ULONG, const GUID *, void *context, const void *, ULONG)
{
    static_cast<RingtonePlayer*>(context)->Stop();
    return 0;
}
}

HRESULT CreateRingtonePlayer(IRingtonePlayer **player)
{
    *player = nullptr;
    ComPtr<RingtonePlayer> made;
    made.Attach(new (std::nothrow) RingtonePlayer);
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = made->Initialize();
    if (FAILED(hr))
    {
        return hr;
    }
    *player = made.Detach();
    return S_OK;
}
