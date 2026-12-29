/*++

Module Name:

    OtherPages.cpp

Abstract:

    Settings, details of a message, the people of a conversation and the numbers of a contact.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Sync.h"
#include "Texts.h"
#include "Tiles.h"
#include "Views.h"

using Platform::Collections::Vector;

namespace Microsoft::Apps::Messaging
{
namespace Controls
{
static std::vector<std::wstring>
PackageVersionParts()
{
    auto version = Windows::ApplicationModel::Package::Current->Id->Version;

    return {std::to_wstring(version.Major), std::to_wstring(version.Minor),
            std::to_wstring(version.Build), std::to_wstring(version.Revision)};
}

AboutControl::AboutControl()
{
    LOAD(L"AboutControl");

    p.Text(2, Text(L"AboutDialog_Title"));
    p.Text(3, Str(Format(L"AboutDialog_VersionFormat", PackageVersionParts())));
    p.Text(4, Text(L"AboutDialog_Copyright_1"));
    p.Text(5, Text(L"AboutDialog_Copyright_2"));
    p.Text(10, Text(L"AboutDialog_PrivacyStatement"));
    p.Text(11, Text(L"AboutDialog_ServiceAgreement"));
    p.Text(12, Text(L"AboutDialog_SoftwareLicenseTerms"));

    p.Get<WUXC::Button>(8)->Content = CommonText(L"Feedback_AppBarMenuItem");
    p.Click(8, ref new WUX::RoutedEventHandler(this, &AboutControl::OnSendFeedback));
    p.Click(6, ref new WUX::RoutedEventHandler(this, &AboutControl::OnOssAttributionsClick));

    LoadOssAttributionsLinks();
}

void
AboutControl::LoadOssAttributionsLinks()
{
    //
    // The first account state provider with attribution information owns
    // both the label and the source. The WebView stays deferred until click.
    //
    for (auto const &line : CurrentLines())
    {
        if (line.ossAttributions)
        {
            p.Text(9, Str(line.ossAttributions->label));
            m_ossSource = Str(line.ossAttributions->source);
            p.Show(6, true);
            return;
        }
    }

    m_ossSource = L"ms-appx-web://";
    p.Show(6, false);
}

void
AboutControl::OnOssAttributionsClick(Object ^,
                                     RoutedEventArgs ^)
{
    if (!p.Get<WUXC::WebView>(7))
    {
        auto web = Named<WUXC::WebView>(this, L"OssAttributionsWebView");
        web->Source = ref new WF::Uri(m_ossSource);
    }

    p.Show(7, true);
}

void
AboutControl::OnSendFeedback(Object ^,
                             RoutedEventArgs ^)
{
    //
    // The feedback metadata is an array of single-property objects.
    // EscapeUriString preserves the brackets, comma and colons. Only the
    // braces and quotes need escaping for these fixed keys and four UInt16s.
    //
    auto version = Fill(L"{0}.{1}.{2}.{3}", PackageVersionParts());
    std::wstring metadata = LR"({"Metadata":[{"AppVersion":")" + version +
                            LR"("},{"PageName":"Settings"}]})";
    std::wstring uri = L"windows-feedback:?ContextID=274&Metadata=";

    for (auto ch : metadata)
    {
        switch (ch)
        {
        case L'{':
            uri += L"%7B";
            break;
        case L'}':
            uri += L"%7D";
            break;
        case L'"':
            uri += L"%22";
            break;
        default:
            uri += ch;
            break;
        }
    }

    Messaging::Open(uri);
}
} // namespace Controls

namespace Views
{
enum
{
    TilesTitle = 2,
    TilesDescription = 3,
    TilesAction = 4,
    TilesCancel = 5,
};

LinkTilesPage::LinkTilesPage() : m_link(!TilesLinked())
{
    LOAD(L"LinkTilesPage");
    auto link = m_link;
    p.Text(TilesTitle, Messaging::Text(link ? L"LinkTilesPage_LinkedMode_Title"
                                            : L"LinkTilesPage_UnlinkedMode_Title"));
    p.Text(TilesDescription, Messaging::Text(link ? L"LinkTilesPage_LinkedMode_Description"
                                                  : L"LinkTilesPage_UnlinkedMode_Description"));
    p.Text(TilesAction, Messaging::Text(link ? L"LinkTilesPage_LinkedMode_ActionButtonText"
                                             : L"LinkTilesPage_UnlinkedMode_ActionButtonText"));
    p.Text(TilesCancel, Messaging::Text(L"LinkTilesPage_CancelButtonText"));
    for (auto id : {6, 7, 8, 9}) // one tile, an arrow, two tiles
    {
        p.Show(id, !link);
    }
    for (auto id : {10, 11, 12, 13}) // the other way round
    {
        p.Show(id, link);
    }
    p.Click(TilesAction,
            Calls<LinkTilesPage>(this, [](LinkTilesPage ^self) { Start(self->Change()); }));
    p.Click(TilesCancel, Calls<LinkTilesPage>(this, [](LinkTilesPage ^) { Go().back(); }));
}

/*++

Routine Description:

    The list then shows the messages of the first SIM, whose tile the one of the app has become.

--*/

