/*++

Module Name:

    AppViewModel.cpp

Abstract:

    The state of the app: the lines, the settings, and dialing.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "ViewModelHelpers.h"
#include "TileSettings.h"
#include "VerbPickerAdapter.h"
#include "VoicemailCount.h"

namespace CallsApp
{
CallsAppViewModel::CallsAppViewModel()
{
    LaunchLinkLines = COMMAND(CallsAppViewModel, OnLaunchLinkLines);
    LaunchPhonebook = COMMAND(CallsAppViewModel, OnLaunchPhonebook);
    LaunchSettings = COMMAND(CallsAppViewModel, OnLaunchSettings);
    LaunchVoicemail = COMMAND(CallsAppViewModel, OnLaunchVoicemail);
    DialVoicemail = COMMAND(CallsAppViewModel, OnDialVoicemail);
}

concurrency::task<void>
CallsAppViewModel::Start()
{
    Platform::WeakReference weak(this);
    return Phone()
        .Start(
            [weak]
            {
                if (auto self = weak.Resolve<CallsAppViewModel>())
                {
                    self->OnPhoneChanged();
                }
            })
        .then(
            [this]
            {
                m_lines = Phone().Lines();
                m_started = true;
                RefreshTiles();
            },
            concurrency::task_continuation_context::use_current());
}

std::vector<Property> const &
CallsAppViewModel::Properties()
{
    static std::vector<Property> const all = {
        {L"OutgoingPhoneLineId",
         [](Bindable ^
            o) -> Object ^
                      { return ToGuid(safe_cast<CallsAppViewModel ^>(o)->OutgoingPhoneLineId()); },
         [](Bindable ^o, Object ^value)
         {
             if (auto id = dynamic_cast<Platform::IBox<Platform::Guid> ^>(value))
             {
                 safe_cast<CallsAppViewModel ^>(o)->SetOutgoingPhoneLineId(GUID(id->Value));
             }
         }},
        GET(CallsAppViewModel, HasMultipleLines, vm->HasMultipleLines()),
        GET(CallsAppViewModel, CallHistoryBrandingText, vm->CallHistoryBrandingText()),
    };
    return all;
}

void
CallsAppViewModel::OnPhoneChanged()
{
    if (!m_started)
    {
        return;
    }
    m_lines = Phone().Lines();
    RefreshTiles();

    Notify({L"HasMultipleLines", L"OutgoingPhoneLineId", L"CallHistoryBrandingText",
            L"DialerBrandingText", L"DisplayColor", L"VoicemailCount", L"VoicemailCountVisibility",
            L"ShouldShowVoicemailButton", L"IsVisualVoicemailEnabled",
            L"IsRealTimeTextCallingEnabled", L"IsRealTimeTextCallingAutomaticEnabled",
            L"IsCallRecordingEnabled", L"IsBlockCallSettingOn",
            L"DoesCellularLineExist", L"DoesLineSupportingDialExist", L"IsInLinkedTileMode"});
    if (phoneChanged)
    {
        phoneChanged();
    }
}

Contact ^
CallsAppViewModel::FindContact(std::wstring const &id,
                               std::wstring const &name)
{
    if (id.empty())
    {
        return nullptr;
    }
    for (auto &person : Phone().People())
    {
        if (person.id == id)
        {
            return person.contact;
        }
    }
    auto contact = ref new Contact();
    contact->FirstName = Str(name);
    return contact;
}

Line const *
CallsAppViewModel::FindLine(GUID const &id)
{
    for (auto &line : m_lines)
    {
        if (IsEqualGUID(line.id, id))
        {
            return &line;
        }
    }
    return nullptr;
}

std::vector<Line>
CallsAppViewModel::DialLines()
{
    std::vector<Line> result;
    for (auto &line : m_lines)
    {
        if (line.canDial)
        {
            result.push_back(line);
        }
    }
    return result;
}

bool
CallsAppViewModel::DoesCellularLineExist()
{
    return std::any_of(m_lines.begin(), m_lines.end(),
                       [](Line const &line) { return line.cellular; });
}

String ^
CallsAppViewModel::Setting(wchar_t const *name)
{
    return As<String>(Windows::Storage::ApplicationData::Current->LocalSettings->Values->Lookup(
        ref new String(name)));
}

void
CallsAppViewModel::SetSetting(wchar_t const *name,
                              String ^value)
{
    Windows::Storage::ApplicationData::Current->LocalSettings->Values->Insert(ref new String(name),
                                                                              value);
}

GUID
CallsAppViewModel::OutgoingPhoneLineId()
{
    auto lines = DialLines();
    if (lines.empty())
    {
        return GUID_NULL;
    }
    if (!IsInLinkedTileMode() && !IsEmpty(m_launchLine) && FindLine(m_launchLine))
    {
        return m_launchLine;
    }
    if (auto saved = Setting(L"OutgoingPhoneLineId"))
    {
        for (auto &line : lines)
        {
            if (ToGuid(line.id).ToString() == saved)
            {
                return line.id;
            }
        }
    }
    return lines[0].id;
}

void
CallsAppViewModel::SetOutgoingPhoneLineId(GUID const &id)
{
    if (!FindLine(id) || IsEqualGUID(id, OutgoingPhoneLineId()))
    {
        return;
    }
    if (!IsEmpty(m_launchLine))
    {
        m_launchLine = id;
    }
    SetSetting(L"OutgoingPhoneLineId", ToGuid(id).ToString());
    OnPhoneChanged();
}

/*++

Routine Description:

    Two SIMs have a list each until they are linked.

--*/

