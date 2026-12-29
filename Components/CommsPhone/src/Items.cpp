/*++

Module Name:

    Items.cpp

Abstract:

    The entries of the lists: calls, contacts, messages, lines.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "ViewModels.h"
#include "Texts.h"

//
// The entries of the lists.
//
namespace CallsApp
{
//
// GET(Self, Name, expression with vm)
//
#define GET(Self, Name, Value)                                                                     \
    Property                                                                                       \
    {                                                                                              \
        L#Name,                                                                                    \
            [](Bindable ^o) -> Object ^                                                            \
        {                                                                                          \
            auto vm = safe_cast<Self ^>(o);                                                        \
            return Value;                                                                          \
        },                                                                                         \
            nullptr                                                                                \
    }

static std::wstring
CallerName(Call const &call)
{
    if (call.withheld)
    {
        return Std(Text(L"IDS_PRIVATE"));
    }
    if (!call.name.empty())
    {
        return call.name;
    }
    if (call.number.empty())
    {
        return Std(Text(L"IDS_UNKNOWN"));
    }
    return FormatNumber(call.number);
}

CallItem::CallItem(std::vector<Call> group) : m_group(std::move(group))
{
    PersonContact = App()->FindContact(First().contactId, First().name);
    CallIdentifier = Str(CallerName(First()));
    Delete = ref new DelegateCommand(ref new ExecuteHandler(this, &CallItem::OnDelete));
    AddToSpeedDial =
        ref new DelegateCommand(ref new ExecuteHandler(this, &CallItem::OnAddToSpeedDial));
    ToggleItemBlocked =
        ref new DelegateCommand(ref new ExecuteHandler(this, &CallItem::OnToggleItemBlocked));
    RemindMe = ref new DelegateCommand(ref new ExecuteHandler(this, &CallItem::OnRemindMe));
    GoToRealTimeTextChatMessages =
        ref new DelegateCommand(ref new ExecuteHandler(this, &CallItem::OnChat));
    UpdateTexts();
}

std::vector<Property> const &
CallItem::Properties()
{
    static std::vector<Property> const all = {
        GET(CallItem, IsBareCall, vm->IsBareCall()),
        GET(CallItem, Delete, vm->Delete),
        GET(CallItem, AddToSpeedDial, vm->AddToSpeedDial),
        GET(CallItem, AddToSpeedDialVisibility, vm->AddToSpeedDialVisibility()),
        GET(CallItem, ToggleItemBlocked, vm->ToggleItemBlocked),
        GET(CallItem, BlockNumberOrContactMenuContent, vm->BlockText()),
        GET(CallItem, BlockNumberOrContactMenuVisibility, vm->BlockVisibility()),
        GET(CallItem, RemindMe, vm->RemindMe),
        GET(CallItem, RemindMeMenuContent, Text(L"IDS_REMINDER_ACTION")),
        GET(CallItem, RemindMeMenuVisibility, Visibility::Collapsed), // was there with Cortana only
        GET(CallItem, GoToRealTimeTextChatMessages, vm->GoToRealTimeTextChatMessages),
        GET(CallItem, RealTimeTextChatMessagesMenuItemVisibility, ToVisibility(vm->First().rtt)),
        GET(CallItem, IsRealTimeTextChatMessagesMenuItemEnabled,
            !vm->First().sent.empty() || !vm->First().received.empty()),
    };
    return all;
}

String ^
CallItem::TypeText()
{
    switch (First().kind)
    {
    case CallKind::Outgoing:
        return Text(L"IDS_OUTGOINGCALL");
    case CallKind::Missed:
        return Text(L"IDS_MISSEDCALL");
    case CallKind::Suppressed:
        return Text(L"IDS_SUPPRESSED_CALL");
    default:
        return Text(L"IDS_ANSWEREDCALL");
    }
}

void
CallItem::UpdateTexts()
{
    auto &call = First();
    std::wstring id = L"IDS_CALLHISTORY_SUBITEMFORMAT_";
    std::vector<std::wstring> values{HistoryTime(call.start)};
    auto video = Std(Text(L"IDS_VIDEOCALL"));
    auto method = !call.app.empty() ? call.app : call.numberKind;
    if (!method.empty())
    {
        id += L"METHOD";
        if (call.video)
        {
            id += L"_VIDEO";
            values.push_back(video);
        }
        values.push_back(method);
    }
    else
    {
        id += L"NOMETHOD";
        if (call.video)
        {
            id += L"_VIDEO";
            values.push_back(video);
        }
        else if (!call.location.empty())
        {
            id += L"_CATEGORY";
            values.push_back(call.location);
        }
    }
    values.push_back(Std(TypeText()));
    if (call.rtt && !call.video)
    {
        id += L"_REAL_TIME_TEXT";
        values.push_back(Std(Text(L"IDS_REAL_TIME_TEXT_CALL")));
    }
    CallDetails = Str(Format(id.c_str(), values));
    MoreDetails = call.kind == CallKind::Missed && call.ringing > 0 && call.ringing <= 10000000
                      ? Text(L"IDS_CALLHISTORY_ONESECONDRING")
                      : L"";
}

String ^
CallItem::AutomationName()
{
    return CallIdentifier + L" " + CallDetails + L" " + MoreDetails;
}

Visibility
CallItem::AddToSpeedDialVisibility()
{
    return ToVisibility(IsCallerActionable() && App()->DoesLineSupportingDialExist());
}

void
CallItem::ReadBlockState()
{
    auto request = m_blockMenu.Begin();
    Notify({L"BlockNumberOrContactMenuVisibility"});
    if (!IsCallerActionable() || !App()->IsBlockCallSettingOn())
    {
        return;
    }
    Platform::WeakReference weak(this);
    Phone().ReadBlocked(First().number, [weak, request](bool blocked)
    {
        auto item = weak.Resolve<CallItem>();
        if (item && item->m_blockMenu.Answer(request, blocked))
        {
            item->Notify({L"BlockNumberOrContactMenuContent", L"BlockNumberOrContactMenuVisibility"});
        }
    });
}

Visibility
CallItem::BlockVisibility()
{
    return ToVisibility(m_blockMenu.Known() && IsCallerActionable() && App()->IsBlockCallSettingOn());
}

String ^
CallItem::BlockText()
{
    auto blocked = m_blockMenu.Blocked();
    if (IsBareCall())
    {
        return Text(blocked ? L"IDS_UNBLOCKNUMBER_TITLE" : L"IDS_BLOCKNUMBER_TITLE");
    }
    return Text(blocked ? L"IDS_UNBLOCKCONTACT_TITLE" : L"IDS_BLOCKCONTACT_TITLE");
}

void
CallItem::CallBack()
{
    if (IsNumberActionable())
    {
        App()->Dial(First().number, First().name, First().video,
                    First().rtt || App()->IsRealTimeTextCallingAutomaticEnabled());
    }
}

static void
ShowCard(std::wstring const &contactId,
         std::wstring const &number)
{
    if (!contactId.empty())
    {
        Launch(L"ms-people:viewcontact?ContactId=" + Escape(contactId));
    }
    else
    {
        Launch(L"ms-people:savetocontact?PhoneNumber=" + Escape(number));
    }
}

void
CallItem::GoToContactCard()
{
    if (IsCallerActionable())
    {
        ShowCard(First().contactId, First().number);
    }
}

void
CallItem::OnDelete(Object ^)
{
    std::vector<std::wstring> ids;
    for (auto &call : m_group)
    {
        ids.push_back(call.id);
    }
    Phone().DeleteCalls(ids);
}

void
CallItem::OnAddToSpeedDial(Object ^)
{
    if (App()->addToSpeedDial)
    {
        App()->addToSpeedDial(SpeedDial{First().name, First().number, First().numberKind,
                                        First().contactId, First().video});
    }
}

void
CallItem::OnToggleItemBlocked(Object ^)
{
    bool block;
    if (m_blockMenu.Take(block))
    {
        Notify({L"BlockNumberOrContactMenuVisibility"});
        if (IsCallerActionable() && App()->IsBlockCallSettingOn())
        {
            Phone().SetBlocked(First().number, block);
        }
    }
}

void
CallItem::OnRemindMe(Object ^)
{
}

void
CallItem::OnChat(Object ^)
{
    Go().chat(this);
}

CallHistoryItem::CallHistoryItem(std::vector<Call> group) : CallItem(std::move(group))
{
    GoToDetails =
        ref new DelegateCommand(ref new ExecuteHandler(this, &CallHistoryItem::OnGoToDetails));
}

std::vector<Property> const &
CallHistoryItem::Properties()
{
    static auto const all = [this]
    {
        auto list = CallItem::Properties();
        list.push_back(GET(CallHistoryItem, GoToDetails, vm->GoToDetails));
        return list;
    }();
    return all;
}

String ^
CallHistoryItem::CallCount()
{
    return m_group.size() > 1
               ? Str(Format(L"IDS_CALLHISTORY_COUNTFORMAT", {std::to_wstring(m_group.size())}))
               : L"";
}

String ^
CallHistoryItem::AutomationName()
{
    return CallIdentifier + L" " + CallCount() + L" " + CallDetails + L" " + MoreDetails;
}

void
CallHistoryItem::OnGoToDetails(Object ^)
{
    Go().details(this);
}

FilteredCallItem::FilteredCallItem(std::vector<Call> group,
                                   std::wstring const &filter,
                                   bool selecting)
    : CallItem(std::move(group))
{
    HighlightedCallIdentifier = Highlight(Std(CallIdentifier), filter);
    IsInMultiSelectMode = selecting;
}

CallDetailsItem::CallDetailsItem(Call call) : CallItem({std::move(call)})
{
}

std::vector<Property> const &
CallDetailsItem::Properties()
{
    static auto const all = [this]
    {
        auto list = CallItem::Properties();
        list.push_back(
            GET(CallDetailsItem, ShowTerminationCause, nullptr)); // Windows keeps no causes
        list.push_back(GET(CallDetailsItem, TerminationCauseVisibility, Visibility::Collapsed));
        return list;
    }();
    return all;
}

void
CallDetailsItem::UpdateTexts()
{
    auto &call = First();
    std::wstring id = L"IDS_CALLDETAILS_FORMAT_TYPE_DETAILS", text;
    auto type = Std(TypeText()), video = Std(Text(L"IDS_VIDEOCALL")),
         rtt = Std(Text(L"IDS_REAL_TIME_TEXT_CALL"));
    if (!call.numberKind.empty())
    {
        if (call.video)
        {
            text = Format((id + L"_METHOD_VIDEO").c_str(), {type, video, call.numberKind});
        }
        else if (call.rtt)
        {
            text = Format((id + L"_REAL_TIME_TEXT").c_str(), {type, call.numberKind, rtt});
        }
        else
        {
            text = Format(id.c_str(), {type, call.numberKind});
        }
    }
    else if (call.video)
    {
        text = Format((id + L"_NOMETHOD_VIDEO").c_str(), {type, video});
    }
    else if (call.rtt)
    {
        text = Format((id + L"_NOMETHOD_REAL_TIME_TEXT").c_str(), {type, rtt});
    }
    else
    {
        text = type;
    }
    CallIdentifier = Str(FormatNumber(call.number));
    if (CallIdentifier->IsEmpty())
    {
        CallIdentifier = Str(CallerName(call));
    }
    auto time = DetailsTime(call.start);
    MoreDetails = Str(call.duration > 0 ? Format(L"IDS_CALLDETAILS_FORMAT_MORE_DETAILS",
                                                 {time, Duration(call.duration)})
                                        : time);
    CallDetails = Str(Format(L"IDS_CALLDETAILSSUBHEADER_FORMAT_TYPE", {text, Std(MoreDetails)}));
    CallAttribution = Str(call.app);
}

SpeedDialItem::SpeedDialItem(SpeedDial from) : entry(std::move(from))
{
    PersonContact = App()->FindContact(entry.contactId, entry.name);
}

String ^
SpeedDialItem::Header()
{
    return Str(entry.name.empty() ? FormatNumber(entry.number) : entry.name);
}

String ^
SpeedDialItem::SubHeader()
{
    auto method = entry.kind;
    if (method.empty() && !entry.name.empty())
    {
        method = FormatNumber(entry.number);
    }
    if (!entry.video)
    {
        return Str(method);
    }
    auto video = Std(Text(L"IDS_VIDEOCALL"));
    return Str(method.empty() ? video
                              : Format(L"IDS_SMARTDIALERITEM_PHONE_DETAIL_FORMAT_CALLMETHOD_VIDEO",
                                       {video, method}));
}

String ^
SpeedDialItem::AutomationName()
{
    return Header() + L" " + SubHeader();
}

void
SpeedDialItem::Call()
{
    App()->Dial(entry.number, entry.name, entry.video);
}

SmartDialerItem::SmartDialerItem(Person const &person,
                                 Number const &number,
                                 RichText ^name,
                                 RichText ^digits,
                                 bool)
    : m_person(person),
      m_number(number)
{
    IsNumberUsedAsName = person.name.empty();
    HighlightedCallIdentifier = IsNumberUsedAsName ? digits : name;
    HighlightedCallerNumber = IsNumberUsedAsName ? ref new RichText({}) : digits;
    PhoneDetail =
        Str(number.kind.empty() || IsNumberUsedAsName
                ? number.kind
                : Format(L"IDS_SMARTDIALERITEM_PHONE_DETAIL_FORMAT_IN_SUBITEM_TEXT_WITH_NUMBER",
                         {number.kind}));
}

String ^
SmartDialerItem::AutomationName()
{
    auto number = FormatNumber(m_number.number);
    return Str(m_person.name.empty() ? number : m_person.name + L" " + Std(PhoneDetail) + number);
}

void
SmartDialerItem::Call()
{
    App()->Dial(m_number.number, m_person.name);
}

void
SmartDialerItem::GoToContactCard()
{
    ShowCard(m_person.id, m_number.number);
}

VoicemailItem::VoicemailItem(Voicemail from,
                             VisualVoicemailViewModel ^owner)
    : message(std::move(from)),
      m_owner(owner)
{
    m_line = App()->OutgoingPhoneLineId();
    PersonContact = App()->FindContact(message.contactId, message.name);
    VoiceMailIdentifier = !message.name.empty()    ? Str(message.name)
                          : message.number.empty() ? Text(L"IDS_UNKNOWN")
                                                   : Str(FormatNumber(message.number));
    auto time = HistoryTime(message.time);
    VoiceMailDetails = Str(message.numberKind.empty() ? time
                                                      : Format(L"IDS_VVM_SUBITEMFORMAT_METHOD",
                                                               {time, message.numberKind}));
    MoreDetails = Str(Duration(message.duration));
    total = message.duration;
    Delete = ref new DelegateCommand(ref new ExecuteHandler(this, &VoicemailItem::OnDelete));
    Share = ref new DelegateCommand(ref new ExecuteHandler(this, &VoicemailItem::OnShare));
}

std::vector<Property> const &
VoicemailItem::Properties()
{
    static std::vector<Property> const all = {
        GET(VoicemailItem, Delete, vm->Delete),
        GET(VoicemailItem, AddToSpeedDial, vm->AddToSpeedDial),
        GET(VoicemailItem, AddToSpeedDialVisibility, ToVisibility(!vm->message.number.empty())),
    };
    return all;
}

ICommand ^
VoicemailItem::AddToSpeedDial::get()
{
    return ref new DelegateCommand(ref new ExecuteHandler(this, &VoicemailItem::OnAddToSpeedDial));
}

void
VoicemailItem::OnAddToSpeedDial(Object ^)
{
    App()->addToSpeedDial(
        SpeedDial{message.name, message.number, message.numberKind, message.contactId});
}

String ^
VoicemailItem::AutomationName()
{
    return VoiceMailIdentifier + L" " + VoiceMailDetails + L" " + MoreDetails;
}

String ^
VoicemailItem::RemainingPlaybackTime()
{
    auto seconds = static_cast<unsigned>((std::max)(0ll, total - position) / 10000000);
    auto rest = std::to_wstring(seconds % 60);
    return Str(Format(L"IDS_VVM_PLAYBACKDURATION_FORMAT",
                      {std::to_wstring(seconds / 60), rest.size() < 2 ? L"0" + rest : rest}));
}

double
VoicemailItem::SliderPosition()
{
    return total > 0 ? 100.0 * position / total : 0;
}

void
VoicemailItem::SetPlaying(bool on)
{
    IsPlaying = on;
    Notify({L"IsPlaying"});
}

void
VoicemailItem::SetSelected(bool on)
{
    IsSelected = on;
    Notify({L"IsSelected"});
}

void
VoicemailItem::SetHeard()
{
    message.heard = true;
    Notify({L"IsHeard"});
}

void
VoicemailItem::Fetch(std::function<void(std::wstring)> ready)
{
    if (!m_file.empty())
    {
        ready(m_file);
        return;
    }
    Phone().FetchVoicemail(m_line, message.id,
                           [this, ready](std::wstring file)
                           {
                               if (!m_file.empty() && file != m_file)
                               {
                                   DeleteFileW(m_file.c_str());
                               }
                               m_file = file;
                               ready(file);
                           });
}

void
VoicemailItem::CleanUp()
{
    if (!m_file.empty())
    {
        DeleteFileW(m_file.c_str());
    }
    m_file.clear();
}

void
VoicemailItem::SetPosition(long long at,
                           long long length)
{
    position = at;
    if (length > 0)
    {
        total = length;
    }
    Notify({L"SliderPosition", L"RemainingPlaybackTime"});
}

void
VoicemailItem::Call()
{
    if (!message.number.empty())
    {
        App()->Dial(message.number, message.name);
    }
}

void
VoicemailItem::GoToContactCard()
{
    if (!message.number.empty())
    {
        ShowCard(message.contactId, message.number);
    }
}

void
VoicemailItem::OnDelete(Object ^)
{
    if (auto owner = m_owner.Resolve<VisualVoicemailViewModel>())
    {
        owner->DeleteMessage(this);
    }
}

void
VoicemailItem::OnShare(Object ^)
{
    using namespace Windows::ApplicationModel::DataTransfer;
    Fetch(
        [this](std::wstring file)
        {
            if (file.empty())
            {
                return;
            }
            auto manager = DataTransferManager::GetForCurrentView();
            m_sharing = manager->DataRequested +=
                ref new WF::TypedEventHandler<DataTransferManager ^, DataRequestedEventArgs ^>(
                    this, &VoicemailItem::OnDataRequested);
            DataTransferManager::ShowShareUI();
        });
}

void
VoicemailItem::OnDataRequested(Windows::ApplicationModel::DataTransfer::DataTransferManager ^
                                   sender,
                               Windows::ApplicationModel::DataTransfer::DataRequestedEventArgs ^
                                   args)
{
    using namespace Windows::Storage;
    sender->DataRequested -= m_sharing;
    auto request = args->Request;
    auto deferral = request->GetDeferral();
    request->Data->Properties->Title = Text(L"IDS_SHARE_VOICEMAIL_TITLE");
    concurrency::create_task(StorageFile::GetFileFromPathAsync(Str(m_file)))
        .then(
            [request, deferral](concurrency::task<StorageFile ^> file)
            {
                try
                {
                    auto files = ref new Platform::Collections::Vector<IStorageItem ^>();
                    files->Append(file.get());
                    request->Data->SetStorageItems(files);
                }
                catch (Platform::Exception ^)
                {
                }
                deferral->Complete();
            });
}

LinePickerItem::LinePickerItem(Line const &line) : id(line.id)
{
    Description = Str(line.network.empty() || line.network == line.name ? line.name
                      : line.name.empty()
                          ? line.network
                          : Format(L"IDS_LINEPICKER_ITEM_DESCRIPTION", {line.name, line.network}));
}

std::vector<Property> const &
LinePickerItem::Properties()
{
    static std::vector<Property> const all = {GET(LinePickerItem, Description, vm->Description)};
    return all;
}
} // namespace CallsApp