Task<void>
LinkTilesPage::Change()
{
    auto self = this;
    self->p.Enable(TilesAction, false);
    if (co_await LinkTiles(self->m_link))
    {
        TheInbox()->SetLine(LineOfTile(nullptr));
        Go().list();
        co_return;
    }
    co_await Ask(Messaging::Text(L"LinkTilesPage_Error_Title"),
                 Messaging::Text(L"LinkTilesPage_Error_Body"),
                 Messaging::Text(L"LinkTilesPage_Error_CloseButton"));
    self->p.Enable(TilesAction, true);
}

SettingsPage::SettingsPage()
{
    LOAD(L"SettingsPage");
    p.Text(11, Messaging::Text(L"SettingsPage_Title"));
    p.Text(6, Messaging::Text(L"SettingsPage_SystemSettingsTitle"));
    p.Text(9, Messaging::Text(L"SettingsPage_SystemSettingsText"));
    p.Text(3, Messaging::Text(L"SettingsPage_MessagingHistoryAndSyncTitle"));
    for (auto id : {3, 4, 5}) // the account and the sync
    {
        p.Show(id, Sync().IsPresent());
    }
    if (auto back = p.Get<WUXC::Button>(10))
    {
        SetName(back, Messaging::Text(L"BackButtonLabel"));
    }
    p.Click(10, Calls<SettingsPage>(this, [](SettingsPage ^) { Go().back(); }));
    p.Click(7, Calls<SettingsPage>(this, [](SettingsPage ^)
                                   { Messaging::Open(L"ms-settings:messaging"); }));
}

//
// Texts that the page binds.
//
ref class DetailsModel sealed : Bindable
{
  internal:
    DetailsModel(Message const &of) : message(of)
    {
    }

    Message message;

    String ^
    Kind()
    {
        return Messaging::Text(message.rcs   ? L"MessageDetails_TransportType_Chat"
                               : message.mms ? L"MessageDetails_TransportType_MMS"
                                             : L"MessageDetails_TransportType_Text");
    }

    std::vector<Property> const &
    Properties() override
    {
        static std::vector<Property> const all = {
            {L"PageTitleLabel",
             [](Bindable ^) -> Object ^ { return Messaging::Text(L"MessageDetails_PageTitle"); }},
            {L"TransportTypeLabel", [](Bindable ^) -> Object ^
             { return Messaging::Text(L"MessageDetails_TransportTypeLabel"); }},
            {L"TransportTypeText",
             [](Bindable ^o) -> Object ^ { return safe_cast<DetailsModel ^>(o)->Kind(); }},
        };
        return all;
    }
};

