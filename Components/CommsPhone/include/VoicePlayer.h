/*++

Module Name:

    VoicePlayer.h

Abstract:

    Plays a voicemail at the ear or out loud.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Pch.h"

namespace CallsApp
{
//
// Everything here runs on the thread of the page.
//
class VoicePlayer : public std::enable_shared_from_this<VoicePlayer>
{
  public:
    static std::shared_ptr<VoicePlayer>
    Create(Windows::UI::Core::CoreDispatcher ^dispatcher);
    ~VoicePlayer();

    void
    Open(Windows::Storage::Streams::IRandomAccessStreamWithContentType ^stream);
    void
    Play();
    void
    Pause();
    void
    Close();

    long long
    Position() const;
    void
    SetPosition(long long position);
    long long
    Length() const; // 0 while it is not known

    //
    // As on a phone the message is at the ear, unless the speaker is on. Without an earpiece or
    // headphones the speaker is always on.
    //
    bool
    SpeakerOn() const;
    void
    SetSpeaker(bool on);

    std::function<void()> ended;       // or failed
    std::function<void()> callStarted; // a call needs the ear
    std::function<void()> changed;     // the speaker is on or off by itself

  private:
    VoicePlayer() = default;
    void
    Post(void (VoicePlayer::*method)());
    void
    FindDevices();
    void
    UseDevice();
    void
    FollowEar();
    void
    OnEnded();
    void
    OnCallState();

    Windows::UI::Core::CoreDispatcher ^m_dispatcher;
    Windows::Media::Playback::MediaPlayer ^m_player;
    Windows::Devices::Enumeration::DeviceInformation ^m_quiet;
    Windows::Devices::Enumeration::DeviceInformation ^m_loud;
    Windows::Devices::Sensors::ProximitySensor ^m_sensor;
    Windows::Devices::Sensors::ProximitySensorDisplayOnOffController ^m_screen;
    WF::EventRegistrationToken m_deviceChanged{}, m_callChanged{};
    bool m_speaker = false, m_earpiece = false, m_playing = false, m_registered = false;
};
} // namespace CallsApp
