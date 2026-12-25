/*++

Module Name:

    VoicePlayer.cpp

Abstract:

    Plays a voicemail at the ear or out loud.

    The original asked Windows.Phone.Media.Devices.AudioRoutingManager for the speaker. Only
    Windows on phones has that class, so the audio device is chosen here. While the message is at
    the ear, the display goes off when the phone is held there, as in the original.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "VoicePlayer.h"

using namespace Windows::Devices::Enumeration;
using namespace Windows::Devices::Sensors;
using namespace Windows::Media::Playback;
using concurrency::create_task;
using concurrency::task;
using Windows::ApplicationModel::Calls::PhoneCallManager;
using Windows::Media::Devices::MediaDevice;

namespace CallsApp
{
namespace
{
//
// PKEY_AudioEndpoint_FormFactor, and its values
//
wchar_t const formFactor[] = L"{1da5d803-d492-4edd-8c23-e0c0ffee7f0e} 0";
unsigned const formSpeakers = 1, formHeadphones = 3, formHeadset = 5, formHandset = 6;

unsigned
FormOf(DeviceInformation ^device)
{
    auto name = ref new String(formFactor);
    if (!device->Properties->HasKey(name))
    {
        return ~0u;
    }
    auto value = dynamic_cast<Platform::IBox<unsigned> ^>(device->Properties->Lookup(name));
    return value ? value->Value : ~0u;
}
} // namespace

std::shared_ptr<VoicePlayer>
VoicePlayer::Create(Windows::UI::Core::CoreDispatcher ^dispatcher)
{
    std::shared_ptr<VoicePlayer> player(new VoicePlayer);
    player->m_dispatcher = dispatcher;
    player->m_player = ref new MediaPlayer();
    player->m_player->AudioCategory = MediaPlayerAudioCategory::Speech;
    player->m_player->CommandManager->IsEnabled = false; // no media keys
    std::weak_ptr<VoicePlayer> weak = player;
    auto post = [weak](void (VoicePlayer::*method)())
    {
        if (auto self = weak.lock())
        {
            self->Post(method);
        }
    };
    player->m_player->MediaEnded += ref new WF::TypedEventHandler<MediaPlayer ^, Object ^>(
        [post](MediaPlayer ^, Object ^) { post(&VoicePlayer::OnEnded); });
    player->m_player->MediaFailed +=
        ref new WF::TypedEventHandler<MediaPlayer ^, MediaPlayerFailedEventArgs ^>(
            [post](MediaPlayer ^, MediaPlayerFailedEventArgs ^) { post(&VoicePlayer::OnEnded); });
    player->m_deviceChanged = MediaDevice::DefaultAudioRenderDeviceChanged +=
        ref new WF::TypedEventHandler<Object ^,
                                      Windows::Media::Devices::DefaultAudioRenderDeviceChangedEventArgs ^>(
            [post](Object ^, Windows::Media::Devices::DefaultAudioRenderDeviceChangedEventArgs ^)
            { post(&VoicePlayer::FindDevices); });
    player->m_registered = true;
    try
    {
        player->m_callChanged = PhoneCallManager::CallStateChanged +=
            ref new WF::EventHandler<Object ^>([post](Object ^, Object ^)
                                               { post(&VoicePlayer::OnCallState); });
    }
    catch (Platform::Exception ^)
    {
        Note(L"no phone calls");
    }
    player->FindDevices();
    create_task(DeviceInformation::FindAllAsync(ProximitySensor::GetDeviceSelector()))
        .then(
            [weak](task<DeviceInformationCollection ^> found)
            {
                try
                {
                    auto sensors = found.get();
                    auto self = weak.lock();
                    if (self && sensors->Size)
                    {
                        self->m_sensor = ProximitySensor::FromId(sensors->GetAt(0)->Id);
                        self->FollowEar();
                    }
                }
                catch (Platform::Exception ^)
                {
                    Note(L"no proximity sensor");
                }
            },
            concurrency::task_continuation_context::use_current());
    return player;
}

VoicePlayer::~VoicePlayer()
{
    if (m_registered)
    {
        MediaDevice::DefaultAudioRenderDeviceChanged -= m_deviceChanged;
    }
    if (m_callChanged.Value)
    {
        PhoneCallManager::CallStateChanged -= m_callChanged;
    }
    delete m_screen;
    delete m_player;
}

void
VoicePlayer::Post(void (VoicePlayer::*method)())
{
    std::weak_ptr<VoicePlayer> weak = shared_from_this();
    m_dispatcher->RunAsync(Windows::UI::Core::CoreDispatcherPriority::Normal,
                           ref new Windows::UI::Core::DispatchedHandler(
                               [weak, method]
                               {
                                   if (auto self = weak.lock())
                                   {
                                       ((*self).*method)();
                                   }
                               }));
}

/*++

Routine Description:

    Headphones and headsets take the place of the earpiece.

--*/

