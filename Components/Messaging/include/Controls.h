/*++

Module Name:

    Controls.h

Abstract:

    The controls that the pages name.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Model.h"
#include "BlockMenu.h"
#include "PrivacyRoute.h"
#include "ViewParts.h"

namespace Microsoft::Apps::Messaging
{
//
// A control whose layout is one of the compiled pages. The ids are the connection ids in the page;
// parts with a name can also be found by it.
//
ref class ControlBase : WUXC::UserControl, WUXM::IComponentConnector, WUXM::IComponentConnector2
{
  public:
    virtual void
    Connect(int id,
            Object ^target)
    {
        p.all[id] = target;
        OnPart(id, target);
    }

    virtual WUXM::IComponentConnector ^
    GetBindingConnector(int id,
                        Object ^target)
    {
        return Template(id, target);
    }

  internal:
    ControlBase()
    {
    }

    Parts p;

    virtual void
    OnPart(int,
           Object ^)
    {
    }

    virtual WUXM::IComponentConnector ^
    Template(int,
             Object ^)
    {
        return nullptr;
    }
};

ref class PageBase : WUXC::Page, WUXM::IComponentConnector, WUXM::IComponentConnector2
{
  public:
    virtual void
    Connect(int id,
            Object ^target)
    {
        p.all[id] = target;
        OnPart(id, target);
    }

    virtual WUXM::IComponentConnector ^
    GetBindingConnector(int id,
                        Object ^target)
    {
        return Template(id, target);
    }

  internal:
    PageBase()
    {
    }

    Parts p;

    virtual void
    OnPart(int,
           Object ^)
    {
    }

    virtual WUXM::IComponentConnector ^
    Template(int,
             Object ^)
    {
        return nullptr;
    }

    //
    // True: the page used the button for itself, for example to end a selection.
    //
    virtual bool
    GoBack()
    {
        return false;
    }

    virtual bool
    OnShortcut(Windows::System::VirtualKey, // with Ctrl
               bool)
    {
        return false;
    }
};

ref class ErrorPage sealed : PageBase
{
  internal:
    ErrorPage(Privacy::ErrorType error);
};

// clang-format off
#define SIMPLE_CONTROL(Name, Base)                                                                 \
    ref class Name sealed : Base                                                                   \
    {                                                                                              \
      internal:                                                                                    \
        Name()                                                                                     \
        {                                                                                          \
        }                                                                                          \
    }

// clang-format on

} // namespace Microsoft::Apps::Messaging

//
// XAML compares the names of the classes with the ones in the styles, so these two parts have the
// namespaces of the original.
//
namespace Microsoft::UI::Xaml::Controls
{
using namespace Microsoft::Apps::Messaging;

ref class PersonPicture sealed : WUXC::Control
{
  internal:
    PersonPicture();
    static property WUX::DependencyProperty ^ContactProperty
    {
        WUX::DependencyProperty ^get();
    }
    void
    Show(Contact ^contact);
    void
    ShowGroup();

  protected:
    virtual void
    OnApplyTemplate() override;

  private:
    Contact ^m_contact;
    bool m_group = false;
    int m_version = 0;
    void
    Update();
    Task<void>
    LoadPicture();
    void
    OnSize(Object ^sender,
           WUX::SizeChangedEventArgs ^args);
};
} // namespace Microsoft::UI::Xaml::Controls

namespace Microsoft::Apps::Messaging
{
namespace Controls
{
using WUX::RoutedEventArgs;

//
// The original gives these their own names for its tests.
//
SIMPLE_CONTROL(AutomatableGrid,
               WUXC::Grid);
SIMPLE_CONTROL(AutomatableItemsControl,
               WUXC::ItemsControl);
SIMPLE_CONTROL(AutomatableStackPanel,
               WUXC::StackPanel);
SIMPLE_CONTROL(AutomatableListView,
               WUXC::ListView);
SIMPLE_CONTROL(ConversationListHeader,
               WUXC::ContentControl);

using Microsoft::UI::Xaml::Controls::PersonPicture;

//
// Converters of the pages.
//
ref class BooleanToVisibilityConverter sealed : WUXD::IValueConverter
{
  internal:
    BooleanToVisibilityConverter()
    {
    }

  public:
    virtual Object ^
    Convert(Object ^value,
            WUXI::TypeName,
            Object ^parameter,
            String ^);
    virtual Object ^
    ConvertBack(Object ^value,
                WUXI::TypeName,
                Object ^,
                String ^);
};

ref class ObjectToVisibilityConverter sealed : WUXD::IValueConverter
{
  internal:
    ObjectToVisibilityConverter()
    {
    }

  public:
    virtual Object ^
    Convert(Object ^value,
            WUXI::TypeName,
            Object ^parameter,
            String ^);
    virtual Object ^
    ConvertBack(Object ^value,
                WUXI::TypeName,
                Object ^,
                String ^);
};

ref class BooleanInverter sealed : WUXD::IValueConverter
{
  internal:
    BooleanInverter()
    {
    }

  public:
    virtual Object ^
    Convert(Object ^value,
            WUXI::TypeName,
            Object ^,
            String ^);
    virtual Object ^
    ConvertBack(Object ^value,
                WUXI::TypeName,
                Object ^,
                String ^);
};

//
// Converters whose results the app sets itself.
//
ref class PassConverter sealed : WUXD::IValueConverter
{
  internal:
    PassConverter()
    {
    }

  public:
    virtual Object ^
    Convert(Object ^value,
            WUXI::TypeName,
            Object ^,
            String ^)
    {
        return value;
    }

    virtual Object ^
    ConvertBack(Object ^value,
                WUXI::TypeName,
                Object ^,
                String ^)
    {
        return value;
    }
};

//
// The colour of the text of a message that came in or, with the parameter "not", was sent.
//
ref class DirectionToColorConverter sealed : WUXD::IValueConverter
{
  internal:
    DirectionToColorConverter()
    {
    }

  public:
    virtual Object ^
    Convert(Object ^value,
            WUXI::TypeName,
            Object ^parameter,
            String ^);

    virtual Object ^
    ConvertBack(Object ^value,
                WUXI::TypeName,
                Object ^,
                String ^)
    {
        return value;
    }
};

// clang-format off
ref class AttachedText sealed
{
  public:
    static property WUX::DependencyProperty ^HasRichTextProperty
    {
        WUX::DependencyProperty ^get();
    }
};

// clang-format on

//
// Text with links for dates, places, web and mail addresses and phone numbers. time is the one of
// the message, 0 is now.
//
void
FillText(WUXC::RichTextBlock ^block,
         std::wstring const &from,
         long long time,
         WUX::Media::Brush ^foreground);

ref class ConversationList sealed : ControlBase
{
  internal:
    ConversationList();
    WUXC::ListView ^list;
    std::function<void()> selectionChanged;
    void
    Delete(std::vector<ConversationItem ^> items);
    void
    CancelBlock()
    {
        m_blockMenu.Cancel();
    }

  internal:
    void
    OnPart(int id,
           Object ^target) override;

  private:
    std::vector<std::wstring> m_deleted;
    WUX::DispatcherTimer ^m_timer;
    ConversationItem ^m_menuItem;
    PhoneCommon::BlockMenu m_blockMenu;
    void
    Prepare(Entry ^entry);
    static void
    Show(Entry ^entry);
    void
    OnItemClick(Object ^sender,
                WUXC::ItemClickEventArgs ^args);
    void
    OnContext(WUX::UIElement ^sender,
              WUX::Input::ContextRequestedEventArgs ^args);
    void
    ShowUndo();
    void
    EndUndo(bool undo);
    Task<void>
    ToggleMute(ConversationItem ^item);
    Task<void>
    ShowMenu(ConversationItem ^item,
             WUX::FrameworkElement ^at,
             WF::Point point);
};

Task<void>
RequestBlock(Recipient ^person,
             bool block); // Windows asks, the app reports a launch failure

ref class ChatHeader sealed : ControlBase
{
  internal:
    ChatHeader();
    void
    Show(Recipients const &people,
         std::wstring const &subject);
    WUXC::MenuFlyout ^menu;
    std::function<void()> beforeMenu;

  private:
    Recipients m_people;
    std::wstring m_subject;
    void
    OnMore(Object ^sender,
           RoutedEventArgs ^args);
    void
    OnTitle(Object ^sender,
            RoutedEventArgs ^args);
};

ref class LineChoice sealed : Bindable
{
  internal:
    LineChoice(Line const &from) : line(from)
    {
    }

    Line line;
    std::vector<Property> const &
    Properties() override;

    String ^
    Representation() override;
};

ref class LineSwitcher sealed : ControlBase
{
  internal:
    LineSwitcher();
    void
    Fill(std::wstring const &selected);
    std::wstring
    Selected();
    std::function<void()> changed;

  private:
    bool m_filling = false;
    void
    OnSelection(Object ^sender,
                WUXC::SelectionChangedEventArgs ^args);
};

//
// Chooses the template by what a content is. The keys that the page gives are the ones of
// ContentItem::TemplateName.
//
ref class ContentSelector sealed : WUXC::DataTemplateSelector
{
  internal:
    ContentSelector()
    {
    }

    Platform::WeakReference owner;
    String ^key;

  protected:
    WUX::DataTemplate ^
    SelectTemplateCore(Object ^item,
                       WUX::DependencyObject ^container) override;
    WUX::DataTemplate ^
    SelectTemplateCore(Object ^item) override;
};

ref class ContentList sealed : ControlBase
{
  internal:
    ContentList();
    std::function<void(ContentItem ^)> remove; // set for a message that is being written
    std::function<void(ContentItem ^, wchar_t const *)> command; // of a message in the list
    WUX::Media::Brush ^textBrush;
    WUXC::TextBox ^box;
    std::function<void(WUXC::TextBox ^)> boxMade;
    void
    Show(WFC::IVector<Object ^> ^items);

  internal:
    WUXM::IComponentConnector ^
    Template(int id,
             Object ^target) override;
    void
    OnPart(int id,
           Object ^target) override;

  private:
    void
    ShowItem(ItemView ^view,
             int root);
    void
    Clicked(ItemView ^view,
            int root);
    void
    OnMenu(Object ^sender,
           Object ^args);
    void
    OnMenuItem(Object ^sender,
               RoutedEventArgs ^args);
    Platform::WeakReference m_menuItem;
};

SIMPLE_CONTROL(ContentTextBox,
               WUXC::TextBox);

ref class AnimatedImageControl : ControlBase
{
  internal:
    AnimatedImageControl()
    {
    }
};

ref class AnimatedImage sealed : AnimatedImageControl
{
  internal:
    AnimatedImage();
    void
    Show(WUX::Media::ImageSource ^image);

  private:
    void
    OnPlay(Object ^sender,
           RoutedEventArgs ^args);
};

ref class ManagedMediaElement sealed : ControlBase
{
  internal:
    ManagedMediaElement();
    WUXC::MediaElement ^element;
    Task<void>
    Open(WSS::IRandomAccessStreamReference ^from,
         bool play);
};

ref class MediaPlayer sealed : ControlBase
{
  internal:
    MediaPlayer();
};

ref class InlineVideoViewer sealed : ControlBase
{
  internal:
    InlineVideoViewer();
    ContentItem ^item;
    void
    Show(ContentItem ^of);

  private:
    void
    OnClick(Object ^sender,
            RoutedEventArgs ^args);
    Task<void>
    LoadFrame();
};

ref class InlineAudioPlayer sealed : ControlBase
{
  internal:
    InlineAudioPlayer();
    ContentItem ^item;

  private:
    WUX::DispatcherTimer ^m_timer;
    void
    Update();
    void
    Toggle();
};

ref class RemoteImageViewer sealed : ControlBase
{
  internal:
    RemoteImageViewer();
};

ref class MojiMessageViewer sealed : ControlBase
{
  internal:
    MojiMessageViewer();
};

ref class MojiPreview sealed : ControlBase
{
  internal:
    MojiPreview();

    int playerSize = -1;
};

ref class MojiPlayer sealed : ControlBase
{
  internal:
    MojiPlayer();

    WUX::Media::SolidColorBrush ^
    BackgroundColor();

    void
    SetBackgroundColor(WUX::Media::SolidColorBrush ^brush);

    void
    OnPart(int id,
           Object ^target) override;

  private:
    WUX::Media::SolidColorBrush ^m_background;
};

ref class MessageList sealed : ControlBase
{
  internal:
    MessageList();
    WUXC::ListView ^list;
    std::function<void()> selectionChanged;
    std::function<void()> wantOlder;
    std::function<void(MessageItem ^, wchar_t const *)> command;
    void
    Show(WFC::IVector<Object ^> ^items);
    void
    Select(bool on);
    std::vector<MessageItem ^>
    Selected();
    void
    ScrollTo(MessageItem ^item);

  internal:
    void
    OnPart(int id,
           Object ^target) override;
    WUXM::IComponentConnector ^
    Template(int id,
             Object ^target) override;

  private:
    WUXC::ScrollViewer ^m_scroller;
    void
    ShowItem(Entry ^entry);
    void
    ShowTransfer(Entry ^entry,
                 WUX::Media::Brush ^textBrush);
    void
    OnContext(WUX::UIElement ^sender,
              WUX::Input::ContextRequestedEventArgs ^args);
    void
    OnWheel(Object ^sender,
            WUX::Input::PointerRoutedEventArgs ^args);
    void
    OnKey(Object ^sender,
          WUX::Input::KeyRoutedEventArgs ^args);
    void
    OnLoaded(Object ^sender,
             RoutedEventArgs ^args);
    void
    ShowMenu(MessageItem ^item,
             WUX::FrameworkElement ^at,
             WF::Point point);
};

ref class PickerEntry sealed : Bindable
{
  internal:
    PickerEntry(std::wstring const &with,
                String ^described)
        : text(with),
          name(described)
    {
    }

    std::wstring text;
    String ^name;
    std::vector<Property> const &
    Properties() override;

    String ^
    Representation() override
    {
        return name;
    }
};

ref class PickerTone sealed : Bindable
{
  internal:
    PickerTone(int which) : index(which)
    {
    }

    int index;
    std::vector<Property> const &
    Properties() override;
    String ^
    Representation() override;
};

//
// A page of the picker, by its place in EmojiGroups().
//
ref class PickerGroup sealed : Bindable
{
  internal:
    PickerGroup(int place) : index(place)
    {
    }

    int index;
};

ref class PickerItem sealed : ControlBase
{
  internal:
    PickerItem();
    static property WUX::DependencyProperty ^ViewModelProperty
    {
        WUX::DependencyProperty ^get();
    }
};

ref class EmoticonPicker sealed : ControlBase
{
  internal:
    EmoticonPicker();
    std::function<void(std::wstring const &)> chosen;
    std::function<void()> backspace;
    void
    Open();

    WUXM::IComponentConnector ^
    Template(int id,
             Object ^target) override;

  private:
    bool m_made = false;
    std::vector<Platform::WeakReference> m_grids; // one for each group
    int m_tone = 0;
    ItemView ^m_people;

    void
    MakeTones();
    void
    OpenTones(bool open);
    void
    EnableTones(bool enabled);
    void
    ShowGroup(ItemView ^view);
    void
    FitGroups();
    void
    ShowSelected();
    void
    Choose(PickerEntry ^entry);
    void
    Remember(std::wstring const &emoji);
};

ref class VoiceState sealed : Bindable
{
  internal:
    double maximum = 60;
    double current = 0;
    std::vector<Property> const &
    Properties() override;
};

ref class VoiceNoteRecorder sealed : ControlBase
{
  internal:
    VoiceNoteRecorder();
    std::function<void(Windows::Storage::StorageFile ^)> done; // null: it did not work
    Task<void>
    Record(double seconds);
    void
    Stop();

    bool
    IsRecording()
    {
        return m_capture.Get() != nullptr;
    }

  private:
    VoiceState ^m_state;
    Platform::Agile<Windows::Media::Capture::MediaCapture> m_capture;
    Windows::Storage::StorageFile ^m_file;
    WUX::DispatcherTimer ^m_timer;
    long long m_began = 0;
    Task<void>
    Finish();
};

ref class ReplyBox sealed : ControlBase
{
  internal:
    ReplyBox();
    std::function<void()> changed;
    std::function<void()> send;
    std::function<void(bool sms)> choose; // the user wants SMS or the chat service
    std::wstring line;                    // for the size of attachments
    bool chat = false;                    // the chat service carries it

    std::wstring
    Text();
    void
    SetText(std::wstring const &text);
    std::vector<Attachment>
    Attachments();
    void
    Add(Attachment const &attachment);
    void
    Add(Place const &place);
    void
    Clear();
    bool
    IsEmpty();

    bool
    IsBusy()
    {
        return m_busy > 0;
    }

    void
    SetStatus(std::wstring const &text);
    void
    AllowSend(bool allow);
    void
    AllowChoice(bool allow); // between the chat service and SMS
    void
    FocusText();
    bool
    ClosePicker(); // false: it was not open
    Task<void>
    AddFile(Windows::Storage::StorageFile ^file);
    Task<void>
    AddShared(Windows::ApplicationModel::DataTransfer::DataPackageView ^data);

  internal:
    void
    OnPart(int id,
           Object ^target) override;

  private:
    void
    StyleButtons(bool light);
    Platform::Collections::Vector<Object ^> ^m_contents;
    ContentItem ^m_text;
    WUXC::TextBox ^m_box;
    int m_busy = 0;
    bool m_allowed = false;
    WUXC::Primitives::FlyoutBase ^m_choice;
    bool m_choiceReady = false;

    void
    Update();
    void
    MakeAttachMenu();
    Task<void>
    Attach(int what);
    void
    OnBox(WUXC::TextBox ^box);
    void
    OnKey(Object ^sender,
          WUX::Input::KeyRoutedEventArgs ^args);
    void
    OnPaste(Object ^sender,
            WUXC::TextControlPasteEventArgs ^args);
    void
    OnEmoticon(Object ^sender,
               RoutedEventArgs ^args);
    void
    OnSend(Object ^sender,
           RoutedEventArgs ^args);
    void
    Insert(std::wstring const &text);
    Task<void>
    AttachLocation();
    void
    RecordVoice();
    void
    Draw();
};

//
// The XAML name is Recipient. Keep the control distinct from the recipient model.
//
ref class RecipientControl sealed : ControlBase
{
  internal:
    RecipientControl();
};

SIMPLE_CONTROL(RecipientListView,
               WUXC::ListView);
SIMPLE_CONTROL(PhoneNumberListView,
               WUXC::ListView);
SIMPLE_CONTROL(ImmersiveMediaTransportControls,
               WUXC::MediaTransportControls);

//
// The three compiled dialogs share a root type and receive their parts by
// connection id, including the text runs in the line switcher.
//
ref class MessagingContentDialog : WUXC::ContentDialog,
                                   WUXM::IComponentConnector,
                                   WUXM::IComponentConnector2
{
  public:
    virtual void
    Connect(int id,
            Object ^target)
    {
        p.all[id] = target;
    }

    virtual WUXM::IComponentConnector ^
    GetBindingConnector(int,
                        Object ^)
    {
        return nullptr;
    }

  internal:
    MessagingContentDialog();

    Parts p;

  private:
    void
    OnLoading(WUX::FrameworkElement ^sender,
              Object ^args);
};

ref class LimitedCapabilityDialog sealed : MessagingContentDialog
{
  internal:
    LimitedCapabilityDialog();

    static Task<void>
    ShowIfNeeded(Windows::ApplicationModel::Activation::ApplicationExecutionState previous);

    bool
    DoNotShowAgain();
};

struct LineSetupCommand
{
    String ^label;
    WUX::Input::ICommand ^onCommandInvoked;
};

ref class LineSetupDialog sealed : MessagingContentDialog
{
  internal:
    LineSetupDialog(String ^lineName,
                    String ^title,
                    String ^message,
                    LineSetupCommand const &next,
                    LineSetupCommand const *cancel);

  private:
    WUX::Input::ICommand ^m_next;
    WUX::Input::ICommand ^m_cancel;

    void
    OnSizeChanged(Object ^sender,
                  WUX::SizeChangedEventArgs ^args);

    void
    OnNextClick(WUXC::ContentDialog ^sender,
                WUXC::ContentDialogButtonClickEventArgs ^args);

    void
    OnCancelClick(WUXC::ContentDialog ^sender,
                  WUXC::ContentDialogButtonClickEventArgs ^args);
};

//
// A message of the operator about the chat service.
//
ref class RcsEndUserMessagePopup sealed : MessagingContentDialog
{
  internal:
    RcsEndUserMessagePopup(ServiceNotice const &notice);

    static Task<void>
    ShowOne(ServiceNotice notice);
};

//
// The Microsoft account: shows who is signed in and opens the pane of Windows.
//
ref class AccountAppBarButton sealed : WUXC::AppBarButton
{
  internal:
    AccountAppBarButton();

  private:
    void
    OnLoaded(Object ^sender,
             RoutedEventArgs ^args);
    void
    Draw();
};

ref class CloudSyncSettings sealed : ControlBase
{
  internal:
    CloudSyncSettings();

  private:
    bool m_on = false;
    int m_window = 0;
    bool m_reading = false;

    void
    Draw();
    Task<void>
    Read();
    Task<void>
    SetOn();
    Task<void>
    SetWindow();
};

ref class SearchItemList sealed : ControlBase
{
  internal:
    SearchItemList();
    WUXC::ListView ^list;

  internal:
    void
    OnPart(int id,
           Object ^target) override;
};

ref class AboutControl sealed : ControlBase
{
  internal:
    AboutControl();

  private:
    String ^m_ossSource;

    void
    LoadOssAttributionsLinks();

    void
    OnOssAttributionsClick(Object ^sender,
                           RoutedEventArgs ^args);

    void
    OnSendFeedback(Object ^sender,
                   RoutedEventArgs ^args);
};

ref class ImmersiveContentViewer sealed : ControlBase
{
  internal:
    ImmersiveContentViewer(ContentItem ^of);
    std::function<void()> close;

  private:
    ContentItem ^m_item;
    Task<void>
    Load();
    Task<void>
    OpenOutside();
    Task<void>
    Share();
};

ref class InkControl sealed : ControlBase
{
  internal:
    InkControl();
    std::function<void(Windows::Storage::StorageFile ^)> done; // null: closed

  private:
    Task<void>
    Accept();
};

//
// Files of an attachment.
//
Task<Windows::Storage::StorageFile ^>
ToFile(ContentItem ^item);
Task<void>
SaveAs(ContentItem ^item,
       bool ringtone);
} // namespace Controls

} // namespace Microsoft::Apps::Messaging

//
// The box for recipients. In the original it is a part of the People app.
//
namespace Microsoft::People::AutoSuggest
{
using namespace Microsoft::Apps::Messaging;

ref class SnappedContact sealed : Bindable
{
  internal:
    SnappedContact(std::wstring const &from,
                   Person const &of)
        : number(from),
          person(of)
    {
    }

    std::wstring number; // empty: only a text that is not a number
    std::wstring text;
    Person person;
    bool isSearch = false;
    std::vector<Property> const &
    Properties() override;

    String ^
    Representation() override
    {
        return Str(Name());
    }

    std::wstring
    Name();
};

ref class SnappedContactDataTemplateSelector sealed : WUXC::DataTemplateSelector
{
  internal:
    SnappedContactDataTemplateSelector()
    {
    }

    WUX::DataTemplate ^snapped;
    WUX::DataTemplate ^search;

  protected:
    WUX::DataTemplate ^
    SelectTemplateCore(Object ^item,
                       WUX::DependencyObject ^container) override;
};

ref class SnappedContactControl sealed : WUXC::Control
{
  internal:
    SnappedContactControl();
    void
    Update(bool selected);

  protected:
    virtual void
    OnApplyTemplate() override;
    virtual void
    OnKeyDown(WUX::Input::KeyRoutedEventArgs ^args) override;
};

ref class ContactSearchInputControl sealed : WUXC::Control
{
  internal:
    ContactSearchInputControl();

  protected:
    virtual void
    OnApplyTemplate() override;
};

ref class PickerButtonControl sealed : WUXC::Button
{
  internal:
    PickerButtonControl();
    void
    ShowBoxFocus(bool focused); // the box around it turns white then

  private:
    bool m_boxFocused = false;
    void
    Update();
};

ref class Suggestion sealed : Bindable
{
  internal:
    Suggestion(Person const &of,
               Number const &with)
        : person(of),
          number(with)
    {
    }

    Person person;
    Number number;

    String ^
    Representation() override
    {
        return Str(person.name + L", " + number.number);
    }
};

ref class SuggestionListItemControl sealed : WUXC::Control
{
  internal:
    SuggestionListItemControl();

  protected:
    virtual void
    OnApplyTemplate() override;

  private:
    void
    Update();
};

ref class SuggestionListControl sealed : ControlBase
{
  internal:
    SuggestionListControl();
    std::function<void(Suggestion ^)> chosen;
    void
    Show(std::vector<Suggestion ^> const &suggestions);
    bool
    Move(int by);
    Suggestion ^
    Current();
};

ref class WrapPanel sealed : WUXC::Panel
{
  internal:
    WrapPanel()
    {
    }

  protected:
    virtual WF::Size
    MeasureOverride(WF::Size available) override;
    virtual WF::Size
    ArrangeOverride(WF::Size size) override;
};

ref class ContactAutoSuggestControl sealed : ControlBase
{
  internal:
    ContactAutoSuggestControl();
    static property WUX::DependencyProperty ^MaxInputListHeightProperty
    {
        WUX::DependencyProperty ^get();
    }
    std::function<void()> changed;
    std::vector<std::wstring>
    Numbers();
    bool
    IsValid(); // everything that was typed is a number or a contact
    void
    Add(std::wstring const &number);
    void
    FocusBox();
    WUXC::TextBox ^
    Box();

  internal:
    void
    OnPart(int id,
           Object ^target) override;
    WUXM::IComponentConnector ^
    Template(int id,
             Object ^target) override;

  private:
    Platform::Collections::Vector<Object ^> ^m_items;
    WUXC::TextBox ^m_box;
    int m_version = 0;
    bool m_open = false;

    void
    AddPerson(Person const &person,
              std::wstring const &number);
    bool
    Commit(); // what is in the box
    void
    Remove(unsigned index);
    Task<void>
    Search();
    Task<void>
    Pick();
    void
    Open(bool open);
    void
    OnKey(Object ^sender,
          WUX::Input::KeyRoutedEventArgs ^args);
    void
    UpdateState();
};

ref class ComposeHeader sealed : ControlBase
{
  internal:
    ComposeHeader();
    ContactAutoSuggestControl ^box;

  internal:
    void
    OnPart(int id,
           Object ^target) override;
};
} // namespace Microsoft::People::AutoSuggest

namespace Microsoft::Apps::Messaging
{
namespace People = Microsoft::People::AutoSuggest;
} // namespace Microsoft::Apps::Messaging
