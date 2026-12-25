/*++

Module Name:

    Views.h

Abstract:

    The pages. Their layout comes from the compiled pages of the original app; these classes
    connect it.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "ViewModels.h"
#include "VoicePlayer.h"

namespace Microsoft
{
namespace People
{
namespace Controls
{
//
// The picture of the original control, or the initials of the name.
//
ref class PersonPicture sealed : WUXC::Control
{
  internal:
    PersonPicture();
    bool preferSmallImage = false;
    void Show(Windows::ApplicationModel::Contacts::Contact ^contact);

  protected:
    virtual void
    OnApplyTemplate() override;

  private:
    Windows::ApplicationModel::Contacts::Contact ^m_contact;
    int m_version = 0;
    void
    Update();
    void OnSize(Object ^,
                WUX::SizeChangedEventArgs ^args);
};
} // namespace Controls
} // namespace People
} // namespace Microsoft

//
// The code behind the original pages. The ids are the connection ids in the pages.
//
namespace CallsApp
{
namespace People = ::Microsoft::People::Controls;

//
// The elements of a page by connection id.
//
struct Parts
{
    std::map<int, Object ^> all;

    template <typename T> T ^Get(int id)
    {
        auto found = all.find(id);
        return found == all.end() ? nullptr : dynamic_cast<T ^>(found->second);
    }

    void
    Show(int id,
         bool visible)
    {
        if (auto element = Get<WUX::UIElement>(id))
        {
            element->Visibility = ToVisibility(visible);
        }
    }

    void
    Command(int id,
            ICommand ^command)
    {
        if (auto button = Get<WUXC::Primitives::ButtonBase>(id))
        {
            button->Command = command;
        }
    }

    void
    Text(int id,
         String ^text)
    {
        if (auto block = Get<WUXC::TextBlock>(id))
        {
            block->Text = text;
        }
    }

    void
    Enable(int id,
           bool enabled)
    {
        if (auto control = Get<WUXC::Control>(id))
        {
            control->IsEnabled = enabled;
        }
    }
};

//
// Fills one copy of an item template with the item it shows.
//
ref class ItemView sealed : WUXM::IComponentConnector
{
  internal:
    ItemView(WUX::FrameworkElement ^root,
                        std::function<void(ItemView ^)> show,
                        std::function<void(ItemView ^,
                                           int)> clicked);
    std::function<bool(ItemView ^)> beforeMenu; // false: no menu now
    bool ShowMenu(Object ^sender);
    bool
    ShowMenu();

    template <typename T> T ^Get(int id)
    {
        auto found = m_parts.find(id);
        return found == m_parts.end() ? nullptr : found->second.Resolve<T>();
    }

    property Bindable ^Item
    {
        Bindable ^get()
        {
            return m_item;
        }
    }

    void
    Show(int id,
         bool visible)
    {
        if (auto element = Get<WUX::UIElement>(id))
        {
            element->Visibility = ToVisibility(visible);
        }
    }

    void
    Text(int id,
         String ^text)
    {
        if (auto block = Get<WUXC::TextBlock>(id))
        {
            block->Text = text;
        }
    }

  public:
    virtual void
    Connect(int id,
            Object ^target);

  private:
    std::map<int, Platform::WeakReference> m_parts;
    std::function<void(ItemView ^)> m_show;
    std::function<void(ItemView ^, int)> m_clicked;
    Bindable ^m_item;
    String ^m_name;
    void
    Show();
    WF::EventRegistrationToken m_token{};
    void OnDataContextChanged(WUX::FrameworkElement ^sender,
                              WUX::DataContextChangedEventArgs ^args);

    void
    OnPropertyChanged(Object ^,
                      WUXD::PropertyChangedEventArgs ^)
    {
        Show();
    }

    void OnClick(Object ^sender,
                 WUX::RoutedEventArgs ^);
    void OnHolding(Object ^sender,
                   WUX::Input::HoldingRoutedEventArgs ^args);
    void OnRightTapped(Object ^sender,
                       WUX::Input::RightTappedRoutedEventArgs ^args);
};

namespace Controls
{
ref class Keypad sealed : WUXC::UserControl, WUXM::IComponentConnector
{
  internal:
    Keypad();
    void SetCommands(ICommand ^clicked,
                     ICommand ^holding);

  public:
    virtual void
    Connect(int id,
            Object ^target);

  private:
    Parts m_parts;
};

ref class LinePickerDropdown sealed : WUXC::UserControl, WUXM::IComponentConnector
{
  internal:
    LinePickerDropdown();
    static property WUX::DependencyProperty ^SelectedPhoneLineIdProperty
    {
        WUX::DependencyProperty ^get();
    }

  public:
    virtual void
    Connect(int id,
            Object ^target);

  private:
    WUXC::ComboBox ^m_box;
    bool m_filling = false;
    void
    Fill();

    void
    OnLoaded(Object ^,
             WUX::RoutedEventArgs ^)
    {
        Fill();
    }

    void OnSelected(Object ^,
                    WUXC::SelectionChangedEventArgs ^);
};
} // namespace Controls

namespace Common
{
ref class PageBase : WUXC::Page
{
  internal:
    PageBase()
    {
    }

    bool transient = false; // left out when going back

    virtual bool
    HandleGoBack()
    {
        return false;
    }
};
} // namespace Common

namespace Views
{
ref class CallHistoryPanel sealed : WUXC::UserControl,
                                    WUXM::IComponentConnector,
                                    WUXM::IComponentConnector2
{
  internal:
    CallHistoryPanel();

  public:
    virtual void
    Connect(int id,
            Object ^target);
    virtual WUXM::IComponentConnector ^GetBindingConnector(int id,
                                                            Object ^target);

  private:
    Parts m_parts;
    CallHistoryViewModel ^m_model;
    Bindings ^m_bindings;
    Bindings ^m_appBindings;
    void OnDataContext(WUX::FrameworkElement ^,
                       WUX::DataContextChangedEventArgs ^);
    void OnSelection(Object ^,
                     WUXC::SelectionChangedEventArgs ^);
    void
    UpdateCommandBar();
};

ref class FavoritesPanel sealed : WUXC::UserControl,
                                  WUXM::IComponentConnector,
                                  WUXM::IComponentConnector2
{
  internal:
    FavoritesPanel();

  public:
    virtual void
    Connect(int id,
            Object ^target);
    virtual WUXM::IComponentConnector ^GetBindingConnector(int id,
                                                            Object ^target);

  private:
    Parts m_parts;
    FavoritesViewModel ^m_model;
    Bindings ^m_bindings;
    Bindings ^m_appBindings;
    void OnDataContext(WUX::FrameworkElement ^,
                       WUX::DataContextChangedEventArgs ^);

    void
    OnDragged(WUXC::ListViewBase ^,
              WUXC::DragItemsCompletedEventArgs ^)
    {
        if (m_model)
        {
            m_model->Save();
        }
    }
};

ref class DialerPanel sealed : WUXC::UserControl,
                               WUXM::IComponentConnector,
                               WUXM::IComponentConnector2
{
  internal:
    DialerPanel(DialerPageViewModel ^model);

  public:
    virtual void
    Connect(int id,
            Object ^target);
    virtual WUXM::IComponentConnector ^GetBindingConnector(int id,
                                                            Object ^target);

  private:
    Parts m_parts;
    DialerPageViewModel ^m_model;
    Bindings ^m_bindings;
    Bindings ^m_smartBindings;
    Bindings ^m_yellowBindings;
    Bindings ^m_appBindings;
    WUX::Media::TranslateTransform ^m_move;
    WUX::Media::Animation::Storyboard ^m_moving;
    bool m_hidden = false, m_dragged = false;
    double
    HiddenOffset();
    void
    MoveKeypad(bool hide,
               int milliseconds);
    void
    ShowCallButtons();
    void
    PlaceCursor();
    double TextWidth(String ^text);
    void OnSplitterClick(Object ^,
                         WUX::RoutedEventArgs ^);

    void
    OnMiniKeypadClick(Object ^,
                      WUX::RoutedEventArgs ^)
    {
        MoveKeypad(false, 200);
    }

    void OnDrag(Object ^,
                WUX::Input::ManipulationDeltaRoutedEventArgs ^args);
    void OnDragged(Object ^,
                   WUX::Input::ManipulationCompletedRoutedEventArgs ^args);
    void OnNumberTapped(Object ^,
                        WUX::Input::TappedRoutedEventArgs ^args);

    void
    OnListManipulated(Object ^,
                      WUX::Input::ManipulationStartedRoutedEventArgs ^)
    {
    }

    void
    OnListScrolled(Object ^,
                   WUX::Input::PointerRoutedEventArgs ^)
    {
        if (m_model->SmartDialerVM->List->Size)
        {
            MoveKeypad(true, 200);
        }
    }

    void OnKey(WUX::UIElement ^,
               WUX::Input::CharacterReceivedRoutedEventArgs ^args);
    void OnKeyDown(Object ^,
                   WUX::Input::KeyRoutedEventArgs ^args);

    void
    OnListTouched(WUXC::ScrollViewer ^,
                  Object ^)
    {
        OnListScrolled(nullptr, nullptr);
    }

    void OnListLoaded(Object ^,
                      WUX::RoutedEventArgs ^);
    void OnLayout(Object ^,
                  WUX::SizeChangedEventArgs ^);
};

ref class VisualVoicemailPanel sealed : WUXC::UserControl,
                                        WUXM::IComponentConnector,
                                        WUXM::IComponentConnector2
{
  internal:
    VisualVoicemailPanel();

  public:
    virtual void
    Connect(int id,
            Object ^target);
    virtual WUXM::IComponentConnector ^GetBindingConnector(int id,
                                                            Object ^target);

  private:
    Parts m_parts;
    VisualVoicemailViewModel ^m_model;
    Bindings ^m_bindings;
    Bindings ^m_appBindings;
    VoicemailItem ^m_playing;
    VoicemailItem ^m_open;
    WUX::DispatcherTimer ^m_timer;
    std::shared_ptr<VoicePlayer> m_player;
    void Play(VoicemailItem ^item);
    void
    Open(VoicemailItem ^item,
         std::wstring const &path);
    void
    Stop(bool reset);
    void
    UpdateCommandBar();
    void OnDataContext(WUX::FrameworkElement ^,
                       WUX::DataContextChangedEventArgs ^);
    void OnSelection(Object ^,
                     WUXC::SelectionChangedEventArgs ^);
    void OnTick(Object ^,
                Object ^);

    void OnSpeaker(Object ^sender,
                   WUX::RoutedEventArgs ^);
    void OnSlider(Object ^sender,
                  WUXC::Primitives::RangeBaseValueChangedEventArgs ^args);
};

ref class VisualVoicemailContentDialog sealed : ViewsUtils::CallsContentDialog,
                                                WUXM::IComponentConnector
{
  internal:
    VisualVoicemailContentDialog(VisualVoicemailViewModel ^model);

  public:
    virtual void
    Connect(int id,
            Object ^target);

  private:
    Parts m_parts;
    VisualVoicemailViewModel ^m_model;
    void OnDone(WUXC::ContentDialog ^,
                WUXC::ContentDialogButtonClickEventArgs ^args);

    void
    OnCancel(WUXC::ContentDialog ^,
             WUXC::ContentDialogButtonClickEventArgs ^)
    {
        m_model->m_passwordAsked = true;
    }

    void OnPassword(Object ^,
                    WUX::RoutedEventArgs ^);
};

ref class CallDetailsPanel sealed : WUXC::UserControl,
                                    WUXM::IComponentConnector,
                                    WUXM::IComponentConnector2
{
  internal:
    CallDetailsPanel();
    void Show(CallDetailsPageViewModel ^model);

  public:
    virtual void
    Connect(int id,
            Object ^target);
    virtual WUXM::IComponentConnector ^GetBindingConnector(int id,
                                                            Object ^target);

  private:
    Parts m_parts;
    CallDetailsPageViewModel ^m_model;

    void
    OnContactCard(Object ^,
                  WUX::RoutedEventArgs ^)
    {
        if (m_model)
        {
            m_model->Item->GoToContactCard();
        }
    }
};

//
// What the page for choosing a line is opened with.
//
ref class LinePickerRequest sealed
{
  internal:
    LinePickerRequest(String ^text,
                                 std::function<void(GUID const &)> action)
        : title(text),
          chosen(std::move(action))
    {
    }

    String ^title;
    std::function<void(GUID const &)> chosen;
};

ref class LinePickerPanel sealed : WUXC::UserControl,
                                   WUXM::IComponentConnector,
                                   WUXM::IComponentConnector2
{
  internal:
    LinePickerPanel();
    void Show(LinePickerRequest ^request);

  public:
    virtual void
    Connect(int id,
            Object ^target);
    virtual WUXM::IComponentConnector ^GetBindingConnector(int id,
                                                            Object ^target);

  private:
    Parts m_parts;
    LinePickerRequest ^m_request;
    void OnItemClick(Object ^,
                     WUXC::ItemClickEventArgs ^args);
};

ref class SettingsPanel sealed : WUXC::UserControl,
                                 WUXM::IComponentConnector,
                                 WUXM::IComponentConnector2
{
  internal:
    SettingsPanel();
    void
    ScrollToAppPicker();

  public:
    virtual void
    Connect(int id,
            Object ^target);
    virtual WUXM::IComponentConnector ^GetBindingConnector(int id,
                                                            Object ^target);

  private:
    Parts m_parts;
    bool m_filling = false;
    void
    FindApps();

    void
    OnNameMatch(Object ^sender,
                WUX::RoutedEventArgs ^)
    {
        App()->SetSmartDialerNameMatchEnabled(safe_cast<WUXC::ToggleSwitch ^>(sender)->IsOn);
    }

    void
    OnPhoneSettings(Object ^,
                    WUX::RoutedEventArgs ^)
    {
        Launch(L"ms-settings:phone");
    }

    void OnAppChosen(Object ^,
                     WUXC::SelectionChangedEventArgs ^);
};

//
// x:Class pages
//
// clang-format off
//
#define CALLSAPP_PAGE(Name)                                                                        \
    ref class Name sealed : Common::PageBase, WUXM::IComponentConnector                            \
    {                                                                                              \
      internal:                                                                                    \
        Name();                                                                                    \
                                                                                                   \
      public:                                                                                      \
        virtual void Connect(int id, Object ^target);                                              \
                                                                                                   \
      protected:                                                                                   \
        virtual void OnNavigatedTo(WUX::Navigation::NavigationEventArgs ^args) override;           \
                                                                                                   \
      private:                                                                                     \
        void OnBack(Object ^, WUX::RoutedEventArgs ^)                                              \
        {                                                                                          \
            Go().back();                                                                           \
        }                                                                                          \
                                                                                                   \
        Parts m_parts;                                                                             \
    };
//
// clang-format on
//

CALLSAPP_PAGE(CallDetailsPage)
CALLSAPP_PAGE(LinePickerPage)
CALLSAPP_PAGE(LinkLinesPage)
CALLSAPP_PAGE(PromptBeforeCall)
CALLSAPP_PAGE(RealTimeTextChatCardPage)
CALLSAPP_PAGE(SettingsPage)

ref class MainPage sealed : Common::PageBase, WUXM::IComponentConnector
{
  internal:
    MainPage();

    virtual bool
    HandleGoBack() override
    {
        return m_model->HandleGoBack();
    }

    MainPageViewModel ^Model()
    {
        return m_model;
    }

  public:
    virtual void
    Connect(int id,
            Object ^target);

  protected:
    virtual void OnNavigatedTo(WUX::Navigation::NavigationEventArgs ^args) override;

  private:
    Parts m_parts;
    MainPageViewModel ^m_model;
    Bindings ^m_bindings;
    Bindings ^m_appBindings;
    WUXC::PivotItem ^m_dialerTab;
    WUXC::PivotItem ^m_voicemailTab;
    bool m_asking = false;
    WUXC::PivotItem ^AddTab(Tab tab,
                             String ^name,
                             wchar_t const *glyph,
                             wchar_t const *automationId);
    void
    UpdateTabs();
    void
    ShowPanel();
    void
    AskPassword();
    void
    ApplyColor();

    void
    OnBack(Object ^,
           WUX::RoutedEventArgs ^)
    {
        Go().back();
    }
};
} // namespace Views
} // namespace CallsApp
