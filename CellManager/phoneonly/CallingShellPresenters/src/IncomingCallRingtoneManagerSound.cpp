/*++

Module Name:

    IncomingCallRingtoneManagerSound.cpp

Abstract:

    What a call rings with: the ringtone of the caller, the one of the user, or the call waiting tone
    of the network's country

Environment:

    User mode, ARM64

--*/

#include <memory>
#include "IncomingCallRingtoneManagerObject.h"
#include "MonitorNeeds.h"
#include "PhoneApi.h"
#include "ResourceText.h"
#include "SimSettings.h"

using Microsoft::WRL::ComPtr;

namespace
{
//
// Values of ICallInfoItem::GetValue3032() with which the search for the caller seems to be over
//
const DWORD LookupState2 = 2;
const DWORD LookupState3 = 3;
const DWORD LastMcc = 999;
const UINT ToneSize = 256;

HRESULT GetDefaultCallWaitingTone(Text *tone)
{
    return tone->Assign(Get3GPPInCallToneDefault(InCallToneCallWaiting)) ? S_OK : E_OUTOFMEMORY;
}

//
// For tests: the text that was spoken last, in LastPlayedVoiceText. Not written if the key could not be opened.
//
void SaveVoiceText(TestSettings &settings, const Text &text)
{
    if (!settings.Started)
    {
        return;
    }
    SettingsKey *owner = settings.LastPlayedVoiceText.Owner();
    Expect(owner->Key() != nullptr);
    LSTATUS status = RegSetValueExW(owner->Key(), settings.LastPlayedVoiceText.Name(), 0, REG_SZ,
                                    reinterpret_cast<const BYTE*>(text.Get()),
                                    static_cast<DWORD>((text.Length() + 1) * sizeof(WCHAR)));
    if (status == ERROR_SUCCESS)
    {
        owner->MarkChanged();
    }
}
}

HRESULT IncomingCallRingtoneManager::GetSound(ICallInfoItem *call, Sound *sound, Text *ringtone)
{
    ScopedLock lock(m_lock);
    *sound = Sound::None;
    if (ringtone != nullptr)
    {
        ringtone->Clear();
    }

    //
    // The text at 1912 of the call record is what the player gets as the ringtone of the caller
    //
    Text ofCaller;
    HRESULT hr = call->GetText1912(&ofCaller);
    if (FAILED(hr))
    {
        return hr;
    }
    if (call->IsWaitingCall())
    {
        *sound = Sound::CallWaiting;
    }
    else if (ofCaller.IsEmpty())
    {
        *sound = Sound::Default;
    }
    else
    {
        if (ringtone != nullptr && !ringtone->Assign(ofCaller))
        {
            return E_OUTOFMEMORY;
        }
        *sound = Sound::OfCaller;
    }
    return S_OK;
}

//
// The search for the caller is over, or it does not matter because of the call waiting tone
//
bool IncomingCallRingtoneManager::CanPlayNow()
{
    ScopedLock lock(m_lock);
    DWORD state = m_incoming->GetValue3032();
    return state == LookupState2 || state == LookupState3 || m_sound == Sound::CallWaiting;
}

bool IncomingCallRingtoneManager::IsOnLineOfCurrentCall()
{
    ScopedLock lock(m_lock);
    return m_current != nullptr && m_incoming->GetLine() == m_current->GetLine();
}

