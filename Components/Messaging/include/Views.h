/*++

Module Name:

    Views.h

Abstract:

    The pages of the app.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Controls.h"

namespace Microsoft::Apps::Messaging
{
namespace Views
{
using namespace Controls;
using WUX::Navigation::NavigationEventArgs;
using WUX::Navigation::NavigatingCancelEventArgs;

//
// What a page is opened with.
//
ref class ChatRequest sealed
{
  internal:
    ChatRequest(std::wstring const &of,
                std::wstring const &initialBody,
                std::wstring const &initialTransport,
                std::wstring const &messageId)
        : conversation(of), body(initialBody), transport(initialTransport), searchMessageId(messageId)
    {
    }

    std::wstring conversation;
    std::wstring body;
    std::wstring transport;
    std::wstring searchMessageId;
};

ref class ComposeRequest sealed
{
  internal:
    ComposeRequest(NewMessage const &of) : message(of)
    {
    }

    NewMessage message;
};

ref class PeopleRequest sealed
{
  internal:
    PeopleRequest(Recipients const &of,
                  std::wstring const &with)
        : people(of),
          name(with)
    {
    }

    std::wstring name; // of the group
    Recipients people;
};

ref class NumbersRequest sealed
{
  internal:
    NumbersRequest(Person const &of,
                   std::function<void(std::wstring)> call)
        : person(of),
          chosen(std::move(call))
    {
    }

    Person person;
    std::function<void(std::wstring)> chosen;
};

ref class ConversationPage sealed : PageBase
{
  internal:
    ConversationPage();
    bool
    GoBack() override;
    bool
    OnShortcut(Windows::System::VirtualKey key,
               bool control) override;

  protected:
    virtual void
    OnNavigatedTo(NavigationEventArgs ^args) override;
    virtual void
    OnNavigatedFrom(NavigationEventArgs ^args) override;

  private:
    ConversationList ^m_list;
    WF::EventRegistrationToken m_window{};
    bool m_canBlock = false;
    void
    OnWindow(Object ^sender,
             Windows::UI::Core::WindowActivatedEventArgs ^args);
    void
    Select(bool on);
    void
    UpdateCommands();
    void
    UpdateHeader();
    Task<void>
    DeleteSelected();
};

ref class LandingPage sealed : PageBase
{
  internal:
    LandingPage();
};

ref class SearchPage sealed : PageBase
{
  internal:
    SearchPage();

  protected:
    virtual void
    OnNavigatedTo(NavigationEventArgs ^args) override;

  private:
    int m_version = 0;
    WUX::DispatcherTimer ^m_timer;
    Task<void>
    Search();
};

//
// Whether the chat service or SMS carries the message that is being written. The answer can take a
// moment, SMS is used until then.
//
ref class Carrier sealed
{
  internal:
    std::function<void()> changed;

    bool
    IsService()
    {
        return m_able && !m_sms;
    }

    bool
    HasChoice()
    {
        return m_able && !m_group;
    }

    //
    // One of the recipients is an emergency number. Nothing keeps the user from sending then.
    //
    bool
    IsEmergency()
    {
        return m_emergency;
    }

    void
    Prefer(bool sms)
    {
        m_sms = sms;
    }

    void
    Update(Message const &message,
           bool existing,
           bool group,
           long long unanswered);
    void
    Forget(); // asks again

  private:
    std::wstring m_key;
    int m_version = 0;
    bool m_able = false;
    bool m_group = false;
    bool m_existing = false;
    bool m_sms = false;
    bool m_emergency = false;
    Task<void>
    LookForEmergency(std::vector<std::wstring> people,
                     int version);
    Task<void>
    Decide(Message message,
           int version);
};

ref class ChatPage sealed : PageBase
{
  internal:
    ChatPage();
    bool
    GoBack() override;

  protected:
    virtual void
    OnNavigatedTo(NavigationEventArgs ^args) override;
    virtual void
    OnNavigatedFrom(NavigationEventArgs ^args) override;

  private:
    std::wstring m_id;
    ConversationItem ^m_conversation;
    PhoneCommon::BlockMenu m_blockMenu;
    Platform::Collections::Vector<Object ^> ^m_messages;
    Windows::UI::Xaml::Controls::MenuFlyout ^m_numbers; // of the button next to the name
    std::wstring m_line;
    std::wstring m_draft; // id of the draft that is in the box
    bool m_loading = false;
    bool m_all = false; // there are no older ones
    bool m_active = false;
    bool m_selecting = false;
    bool m_sending = false;
    Carrier ^m_carrier;
    WUX::DispatcherTimer ^m_typing; // runs while the others see that the user types
    std::wstring m_typed;
    long long m_told = 0;
    long long m_newsTime = 0; // when the user joined or left the group
    bool m_left = false;

    void
    TellTyping(bool typing);
    void
    ShowTyping();
    bool
    Shows(Message const &message); // false: there is nothing to see of it
    long long
    Unanswered(); // when the last message without an answer of the other phone was sent

    Task<void>
    Load(std::wstring body,
         std::wstring transport,
         std::wstring searchMessageId);
    Task<void>
    LoadOlder();
    Task<void>
    LoadNewer();
    Task<void>
    UpdateMessage(std::wstring id);
    void
    OnChange(Change change,
             std::wstring const &id);
    MessageItem ^
    Find(std::wstring const &id);
    void
    ShowHeader();
    Task<void>
    SwitchNumber();
    void
    PrepareMenu();
    Task<void>
    StartCall(bool video);
    void
    Select(bool on);
    void
    UpdateCommands();
    void
    UpdateCompose();
    Message
    Compose();
    Task<void>
    Send();
    Task<void>
    KeepDraft();
    void
    MarkRead();
    void
    Command(MessageItem ^item,
            wchar_t const *what);
    Task<void>
    DeleteMessages(std::vector<MessageItem ^> items);
    void
    OnWindow(Object ^sender,
             Windows::UI::Core::WindowActivatedEventArgs ^args);
    WF::EventRegistrationToken m_window{};
};

ref class ComposePage sealed : PageBase
{
  internal:
    ComposePage();
    bool
    GoBack() override;

  protected:
    virtual void
    OnNavigatedTo(NavigationEventArgs ^args) override;
    virtual void
    OnNavigatedFrom(NavigationEventArgs ^args) override;

  private:
    ReplyBox ^m_box;
    People::ContactAutoSuggestControl ^m_people;
    LineSwitcher ^m_lines;
    std::wstring m_draft;
    bool m_sending = false;
    bool m_done = false;
    Carrier ^m_carrier;

    Message
    Compose();
    void
    Update();
    Task<void>
    Send();
    Task<void>
    Leave();
};

ref class LinkTilesPage sealed : PageBase
{
  internal:
    LinkTilesPage();

  private:
    bool m_link; // what the button does
    Task<void>
    Change();
};

ref class SettingsPage sealed : PageBase
{
  internal:
    SettingsPage();
};

ref class MessageDetailsPage sealed : PageBase
{
  internal:
    MessageDetailsPage();

  protected:
    virtual void
    OnNavigatedTo(NavigationEventArgs ^args) override;
};

ref class GroupPage sealed : PageBase
{
  internal:
    GroupPage();
    WUXM::IComponentConnector ^
    Template(int id,
             Object ^target) override;

  protected:
    virtual void
    OnNavigatedTo(NavigationEventArgs ^args) override;
};

ref class ContactAddressesPage sealed : PageBase
{
  internal:
    ContactAddressesPage();
    WUXM::IComponentConnector ^
    Template(int id,
             Object ^target) override;

  protected:
    virtual void
    OnNavigatedTo(NavigationEventArgs ^args) override;

  private:
    std::function<void(std::wstring)> m_chosen;
};

//
// The window: the conversations on the left and what was chosen on the right, or one of them.
//
ref class SplitViewHost sealed : PageBase
{
  internal:
    SplitViewHost();
    void
    ShowList();
    void
    ShowDetail(wchar_t const *page,
               Object ^parameter,
               bool fresh); // fresh: nothing to go back to
    void
    ShowMaster(wchar_t const *page,
               Object ^parameter);
    void
    ShowOver(ContentItem ^item);
    bool
    Back();
    void
    CloseDetail();
    bool
    IsWide();

  private:
    WUXC::Frame ^m_master;
    WUXC::Frame ^m_detail;
    WUX::UIElement ^m_over;
    bool m_open = false; // the right side has something
    void
    Update();
    void
    OnKey(Object ^sender,
          WUX::Input::KeyRoutedEventArgs ^args);
};
} // namespace Views

//
// How a message is sent: with what the user chose and what Windows says about it.
//
std::wstring
ComposeStatus(Message const &message);
Task<bool>
CheckMessage(Message message); // tells the user what is wrong with it
Task<bool>
WarnGroup(Message message); // false: the user does not want it
bool
IsMms(Message const &message);
void
ShowError(Message const &message);
NewMessage
Forward(std::vector<MessageItem ^> const &items);
} // namespace Microsoft::Apps::Messaging