GUID
CallsAppViewModel::ListsPhoneLineId()
{
    int cellular = 0;
    for (auto &line : m_lines)
    {
        cellular += line.cellular;
    }
    return cellular > 1 && !IsInLinkedTileMode() ? OutgoingPhoneLineId() : GUID_NULL;
}

bool
CallsAppViewModel::IsInLinkedTileMode()
{
    auto values = Windows::Storage::ApplicationData::Current->LocalSettings->Values;
    if (values->HasKey(L"LinesLinked"))
    {
        if (auto mode = dynamic_cast<Platform::IBox<bool> ^>(values->Lookup(L"LinesLinked")))
        {
            return mode->Value;
        }
    }

    //
    // Older builds of this port saved a string. Honor that preference
    // until the user next links or unlinks the lines.
    //
    if (values->HasKey(L"LinkedTiles"))
    {
        return Setting(L"LinkedTiles") != L"0";
    }

    return true;
}

void
CallsAppViewModel::SetLinked(bool linked)
{
    auto values = Windows::Storage::ApplicationData::Current->LocalSettings->Values;
    values->Insert(L"LinesLinked", WF::PropertyValue::CreateBoolean(linked));
    m_linkChanged = true;
    OnPhoneChanged();
}

/*++

Routine Description:

    Keep the last complete mapping available while the line watcher is
    enumerating. A default line obtained after a timeout is useful for
    dialing but cannot establish which lines belong to the two tiles.

--*/

void
CallsAppViewModel::RefreshTiles()
{
    try
    {
        auto local = Windows::Storage::ApplicationData::Current->LocalSettings;
        if (!m_mappingLoaded)
        {
            m_mappingLoaded = Tiles::ReadMapping(local, m_tileMapping);
        }

        auto stable = [] { return Phone().HasStableLineSnapshot(); };
        if (m_mappingLoaded && stable())
        {
            bool linked = IsInLinkedTileMode();
            auto snapshot = Tiles::BuildMapping(m_lines, linked);
            if (!Tiles::SameMapping(m_tileMapping, snapshot))
            {
                auto reason = m_linkChanged                  ? Tiles::Update::LinkChanged
                              : m_tileMapping.primary.empty() ? Tiles::Update::Initialize
                                                              : Tiles::Update::LinesChanged;

                if (Tiles::RefreshMapping(local, m_lines, linked, reason, stable, m_tileMapping))
                {
                    m_linkChanged = false;
                }
            }
            else
            {
                m_linkChanged = false;
            }
        }
    }
    catch (Platform::Exception ^)
    {
        Note(L"Tile settings unavailable");
    }

    auto line = IsEmpty(m_tileLine) ? nullptr : &m_tileLine;
    auto tile = Tiles::ResolveLaunchTile(m_tileMapping, m_launchTile, line);
    m_showApplicationEntries = IsPrimaryHistoryTile(tile);
}

void
CallsAppViewModel::SetLaunchSource(GUID const &id,
                                   String ^tileId)
{
    m_launchLine = id;
    if (tileId)
    {
        m_launchTile = Std(tileId);
        m_tileLine = id;
    }

    if (m_started)
    {
        OnPhoneChanged();
    }
}

