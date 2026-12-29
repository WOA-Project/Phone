/*++

Module Name:

    ViewModels.h

Abstract:

    The view models. Names of classes and properties are those of the original app, because the
    compiled pages use them.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Bindable.h"
#include "BlockMenu.h"
#include "Controls.h"
#include "HistoryState.h"
#include "Phone.h"
#include "Notifications.h"
#include "TileMapping.h"
#include "YellowPage.h"

//
// Classes and members have the names of the original. A Notify in the sources names the same
// properties as there.
//
namespace CallsApp
{
using ObjectList = Platform::Collections::Vector<Object ^>;
using WUX::Input::ICommand;
using Windows::ApplicationModel::Contacts::Contact;
enum class Tab
{
    CallHistory = 0,
    SpeedDial = 1,
    Dialer = 2,
    VisualVoicemail = 3
};

ref class CallsAppViewModel;
CallsAppViewModel ^
App();
IPhone &
Phone();
void
ShowMessage(String ^title,
            std::wstring const &text,
            String ^close);

//
// Where the pages go. The application fills this in.
//
struct Navigation
{
    std::function<void(Tab)> main;
    std::function<void(Object ^)> details;
    std::function<void(Object ^)> chat;
    std::function<void(String ^title, std::function<void(GUID const &)>)> linePicker;
    std::function<void()> linkLines;
    std::function<void(std::wstring const &number, std::wstring const &name)> editBeforeCall;
    std::function<void(String ^argument)> settings;
    std::function<void()> back;
    std::function<void()> close;
};

Navigation &
Go();

ref class ListItem : Bindable
{
  internal:
    ListItem()
    {
    }

    virtual String ^AutomationName()
    {
        return nullptr;
    }

    virtual String ^Representation() override
    {
        return AutomationName();
    }

    property Contact ^PersonContact;
};

//
// BaseCallHistoryItemViewModel and ChangeableCallHistoryItemViewModel. One entry, or several calls
// in a row with the same number and result.
//
ref class CallItem : ListItem
{
  internal:
    CallItem(std::vector<Call> group);
    virtual std::vector<Property> const &
    Properties() override;
    virtual String ^AutomationName() override;
    virtual void
    UpdateTexts();

    Call const &
    First()
    {
        return m_group.front();
    }

    std::vector<Call> const &
    Group()
    {
        return m_group;
    }

    bool
    IsBareCall()
    {
        return First().contactId.empty();
    }

    bool
    IsMissedCall()
    {
        return First().kind == CallKind::Missed || First().kind == CallKind::Suppressed;
    }

    bool
    IsNumberActionable()
    {
        return !First().withheld && !First().number.empty();
    }

    bool
    IsCallerActionable()
    {
        return IsNumberActionable() && First().app.empty();
    }

    Visibility
    MoreDetailsVisibility()
    {
        return ToVisibility(!MoreDetails->IsEmpty());
    }

    Visibility
    AddToSpeedDialVisibility();
    Visibility
    BlockVisibility();
    void
    ReadBlockState();
    String ^BlockText();
    property String ^CallIdentifier;
    property String ^CallDetails;
    property String ^MoreDetails;
    void
    CallBack();
    void
    GoToContactCard();
    property ICommand ^Delete;
    property ICommand ^AddToSpeedDial;
    property ICommand ^ToggleItemBlocked;
    property ICommand ^RemindMe;
    property ICommand ^GoToRealTimeTextChatMessages;
  protected
  private:
    std::vector<Call> m_group;
    String ^TypeText();

  private:
    PhoneCommon::BlockMenu m_blockMenu;
    void OnDelete(Object ^);
    void OnAddToSpeedDial(Object ^);
    void OnToggleItemBlocked(Object ^);
    void OnRemindMe(Object ^);
    void OnChat(Object ^);
};

ref class CallHistoryItem sealed : CallItem
{
  internal:
    CallHistoryItem(std::vector<Call> group);
    virtual std::vector<Property> const &
    Properties() override;
    virtual String ^AutomationName() override;
    String ^CallCount();
    property ICommand ^GoToDetails;

  private:
    void OnGoToDetails(Object ^);
};

ref class FilteredCallItem sealed : CallItem
{
  internal:
    FilteredCallItem(std::vector<Call> group,
                                std::wstring const &filter,
                                bool selecting);
    property RichText ^HighlightedCallIdentifier;
    property bool IsInMultiSelectMode;
};

ref class CallDetailsItem sealed : CallItem
{
  internal:
    CallDetailsItem(Call call);
    virtual std::vector<Property> const &
    Properties() override;
    virtual void
    UpdateTexts() override;
    property String ^CallAttribution;
};

ref class SpeedDialItem sealed : ListItem
{
  internal:
    SpeedDialItem(SpeedDial entry);
    virtual String ^AutomationName() override;
    SpeedDial entry;
    String ^Header();
    String ^SubHeader();
    void
    Call();
};

ref class SmartDialerItem sealed : ListItem
{
  internal:
    SmartDialerItem(Person const &person,
                               Number const &number,
                               RichText ^name,
                               RichText ^digits,
                               bool fromHistory);
    virtual String ^AutomationName() override;
    property RichText ^HighlightedCallIdentifier;
    property RichText ^HighlightedCallerNumber;
    property String ^PhoneDetail;
    property bool IsNumberUsedAsName;
    void
    Call();
    void
    GoToContactCard();

  private:
    Person m_person;
    Number m_number;
};

//
// The original dialer and history footers use different lookup methods.
//
ref class YellowPageViewModel sealed : Bindable
{
  internal:
    YellowPageViewModel(YellowPageMatchType type);
    property String ^Description;
    property bool Visible;
    property bool IsSupported;
    property ICommand ^Search;

    std::function<void()> changed;

    void
    SetInput(std::wstring const &input);

    void
    CheckProvider();

    std::wstring const &
    ProviderFamily()
    {
        return m_preference.provider.family;
    }

  private:
    YellowPageMatchType m_type;
    std::wstring m_input;
    YellowPagePreference m_preference;
    bool m_checked = false;
    bool m_checking = false;
    bool m_available = false;
    bool m_searchPending = false;

    void
    Update();

    void OnSearch(Object ^);
};

ref class TabViewModel : Bindable
{
  internal:
    TabViewModel()
    {
    }

    virtual void
    OnNavigatedTo()
    {
    }

    virtual void
    OnNavigatedFrom()
    {
    }

    virtual bool
    HandleGoBack()
    {
        return false;
    }

    virtual void
    OnPhoneChanged()
    {
    }

    property CallsAppViewModel ^AppViewModel
    {
        CallsAppViewModel ^get()
        {
            return App();
        }
    }
};

enum class SelectAllState
{
    SelectAllInvoked,
    SelectAllDismissed,
    SelectAllInvokedButItemUnselected,
    SelectAllNotInvoked
};

ref class CallHistoryViewModel sealed : TabViewModel
{
  internal:
    CallHistoryViewModel();
    virtual std::vector<Property> const &
    Properties() override;
    virtual void
    OnNavigatedTo() override;
    virtual void
    OnNavigatedFrom() override;
    virtual bool
    HandleGoBack() override;
    virtual void
    OnPhoneChanged() override;
    property ObjectList ^List
    {
        ObjectList ^get()
        {
            return m_filtering || m_selecting ? m_filtered : m_list;
        }
    }

    bool
    IsCallHistoryListEmpty()
    {
        return List->Size == 0;
    }

    bool
    ShouldShowNonCellularEmptyListPrompt();

    bool
    ShouldShowEmptyListText()
    {
        return IsCallHistoryListEmpty() && !ShouldShowNonCellularEmptyListPrompt();
    }

    String ^EmptyListText();

    bool
    ShouldShowSearchInContactsApp()
    {
        return GetHistoryCommands(m_filtering, m_selecting, IsCallHistoryListEmpty()).searchContacts;
    }

    bool
    ShouldShowBackButton()
    {
        return m_filtering;
    }

    bool
    ShouldShowSelectAllCalls()
    {
        return m_selected.size() < m_filtered->Size;
    }

    bool
    IsSearchAvailable()
    {
        return GetHistoryCommands(m_filtering, m_selecting, IsCallHistoryListEmpty()).search;
    }

    bool
    CanDeleteSelectedItems()
    {
        return m_selecting && !m_selected.empty();
    }

    bool
    MultiSelectAvailability()
    {
        return GetHistoryCommands(m_filtering, m_selecting, IsCallHistoryListEmpty()).select;
    }

    WUXC::ListViewSelectionMode
    ListSelectionMode()
    {
        return m_selecting ? WUXC::ListViewSelectionMode::Multiple
                           : WUXC::ListViewSelectionMode::None;
    }

    bool
    FilteringOn()
    {
        return m_filtering;
    }

    void
    SetFilteringOn(bool on);

    bool
    IsInSelectionMode()
    {
        return m_selecting;
    }

    void
    SetIsInSelectionMode(bool on);

    String ^Filter()
    {
        return Str(m_filter);
    }

    void SetFilter(String ^filter);
    void SetSelection(WFC::IVector<Object ^> ^selection);
    std::function<void()> selectAll, unselectAll, resetPosition;
    int
    UnseenMissedCallCount();
    property YellowPageViewModel ^YellowPageVM;
    property DelegateCommand ^DeleteSelectedItems;
    property ICommand ^SearchInContactsApp;
    property ICommand ^SelectAllCallHistoryItems;
    property ICommand ^UnselectAllCallHistoryItems;
    property ICommand ^CancelSelectionMode;
    property ICommand ^Search;
    property ICommand ^SelectCalls;
    property ICommand ^LaunchBlockedCallsApp;
    property ICommand ^LaunchRecordedCallsApp;

  private:
    ObjectList ^m_list;
    ObjectList ^m_filtered;
    bool m_filtering = false, m_selecting = false, m_active = false;
    std::wstring m_filter;
    std::vector<Object ^> m_selected;
    void
    Fill();
    void
    FillFiltered();
    void
    DeleteSelected();
    void OnDeleteSelectedItems(Object ^);

    bool
    CanDelete(Object ^)
    {
        return CanDeleteSelectedItems();
    }

    void OnSearchInContactsApp(Object ^);

    void
    OnSelectAll(Object ^)
    {
        if (selectAll)
        {
            selectAll();
        }
    }

    void
    OnUnselectAll(Object ^)
    {
        if (unselectAll)
        {
            unselectAll();
        }
    }

    void
    OnCancel(Object ^)
    {
        SetIsInSelectionMode(false);
    }

    void
    OnSearch(Object ^)
    {
        SetFilteringOn(true);
    }

    void
    OnSelect(Object ^)
    {
        SetIsInSelectionMode(true);
    }

    void
    OnBlockedCalls(Object ^)
    {
        Phone().ShowBlockedCalls();
    }

    void OnRecordedCalls(Object ^);
};

ref class FavoritesViewModel sealed : TabViewModel
{
  internal:
    FavoritesViewModel();
    virtual std::vector<Property> const &
    Properties() override;
    virtual void
    OnPhoneChanged() override;
    property ObjectList ^List;

    bool
    ListEmpty()
    {
        return List->Size == 0;
    }

    void
    Add(SpeedDial const &entry);
    void
    Save();
    property ICommand ^InvokeContactChooser;
    property ICommand ^DeleteItem;

  private:
    void OnInvokeContactChooser(Object ^);
    void OnDeleteItem(Object ^item);
};

ref class SmartDialerViewModel sealed : Bindable
{
  internal:
    SmartDialerViewModel();
    void
    SetFilter(std::wstring const &filter);
    void
    Reload();
    property ObjectList ^List;

    bool
    ListEmpty()
    {
        return List->Size == 0;
    }

  private:
    std::wstring m_filter;
};

ref class DialerPageViewModel sealed : TabViewModel
{
  internal:
    DialerPageViewModel();
    virtual std::vector<Property> const &
    Properties() override;
    virtual void
    OnNavigatedTo() override;
    virtual void
    OnNavigatedFrom() override;
    virtual bool
    HandleGoBack() override;
    virtual void
    OnPhoneChanged() override;
    property SmartDialerViewModel ^SmartDialerVM;
    property YellowPageViewModel ^YellowPageVM;

    String ^FormattedDialString()
    {
        return Str(m_formatted);
    }

    std::wstring const &
    Number()
    {
        return m_number;
    }

    void
    SetNumber(std::wstring const &number);
    unsigned
    FormattedCursorPosition();
    void
    SetFormattedCursorPosition(unsigned position);

    bool
    ShouldShowAccumulatorText()
    {
        return !m_number.empty();
    }

    bool
    ShouldNarrateAccumulatorChange()
    {
        return m_narrate;
    }

    bool
    IsPromptTextVisible();

    bool
    InCompactState()
    {
        return m_compact;
    }

    WUX::Input::ManipulationModes
    KeypadManipulationMode()
    {
        return m_compact ? WUX::Input::ManipulationModes::None
                         : WUX::Input::ManipulationModes::System;
    }

    std::function<void()> hideKeypad;
    property DelegateCommand ^ProcessDialedKey;
    property DelegateCommand ^ProcessHeldKey;
    property DelegateCommand ^ProcessBackspace;
    property DelegateCommand ^ProcessStringAppend;
    property DelegateCommand ^ClearAccumulator;
    property DelegateCommand ^DialAccumulator;
    property DelegateCommand ^DialRealTimeTextAccumulator;
    property DelegateCommand ^SaveContact;

  private:
    std::wstring m_number, m_formatted;
    size_t m_cursor = 0; // in m_number
    bool m_narrate = false, m_compact = false, m_active = false;

    std::wstring m_pasteNumber;
    unsigned long long m_clipboardRequest = 0;

    void
    Changed();

    void
    SetCompact(bool on);

    void
    SetPasteNumber(std::wstring const &number);

    void
    CheckClipboard();

    void
    Dial(bool rtt);

    bool
    HasNumber(Object ^)
    {
        return !m_number.empty();
    }

    bool
    CanPaste(Object ^)
    {
        return m_active && m_number.empty() && !m_pasteNumber.empty();
    }

    void OnDialedKey(Object ^key);
    void OnHeldKey(Object ^key);
    void OnBackspace(Object ^);
    void OnPaste(Object ^);
    void OnClear(Object ^);

    void
    OnDial(Object ^)
    {
        Dial(false);
    }

    void
    OnDialRtt(Object ^)
    {
        Dial(true);
    }

    void OnSaveContact(Object ^);

    void
    OnClipboardChanged(Object ^,
                       Object ^)
    {
        CheckClipboard();
    }
};

ref class VisualVoicemailViewModel;

ref class VoicemailItem sealed : ListItem
{
  internal:
    VoicemailItem(Voicemail message,
                             VisualVoicemailViewModel ^owner);
    virtual std::vector<Property> const &
    Properties() override;
    virtual String ^AutomationName() override;
    property ICommand ^AddToSpeedDial
    {
        ICommand ^get();
    }
    Voicemail message;

    bool
    IsUnknownCaller()
    {
        return message.contactId.empty();
    }

    property String ^VoiceMailIdentifier;
    property String ^VoiceMailDetails;
    property String ^MoreDetails;
    String ^RemainingPlaybackTime();
    double
    SliderPosition();
    property bool IsPlaying;
    property bool IsSelected;
    void
    SetPlaying(bool on);
    void
    SetSelected(bool on);
    void
    SetHeard();
    void
    Fetch(std::function<void(std::wstring file)> ready);
    void
    CleanUp();
    void
    SetPosition(long long position,
                long long total);
    long long position = 0, total = 0;
    void
    Call();
    void
    GoToContactCard();
    property ICommand ^Delete;
    property ICommand ^Share;

  private:
    Platform::WeakReference m_owner;
    void OnDelete(Object ^);
    void OnShare(Object ^);
    void OnAddToSpeedDial(Object ^);
    void OnDataRequested(Windows::ApplicationModel::DataTransfer::DataTransferManager ^,
                         Windows::ApplicationModel::DataTransfer::DataRequestedEventArgs ^args);
    WF::EventRegistrationToken m_sharing{};
    std::wstring m_file; // from Fetch until CleanUp
    GUID m_line{};
};

ref class VisualVoicemailViewModel sealed : TabViewModel
{
  internal:
    VisualVoicemailViewModel();
    virtual std::vector<Property> const &
    Properties() override;
    virtual void
    OnNavigatedTo() override;
    virtual void
    OnNavigatedFrom() override;
    virtual bool
    HandleGoBack() override;
    virtual void
    OnPhoneChanged() override;
    property ObjectList ^List;
    std::wstring shown; // id of the open message

    bool
    IsListEmpty()
    {
        return List->Size == 0;
    }

    String ^EmptyListText();
    bool
    ShowDialVoicemailOption();

    bool
    IsInSelectionMode()
    {
        return m_selecting;
    }

    void
    SetIsInSelectionMode(bool on);

    WUXC::ListViewSelectionMode
    ListSelectionMode()
    {
        return m_selecting ? WUXC::ListViewSelectionMode::Multiple
                           : WUXC::ListViewSelectionMode::Single;
    }

    bool
    DeleteSelectedVoicemailsAvailability()
    {
        return m_selecting && !m_selected.empty();
    }

    bool
    MultiSelectAvailability()
    {
        return !m_selecting && List->Size != 0;
    }

    void SetSelection(WFC::IVector<Object ^> ^selection);
    bool
    HasUnseenVoicemail();
    int
    UnheardVoicemailCount();
    void DeleteMessage(VoicemailItem ^item);
    void SetHeard(VoicemailItem ^item);
    bool
    IsPasswordSetupPopupVisible();
    bool passwordRefused = false, m_passwordAsked = false;
    void SavePassword(String ^password);
    std::function<void()> stopPlaying;
    property ICommand ^DialVoicemail;
    property DelegateCommand ^DeleteSelectedVoicemails;
    property ICommand ^DeleteAll;
    property ICommand ^SelectVoicemails;
    property ICommand ^CancelSelectionMode;

  private:
    bool m_selecting = false, m_passwordSent = false, m_passwordNeeded = false,
         m_wizardShown = false;
    std::vector<Object ^> m_selected;
    void
    OpenWizard();
    void OnDeleteSelected(Object ^);

    bool
    CanDelete(Object ^)
    {
        return DeleteSelectedVoicemailsAvailability();
    }

    void OnDeleteAll(Object ^);

    void
    OnSelect(Object ^)
    {
        SetIsInSelectionMode(true);
    }

    void
    OnCancel(Object ^)
    {
        SetIsInSelectionMode(false);
    }
};

ref class CallsAppViewModel sealed : Bindable
{
  internal:
    CallsAppViewModel();
    concurrency::task<void>
    Start();
    virtual std::vector<Property> const &
    Properties() override;
    std::function<void()> phoneChanged;

    Contact ^FindContact(std::wstring const &id,
                          std::wstring const &name);
    Line const *
    FindLine(GUID const &id);

    std::vector<Line> const &
    Lines()
    {
        return m_lines;
    }

    std::vector<Line>
    DialLines();

    bool
    HasMultipleLines()
    {
        return DialLines().size() > 1;
    }

    bool
    DoesCellularLineExist();

    bool
    DoesLineSupportingDialExist()
    {
        return !DialLines().empty();
    }

    GUID
    OutgoingPhoneLineId();
    void
    SetOutgoingPhoneLineId(GUID const &id);
    GUID
    ListsPhoneLineId(); // empty: the calls of all lines
    bool
    IsInLinkedTileMode();
    void
    SetLinked(bool linked);
    void
    SetLaunchSource(GUID const &id,
                    String ^tileId);

    bool
    CallHistoryShowsApplicationEntries()
    {
        return m_showApplicationEntries;
    }

    String ^CallHistoryBrandingText();
    String ^DialerBrandingText();
    Windows::UI::Color
    DisplayColor();
    unsigned
    VoicemailCount();
    bool
    VoicemailCountVisibility();

    bool
    ShouldShowVoicemailButton()
    {
        return DoesCellularLineExist();
    }

    bool
    IsVisualVoicemailEnabled();
    bool
    IsRealTimeTextCallingEnabled();
    bool
    IsRealTimeTextCallingAutomaticEnabled();
    bool
    IsCallRecordingEnabled();

    bool
    IsBlockCallSettingOn()
    {
        return DoesCellularLineExist() && Phone().CanBlock();
    }

    bool
    IsSmartDialerNameMatchEnabled();
    void
    SetSmartDialerNameMatchEnabled(bool on);
    String ^Setting(wchar_t const *name);
    void
    SetSetting(wchar_t const *name,
               String ^value);

    bool
    Dial(std::wstring const &number,
         std::wstring const &name,
         bool video = false,
         bool rtt = false);
    std::function<void(SpeedDial const &)> addToSpeedDial;

    property ICommand ^LaunchLinkLines;
    property ICommand ^LaunchPhonebook;
    property ICommand ^LaunchSettings;
    property ICommand ^LaunchVoicemail;
    property ICommand ^DialVoicemail;

  private:
    std::vector<Line> m_lines;
    GUID m_launchLine{};
    GUID m_tileLine{};
    std::wstring m_launchTile = Tiles::Primary;
    Tiles::Mapping m_tileMapping;
    bool m_mappingLoaded = false;
    bool m_linkChanged = false;
    bool m_showApplicationEntries = true;
    bool m_started = false;

    void
    RefreshTiles();

    void
    OnPhoneChanged();

    void
    OnLaunchLinkLines(Object ^)
    {
        Go().linkLines();
    }

    void OnLaunchPhonebook(Object ^);

    void
    OnLaunchSettings(Object ^)
    {
        Go().settings(L"");
    }

    void OnLaunchVoicemail(Object ^);
    void OnDialVoicemail(Object ^);
    void
    DialVoicemailOf(Line const &line);
};

ref class MainPageViewModel sealed : Bindable
{
  internal:
    MainPageViewModel();
    virtual std::vector<Property> const &
    Properties() override;
    property CallHistoryViewModel ^CallHistoryVM;
    property FavoritesViewModel ^FavoritesVM;
    DialerPageViewModel ^DialerVM();
    VisualVoicemailViewModel ^VisualVoicemailVM();
    TabViewModel ^CurrentTab();

    int
    CurrentTabIndex()
    {
        return m_tab;
    }

    void
    SetCurrentTabIndex(int index);
    String ^MainPageBrandingText();

    bool
    ShouldShowDialer()
    {
        return App()->DoesLineSupportingDialExist();
    }

    int
    UnseenMissedCallCount()
    {
        return CallHistoryVM->UnseenMissedCallCount();
    }

    int
    UnheardVoicemailCount();
    String ^GetPivotAutomationName(Tab tab);
    bool
    HandleGoBack();
    void
    OnPhoneChanged();

  private:
    DialerPageViewModel ^m_dialer;
    VisualVoicemailViewModel ^m_voicemail;
    int m_tab = 0;
};

ref class CallDetailsPageViewModel sealed : Bindable
{
  internal:
    CallDetailsPageViewModel(CallItem ^item);
    property ObjectList ^CallDetailsList;
    property CallItem ^Item;

    String ^CallIdentifier()
    {
        return Item->CallIdentifier;
    }

    String ^CallerLocation()
    {
        return Str(Item->First().location);
    }

    bool
    ContactCardNavigationEnabled()
    {
        return Item->IsCallerActionable();
    }
};

ref class LinePickerItem sealed : ListItem
{
  internal:
    LinePickerItem(Line const &line);
    virtual std::vector<Property> const &
    Properties() override;

    virtual String ^AutomationName() override
    {
        return Description;
    }

    GUID id;
    property String ^Description;
};

ref class LinkLinesPageViewModel sealed : Bindable
{
  internal:
    LinkLinesPageViewModel();
    virtual std::vector<Property> const &
    Properties() override;
    bool linked;
    property ICommand ^ActionButtonInvoked;
    property ICommand ^CancelButtonInvoked;

  private:
    void OnAction(Object ^);

    void
    OnCancel(Object ^)
    {
        Go().back();
    }
};

ref class PromptBeforeCallViewModel sealed : Bindable
{
  internal:
    PromptBeforeCallViewModel(std::wstring const &number,
                                         std::wstring const &name);
    virtual std::vector<Property> const &
    Properties() override;
    std::wstring number, name;
    GUID line;

    bool
    CanCall(Object ^)
    {
        return !number.empty();
    }

    property DelegateCommand ^CallButtonInvoked;
    property ICommand ^CancelButtonInvoked;

  private:
    void OnCall(Object ^);

    void
    OnCancel(Object ^)
    {
        Go().close();
    }
};

/*++

Routine Description:

    Same text and same order as in the lists of the original: what did not change keeps its
    place and its object.

--*/

template <typename Same>
void
UpdateList(ObjectList ^list,
           std::vector<Object ^> const &fresh,
           Same same)
{
    unsigned head = 0;
    while (head < list->Size && head < fresh.size() && same(list->GetAt(head), fresh[head]))
    {
        head++;
    }
    unsigned tail = 0;
    while (tail < list->Size - head && tail < fresh.size() - head &&
           same(list->GetAt(list->Size - 1 - tail), fresh[fresh.size() - 1 - tail]))
    {
        tail++;
    }
    while (list->Size > head + tail)
    {
        list->RemoveAt(head);
    }
    for (unsigned i = head; i + tail < fresh.size(); i++)
    {
        list->InsertAt(i, fresh[i]);
    }
}

//
// The part of a text that was searched for.
//
RichText ^
Highlight(std::wstring const &text,
          std::wstring const &filter);
bool
FindDigits(std::wstring const &number,
           std::wstring const &digits,
           size_t &begin,
           size_t &end);
bool
FindName(std::wstring const &name,
         std::wstring const &digits,
         std::vector<bool> &found);
void
Launch(std::wstring const &uri);
std::wstring
Escape(std::wstring const &text);

} // namespace CallsApp
