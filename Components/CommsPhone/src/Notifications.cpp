/*++

Module Name:

    Notifications.cpp

Abstract:

    Notifications of missed calls and voicemail, the tile and the tones.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Notifications.h"
#include "Texts.h"
#include <xaudio2.h>
#include <wrl/client.h>

using namespace Windows::UI::Notifications;
using Windows::Data::Xml::Dom::XmlDocument;

//
// Key tones, tile and messages.
//
namespace CallsApp
{
void
PlayKey(wchar_t key)
{
    static wchar_t const keys[] = L"123456789*0#";
    static double const rows[] = {697, 770, 852, 941}, columns[] = {1209, 1336, 1477};
    static Microsoft::WRL::ComPtr<IXAudio2> engine;
    static IXAudio2MasteringVoice *output;
    static IXAudio2SourceVoice *voice;
    static std::vector<short> sounds[12];
    auto found = wcschr(keys, key == L'+' ? L'0' : key);
    if (!key || !found)
    {
        return;
    }
    auto index = found - keys;
    const unsigned rate = 8000, length = rate * 150 / 1000;
    if (!voice)
    {
        WAVEFORMATEX format{WAVE_FORMAT_PCM, 1, rate, rate * 2, 2, 16};
        if (!engine && FAILED(XAudio2Create(&engine)))
        {
            return;
        }
        if (!output && FAILED(engine->CreateMasteringVoice(&output, 1, rate, 0, nullptr, nullptr,
                                                           AudioCategory_Alerts)))
        {
            output = nullptr;
            return;
        } // no sound device
        if (FAILED(engine->CreateSourceVoice(&voice, &format)))
        {
            voice = nullptr;
            return;
        }
        voice->Start();
    }
    auto &sound = sounds[index];
    if (sound.empty())
    {
        for (unsigned i = 0; i < length; i++)
        {
            auto edge = (std::min)(1.0, (std::min)(i, length - i) / 80.0);
            sound.push_back(static_cast<short>(edge * 16383 *
                                               (sin(6.283185307 * rows[index / 3] * i / rate) +
                                                sin(6.283185307 * columns[index % 3] * i / rate))));
        }
    }
    voice->Stop();
    voice->FlushSourceBuffers();
    XAUDIO2_BUFFER buffer{};
    buffer.AudioBytes = length * 2;
    buffer.pAudioData = reinterpret_cast<BYTE const *>(sound.data());
    voice->SubmitSourceBuffer(&buffer);
    voice->Start();
}

static std::wstring
Xml(std::wstring const &text)
{
    std::wstring result;
    for (auto c : text)
    {
        if (c == L'<')
        {
            result += L"&lt;";
        }
        else if (c == L'>')
        {
            result += L"&gt;";
        }
        else if (c == L'&')
        {
            result += L"&amp;";
        }
        else if (c == L'"')
        {
            result += L"&quot;";
        }
        else if (c >= L' ')
        {
            result += c;
        }
    }
    return result;
}

static std::wstring
Escaped(std::wstring const &text)
{
    return Std(WF::Uri::EscapeComponent(Str(text)));
}

static XmlDocument ^
Document(std::wstring const &text)
{
    auto document = ref new XmlDocument();
    document->LoadXml(Str(text));
    return document;
}

static int
Saved(wchar_t const *name,
      int fresh)
{
    auto values = Windows::Storage::ApplicationData::Current->LocalSettings->Values;
    if (fresh >= 0)
    {
        values->Insert(ref new String(name), fresh);
        return fresh;
    }
    auto saved = dynamic_cast<Platform::IBox<int> ^>(values->Lookup(ref new String(name)));
    return saved ? saved->Value : 0;
}

/*++

Routine Description:

    A count of -1 stays as it is: a background task only knows its own.

--*/

void
UpdateTile(int missed,
           int voicemails)
{
    try
    {
        missed = Saved(L"TileMissedCalls", missed);
        voicemails = Saved(L"TileVoicemails", voicemails);
        auto badge = BadgeUpdateManager::CreateBadgeUpdaterForApplication();
        auto tile = TileUpdateManager::CreateTileUpdaterForApplication();
        auto count = missed + voicemails;
        if (!count)
        {
            badge->Clear();
            tile->Clear();
            return;
        }
        badge->Update(ref new BadgeNotification(
            Document(L"<badge value=\"" + std::to_wstring(count) + L"\"/>")));
        auto line = [](wchar_t const *id, int number)
        {
            return number ? L"<text>" +
                                Xml(Format(id, {number > 1 ? L"(" + std::to_wstring(number) + L")"
                                                           : L""})) +
                                L"</text>"
                          : std::wstring(L"<text/>");
        };
        auto texts = line(L"IDS_LARGETILE_MISSED_CALL", missed) +
                     line(L"IDS_LARGETILE_NEW_VOICEMAIL", voicemails);
        std::wstring voicemail = voicemails ? L"Voicemail" : L"";
        tile->Update(ref new TileNotification(Document(
            L"<tile><visual version=\"3\">"
            L"<binding template=\"TileSquare71x71IconWithBadge\"><image id=\"1\" src=\"ms-appx:///Assets/Base" +
            voicemail +
            L"SmallTileThin.png\"/></binding>"
            L"<binding template=\"TileSquare150x150IconWithBadge\"><image id=\"1\" src=\"ms-appx:///Assets/Base" +
            voicemail +
            L"MedTileThin.png\"/></binding>"
            L"<binding template=\"TileWide310x150Text05\">" +
            texts + L"</binding></visual></tile>")));
    }
    catch (Platform::Exception ^)
    {
    } // turned off by the user or by policy
}