String ^
CallsAppViewModel::CallHistoryBrandingText()
{
    if (!HasMultipleLines())
    {
        return DialerBrandingText();
    }
    return Text(L"IDS_DEFAULT_BRANDING");
}

String ^
CallsAppViewModel::DialerBrandingText()
{
    auto line = FindLine(OutgoingPhoneLineId());
    return line && !line->network.empty() ? Str(line->network) : Text(L"IDS_DEFAULT_BRANDING");
}

Windows::UI::Color
CallsAppViewModel::DisplayColor()
{
    auto line = FindLine(OutgoingPhoneLineId());
    if (line && HasMultipleLines() && line->color.A)
    {
        return line->color;
    }
    return (ref new Windows::UI::ViewManagement::UISettings())
        ->GetColorValue(Windows::UI::ViewManagement::UIColorType::Accent);
}

static Line const *
VoicemailLine(CallsAppViewModel ^app)
{
    auto line = app->FindLine(app->OutgoingPhoneLineId());
    return line && line->cellular ? line : nullptr;
}

unsigned
CallsAppViewModel::VoicemailCount()
{
    auto line = FindLine(OutgoingPhoneLineId());
    return CountVoicemailMessages(m_lines, line, IsInLinkedTileMode());
}

bool
CallsAppViewModel::VoicemailCountVisibility()
{
    return VoicemailCount() != 0;
}

bool
CallsAppViewModel::IsVisualVoicemailEnabled()
{
    auto line = VoicemailLine(this);
    return line && Phone().HasVisualVoicemail(line->id);
}

bool
CallsAppViewModel::IsRealTimeTextCallingEnabled()
{
    auto line = FindLine(OutgoingPhoneLineId());
    return line && line->rtt;
}

bool
CallsAppViewModel::IsRealTimeTextCallingAutomaticEnabled()
{
    auto line = FindLine(OutgoingPhoneLineId());
    return line && line->rttAutomatic;
}

bool
CallsAppViewModel::IsCallRecordingEnabled()
{
    return std::any_of(m_lines.begin(), m_lines.end(),
                       [](Line const &line) { return !line.recordingApp.empty(); });
}

bool
CallsAppViewModel::IsSmartDialerNameMatchEnabled()
{
    auto value = Setting(L"SmartDialerNameMatch");
    return !value || value != L"0";
}

void
CallsAppViewModel::SetSmartDialerNameMatchEnabled(bool on)
{
    SetSetting(L"SmartDialerNameMatch", on ? L"1" : L"0");
    Notify({L"IsSmartDialerNameMatchEnabled"});
}

bool
CallsAppViewModel::Dial(std::wstring const &number,
                        std::wstring const &name,
                        bool video,
                        bool rtt)
{
    if (number.empty())
    {
        return false;
    }

    auto line = OutgoingPhoneLineId();
    return Phone().Dial(line, number, name, video, rtt);
}

void
CallsAppViewModel::OnLaunchPhonebook(Object ^)
{
    VerbPicker::LaunchPhonebook();
}

void
CallsAppViewModel::DialVoicemailOf(Line const &line)
{
    if (line.voicemailNumber.empty())
    {
        Launch(L"ms-settings:phone");
    }
    else
    {
        Phone().Dial(line.id, line.voicemailNumber, Std(Text(L"IDS_VOICEMAIL")), false, false);
    }
}

void
CallsAppViewModel::OnLaunchVoicemail(Object ^parameter)
{
    if (IsVisualVoicemailEnabled() && Go().main)
    {
        Go().main(Tab::VisualVoicemail);
    }
    else
    {
        OnDialVoicemail(parameter);
    }
}

void
CallsAppViewModel::OnDialVoicemail(Object ^)
{
    std::vector<Line> lines;
    for (auto &line : m_lines)
    {
        if (line.cellular)
        {
            lines.push_back(line);
        }
    }
    if (lines.size() == 1)
    {
        DialVoicemailOf(lines[0]);
    }
    else if (lines.size() > 1)
    {
        Go().linePicker(Text(L"IDS_LINEPICKER_VOICEMAIL_TITLE"),
                        [this](GUID const &id)
                        {
                            if (auto line = FindLine(id))
                            {
                                DialVoicemailOf(*line);
                            }
                        });
    }
}

} // namespace CallsApp