ref class DeliveryItem sealed : Bindable
{
  internal:
    DeliveryItem(Recipient ^of,
                 std::wstring const &with)
        : person(of),
          status(with)
    {
    }

    Recipient ^person;
    std::wstring status;

    String ^
    Representation() override
    {
        return Str(person->name + L", " + status);
    }

    std::vector<Property> const &
    Properties() override
    {
        static std::vector<Property> const all = {
            {L"RecipientName", [](Bindable ^o) -> Object ^
             { return BoxText(Str(safe_cast<DeliveryItem ^>(o)->person->name)); }},
            {L"DeliveryStatus", [](Bindable ^o) -> Object ^
             { return BoxText(Str(safe_cast<DeliveryItem ^>(o)->status)); }},
            {L"TransportTypeText", [](Bindable ^) -> Object ^ { return BoxText(L""); }},
            {L"Contact",
             [](Bindable ^o) -> Object ^ { return safe_cast<DeliveryItem ^>(o)->person; }},
        };
        return all;
    }
};

MessageDetailsPage::MessageDetailsPage()
{
    LOAD(L"MessageDetailsPage");
    if (auto back = p.Get<WUXC::Button>(7))
    {
        SetName(back, Messaging::Text(L"BackButtonLabel"));
    }
    p.Click(7, Calls<MessageDetailsPage>(this, [](MessageDetailsPage ^) { Go().back(); }));
}

static std::wstring
Delivery(Message const &message,
         std::wstring const &number)
{
    auto among = [&](std::vector<std::wstring> const &people)
    {
        return std::any_of(people.begin(), people.end(),
                           [&](std::wstring const &other) { return SameNumber(other, number); });
    };
    if (message.incoming)
    {
        return MessageTime(message.time);
    }
    if (among(message.readBy))
    {
        return Std(Messaging::Text(L"MessageItemStatus_Read"));
    }
    if (among(message.delivered))
    {
        return Trim(Format(L"DeliveryStatus_DeliveredFormat", {L""}));
    }
    auto status = message.status;
    for (auto &each : message.recipients)
    {
        if (SameNumber(each.first, number))
        {
            status = each.second;
        }
    }
    switch (status)
    {
    case ChatMessageStatus::Sent:
        return Std(Messaging::Text(L"DeliveryStatus_Sent"));
    case ChatMessageStatus::Sending:
        return Std(Messaging::Text(L"DeliveryStatus_Sending"));
    case ChatMessageStatus::SendFailed:
    case ChatMessageStatus::SendRetryNeeded:
        return Std(Messaging::Text(L"DeliveryStatus_Undelivered"));
    case ChatMessageStatus::Cancelled:
        return Std(Messaging::Text(L"DeliveryStatus_Cancelled"));
    case ChatMessageStatus::Declined:
        return Std(Messaging::Text(L"DeliveryStatus_Declined"));
    default:
        return Std(Messaging::Text(L"DeliveryStatus_Unknown"));
    }
}

void
MessageDetailsPage::OnNavigatedTo(NavigationEventArgs ^args)
{
    auto item = dynamic_cast<MessageItem ^>(args->Parameter);
    if (!item)
    {
        return;
    }
    DataContext = ref new DetailsModel(item->data);
    auto people = ref new Vector<Object ^>();
    if (item->data.incoming)
    {
        people->Append(
            ref new DeliveryItem(FindRecipient(item->data.from), Delivery(item->data, L"")));
    }
    else
    {
        for (auto &number : item->data.to)
        {
            people->Append(
                ref new DeliveryItem(FindRecipient(number), Delivery(item->data, number)));
        }
    }
    if (auto list = p.Get<WUXC::ListView>(5))
    {
        list->SelectionMode = WUXC::ListViewSelectionMode::None;
        list->ItemsSource = people;
    }
}

GroupPage::GroupPage()
{
    LOAD(L"GroupPage");
    PutText(this, L"PageTitle", Std(Messaging::Text(L"GroupPage_PageTitle")));
    if (auto back = Named<WUXC::Button>(this, L"BackButton"))
    {
        SetName(back, Messaging::Text(L"BackButtonLabel"));
        back->Click += Calls<GroupPage>(this, [](GroupPage ^) { Go().back(); });
    }
    //
    // The chat service of the original could not change the name or the members of a group either.
    //
    PutText(this, L"GroupChatNameLabel", Std(Messaging::Text(L"GroupPage_GroupNameLabel")));
    for (auto name : {L"GroupChatNameLabel", L"ReadOnlyGroupChatName", L"EditableGroupChatName",
                      L"GroupPageCommandBar"})
    {
        if (auto part = Named<WUX::FrameworkElement>(this, name))
        {
            part->Visibility = WUX::Visibility::Collapsed;
        }
    }
}