static void
Show(std::wstring const &xml,
     wchar_t const *group,
     std::wstring const &tag)
{
    try
    {
        auto toast = ref new ToastNotification(Document(xml));
        toast->Group = ref new String(group);
        toast->Tag = Str(tag);
        ToastNotificationManager::CreateToastNotifier()->Show(toast);
    }
    catch (Platform::Exception ^)
    {
    }
}

void
ShowMissedCall(Call const &call,
               Line const *line)
{
    auto name = call.withheld          ? Std(Text(L"IDS_PRIVATE"))
                : !call.name.empty()   ? call.name
                : !call.number.empty() ? FormatNumber(call.number)
                                       : Std(Text(L"IDS_UNKNOWN"));
    auto text =
        Std(Text(call.kind == CallKind::Suppressed ? L"IDS_SUPPRESSEDCALL" : L"IDS_MISSEDCALL"));
    if (line && !line->name.empty())
    {
        text = Format(L"IDS_MISSEDCALL_FORMAT", {text, line->name});
    }
    std::wstring actions;
    if (!call.withheld && !call.number.empty())
    {
        actions = L"<actions><action activationType=\"protocol\" content=\"" +
                  Xml(Std(Text(L"IDS_CALLBACK_ACTION"))) + L"\" arguments=\"" +
                  Xml(L"ms-call:EditBeforeCall?PhoneNumber=" + Escaped(call.number) +
                      L"&DisplayName=" + Escaped(call.name)) +
                  L"\"/>"
                  L"<action activationType=\"protocol\" content=\"" +
                  Xml(Std(Text(L"IDS_SENDMESSAGE_ACTION"))) + L"\" arguments=\"" +
                  Xml(L"ms-chat:?Addresses=" + Escaped(call.number)) + L"\"/></actions>";
    }
    Show(
        L"<toast launch=\"NotificationPivotId=0\"><visual><binding template=\"ToastGeneric\"><text>" +
            Xml(name) + L"</text><text>" + Xml(text) + L"</text></binding></visual>" + actions +
            L"</toast>",
        L"MissedCall", std::to_wstring(call.start % 1000000000000ll));
}

/*++

Routine Description:

    Tells about missed calls that nobody has seen, each one once.

--*/

void
TellMissedCalls(std::vector<Call> const &calls)
{
    auto values = Windows::Storage::ApplicationData::Current->LocalSettings->Values;
    auto saved = dynamic_cast<String ^>(values->Lookup(L"MissedCallToastSentTime"));
    auto last = saved ? _wtoi64(saved->Data()) : Now() - 6000000000ll;
    auto newest = last;
    int missed = 0;
    for (auto &call : calls)
    {
        if (call.seen || (call.kind != CallKind::Missed && call.kind != CallKind::Suppressed))
        {
            continue;
        }
        missed++;
        if (call.start <= last)
        {
            continue;
        }
        newest = (std::max)(newest, call.start);
        ShowMissedCall(call, nullptr);
    }
    values->Insert(L"MissedCallToastSentTime", newest.ToString());
    UpdateTile(missed, -1);
}

void
ShowVoicemail(int count)
{
    auto text = count == 1  ? Std(Text(L"IDS_VOICEMAIL_COUNTONE"))
                : count > 1 ? Format(L"IDS_VOICEMAIL_COUNTMULTIPLE", {std::to_wstring(count)})
                            : Std(Text(L"IDS_VOICEMAIL_COUNTUNKNOWN"));
    Show(
        L"<toast launch=\"NotificationPivotId=3\"><visual><binding template=\"ToastGeneric\"><text>" +
            Xml(Std(Text(L"IDS_VOICEMAIL"))) + L"</text><text>" + Xml(text) +
            L"</text></binding></visual><audio src=\"ms-winsoundevent:notification.Voicemail\"/></toast>",
        L"Voicemail", L"Voicemail");
}
} // namespace CallsApp