//
// The country of the network, or another one that the settings of the SIM name
//
HRESULT IncomingCallRingtoneManager::GetCallWaitingTone(const GUID *line, Text *tone)
{
    PhoneLineInfo info = {};
    HRESULT hr = PhoneGetProviderLineInfo(line, &info);
    if (FAILED(hr))
    {
        return hr;
    }
    DWORD mcc = static_cast<DWORD>(info.Value1740[2]);
    if (mcc == 0 || mcc > LastMcc)
    {
        return GetDefaultCallWaitingTone(tone);
    }

    PhoneCellularInfo cellular = {};
    hr = PhoneGetCellularApiComponentInfo(line, &cellular);
    if (FAILED(hr))
    {
        return hr;
    }
    if ((cellular.Flags & CellularInfoHasSimId) == 0)
    {
        return E_FAIL;
    }
    SimSettings *opened = nullptr;
    hr = CreateSimSettings(cellular.SimId, &opened);
    std::unique_ptr<SimSettings> settings(opened);
    if (FAILED(hr))
    {
        return hr;
    }
    DWORD otherMcc = LastMcc + 1;
    hr = settings->MccOverrideForCallWaitingTone.Get(&otherMcc);
    if (FAILED(hr))
    {
        return hr;
    }
    if (otherMcc != 0 && otherMcc <= LastMcc)
    {
        mcc = otherMcc;
    }

    WCHAR sound[ToneSize];
    if (FAILED(Get3GPPInCallToneForTypeAndMcc(InCallToneCallWaiting, mcc, sound, ToneSize)))
    {
        return GetDefaultCallWaitingTone(tone);
    }
    return tone->Assign(sound) ? S_OK : E_OUTOFMEMORY;
}

HRESULT IncomingCallRingtoneManager::GetVoiceText(Text *text)
{
    Text name;
    HRESULT hr = m_incoming->GetDisplayName(&name);
    if (FAILED(hr))
    {
        return hr;
    }
    Text format;
    hr = LoadResourceText(m_incoming->IsVideoCall() ? L"IDS_CALLANNOUNCETEXTVIDEO" : L"IDS_CALLANNOUNCETEXT", &format);
    if (FAILED(hr))
    {
        return hr;
    }
    text->Format(format.Get(), name.Get());
    return S_OK;
}

//
// A call counts as ringing even if no sound could be played
//
HRESULT IncomingCallRingtoneManager::Play()
{
    ScopedLock lock(m_lock);
    StopTimer(m_delayTimer);
    StopTimer(m_waitTimer);

    Text ringtone;
    HRESULT hr = GetSound(m_incoming.Get(), &m_sound, &ringtone);
    if (FAILED(hr))
    {
        return hr;
    }

    Text sound;
    if (m_sound == Sound::CallWaiting)
    {
        if (IsOnLineOfCurrentCall())
        {
            GUID line = m_incoming->GetLine();
            if (!ShouldPlayCallWaitingTone(&line))
            {
                //
                // The network plays the tone itself
                //
                m_state = State::Playing;
                hr = StopSound();
                return FAILED(hr) ? hr : S_OK;
            }
        }
        GUID line = m_incoming->GetLine();
        if (FAILED(GetCallWaitingTone(&line, &sound)))
        {
            hr = GetDefaultCallWaitingTone(&sound);
            if (FAILED(hr))
            {
                return hr;
            }
        }
    }
    else if (!sound.Append(L"ms-winsoundevent:Notification.Looping.Call"))
    {
        return E_OUTOFMEMORY;
    }

    Text voiceText;
    hr = GetVoiceText(&voiceText);
    if (FAILED(hr))
    {
        return hr;
    }

    StopSound();
    PlaySound(sound.Get(), ringtone, voiceText);
    SaveVoiceText(m_testSettings, voiceText);
    m_state = State::Playing;
    return S_OK;
}

//
// A ringtone of the caller that cannot be played gives way to the usual one
//
HRESULT IncomingCallRingtoneManager::PlaySound(PCWSTR sound, const Text &ringtone, const Text &voiceText)
{
    HRESULT hr = m_player->Ring(sound, ringtone.Get(), voiceText.Get());
    if (FAILED(hr) && !ringtone.IsEmpty())
    {
        hr = m_player->Ring(sound, L"", voiceText.Get());
    }
    return hr;
}

HRESULT IncomingCallRingtoneManager::StopSound()
{
    HRESULT hr = m_player->Stop();
    return FAILED(hr) ? hr : S_OK;
}