void
VoicePlayer::FindDevices()
{
    std::weak_ptr<VoicePlayer> weak = shared_from_this();
    auto properties = ref new Platform::Collections::Vector<String ^>();
    properties->Append(ref new String(formFactor));
    create_task(DeviceInformation::FindAllAsync(MediaDevice::GetAudioRenderSelector(), properties))
        .then(
            [weak](task<DeviceInformationCollection ^> found)
            {
                auto self = weak.lock();
                if (!self)
                {
                    return;
                }
                DeviceInformation ^earpiece, ^speakers, ^inUse;
                try
                {
                    auto standard = MediaDevice::GetDefaultAudioRenderId(
                        Windows::Media::Devices::AudioDeviceRole::Default);
                    for (auto device : found.get())
                    {
                        auto form = FormOf(device);
                        if (device->Id == standard)
                        {
                            inUse = device;
                        }
                        if (form == formHandset && !earpiece)
                        {
                            earpiece = device;
                        }
                        if (form == formSpeakers && (!speakers || device->Id == standard))
                        {
                            speakers = device;
                        }
                    }
                }
                catch (Platform::Exception ^)
                {
                    Note(L"no audio devices");
                }
                auto form = inUse ? FormOf(inUse) : ~0u;
                auto headphones = form == formHeadphones || form == formHeadset;
                self->m_quiet = headphones ? inUse : earpiece;
                self->m_earpiece = !headphones && earpiece;
                self->m_loud = speakers;
                self->UseDevice();
                if (self->changed)
                {
                    self->changed();
                }
            },
            concurrency::task_continuation_context::use_current());
}

void
VoicePlayer::UseDevice()
{
    try
    {
        m_player->AudioDevice = SpeakerOn() ? m_loud : m_quiet; // none: the one of Windows
    }
    catch (Platform::Exception ^)
    {
        Note(L"the audio device is gone");
    }
    FollowEar();
}

void
VoicePlayer::FollowEar()
{
    auto needed = m_playing && m_earpiece && !SpeakerOn() && m_sensor;
    if (needed && !m_screen)
    {
        m_screen = m_sensor->CreateDisplayOnOffController();
    }
    else if (!needed && m_screen)
    {
        delete m_screen;
        m_screen = nullptr;
    }
}

bool
VoicePlayer::SpeakerOn() const
{
    return !m_quiet || (m_speaker && m_loud);
}

void
VoicePlayer::SetSpeaker(bool on)
{
    m_speaker = on;
    UseDevice();
}

void
VoicePlayer::Open(Windows::Storage::Streams::IRandomAccessStreamWithContentType ^stream)
{
    m_player->Source = Windows::Media::Core::MediaSource::CreateFromStream(stream,
                                                                           stream->ContentType);
    Play();
}

void
VoicePlayer::Play()
{
    m_playing = true;
    FollowEar();
    m_player->Play();
}

void
VoicePlayer::Pause()
{
    m_playing = false;
    m_player->Pause();
    FollowEar();
}

void
VoicePlayer::Close()
{
    Pause();
    m_player->Source = nullptr;
}

long long
VoicePlayer::Position() const
{
    return m_player->PlaybackSession->Position.Duration;
}

void
VoicePlayer::SetPosition(long long position)
{
    m_player->PlaybackSession->Position = WF::TimeSpan{position};
}

long long
VoicePlayer::Length() const
{
    return m_player->PlaybackSession->NaturalDuration.Duration;
}

void
VoicePlayer::OnEnded()
{
    if (ended)
    {
        ended();
    }
}

void
VoicePlayer::OnCallState()
{
    if (m_playing && (PhoneCallManager::IsCallActive || PhoneCallManager::IsCallIncoming) &&
        callStarted)
    {
        callStarted();
    }
}
} // namespace CallsApp