WUXM::IComponentConnector ^
GroupPage::Template(int id,
                    Object ^target)
{
    if (id != 13)
    {
        return nullptr;
    }
    return ref new ItemView(safe_cast<WUX::FrameworkElement ^>(target), [](ItemView ^view)
                            { view->Text(14, safe_cast<Recipient ^>(view->Item)->name); });
}

void
GroupPage::OnNavigatedTo(NavigationEventArgs ^args)
{
    auto request = dynamic_cast<PeopleRequest ^>(args->Parameter);
    auto list = Named<WUXC::ListView>(this, L"RecipientsList");
    if (!request || !list)
    {
        return;
    }
    if (!request->name.empty())
    {
        PutText(this, L"ReadOnlyGroupChatName", request->name);
        for (auto name : {L"GroupChatNameLabel", L"ReadOnlyGroupChatName"})
        {
            if (auto part = Named<WUX::FrameworkElement>(this, name))
            {
                part->Visibility = WUX::Visibility::Visible;
            }
        }
    }
    auto people = ref new Vector<Object ^>();
    for (auto person : request->people)
    {
        people->Append(person);
    }
    PutText(this, L"RecipientsListTitle",
            FormatCount(L"ConversationItem_RecipientsCountFormat", people->Size));
    list->SelectionMode = WUXC::ListViewSelectionMode::None;
    list->IsItemClickEnabled = true;
    list->ItemClick += ref new WUXC::ItemClickEventHandler(
        [](Object ^, WUXC::ItemClickEventArgs ^args)
        {
            auto person = safe_cast<Recipient ^>(args->ClickedItem);
            if (person->contact && !person->contact->Id->IsEmpty())
            {
                Messaging::Open(L"ms-people:viewcontact?ContactId=" + Std(person->contact->Id));
            }
            else
            {
                Messaging::Open(L"ms-people:savetocontact?PhoneNumber=" +
                                Std(WF::Uri::EscapeComponent(Str(person->number))));
            }
        });
    list->ItemsSource = people;
}

ref class NumberItem sealed : Bindable
{
  internal:
    NumberItem(Number const &of) : number(of)
    {
    }

    Number number;

    String ^
    Representation() override
    {
        return Str(number.label.empty() ? FormatNumber(number.number)
                                        : Format(L"SwitchNumberMenu_AddressFormat",
                                                 {FormatNumber(number.number), number.label}));
    }
};

ContactAddressesPage::ContactAddressesPage()
{
    LOAD(L"ContactAddressesPage");
    Platform::WeakReference weak(this);
    p.Get<WUXC::ListView>(4)->ItemClick += ref new WUXC::ItemClickEventHandler(
        [weak](Object ^, WUXC::ItemClickEventArgs ^args)
        {
            auto self = weak.Resolve<ContactAddressesPage>();
            auto item = dynamic_cast<NumberItem ^>(args->ClickedItem);
            if (self && item && self->m_chosen)
            {
                self->m_chosen(item->number.number);
            }
        });
}

WUXM::IComponentConnector ^
ContactAddressesPage::Template(int id,
                               Object ^target)
{
    if (id != 5)
    {
        return nullptr;
    }
    auto view = ref new ItemView(safe_cast<WUX::FrameworkElement ^>(target), [](ItemView ^view)
                                 { view->Text(5, Std(view->Item->Representation())); });
    view->Connect(5, target);
    return view;
}

void
ContactAddressesPage::OnNavigatedTo(NavigationEventArgs ^args)
{
    auto request = dynamic_cast<NumbersRequest ^>(args->Parameter);
    if (!request)
    {
        return;
    }
    m_chosen = request->chosen;
    p.Text(3, Str(request->person.name));
    auto numbers = ref new Vector<Object ^>();
    for (auto &number : request->person.numbers)
    {
        numbers->Append(ref new NumberItem(number));
    }
    p.Get<WUXC::ListView>(4)->ItemsSource = numbers;
}
} // namespace Views
} // namespace Microsoft::Apps::Messaging
