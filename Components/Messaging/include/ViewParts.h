/*++

Module Name:

    ViewParts.h

Abstract:

    What the pages and controls share.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Bindable.h"

namespace Microsoft::Apps::Messaging
{
//
// Loads the compiled page into the object. After that its Connect has been called for every element
// with an id.
//
#define LOAD(Page)                                                                                 \
    WUX::Application::LoadComponent(this, ref new WF::Uri(L"ms-appx:///" Page L".xaml"),           \
                                    WUXC::Primitives::ComponentResourceLocation::Application)

template <typename T>
T ^
Resource(wchar_t const *name)
{
    return dynamic_cast<T ^>(WUX::Application::Current->Resources->Lookup(ref new String(name)));
}

template <typename T>
T ^
Named(WUX::FrameworkElement ^root,
      wchar_t const *name)
{
    return dynamic_cast<T ^>(root->FindName(ref new String(name))); // makes it if it was put off
}

/*++

Routine Description:

    Puts a text into a named part, or hides the part.

--*/

inline void
PutText(WUX::FrameworkElement ^root,
        wchar_t const *name,
        std::wstring const &text)
{
    if (auto block = Named<WUXC::TextBlock>(root, name))
    {
        block->Text = Str(text);
        block->Visibility = ToVisibility(!text.empty());
    }
}

//
// The elements of a page by connection id.
//
struct Parts
{
    std::map<int, Object ^> all;

    template <typename T>
    T ^
    Get(int id)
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
    Text(int id,
         String ^text)
    {
        if (auto block = Get<WUXC::TextBlock>(id))
        {
            block->Text = text;
        }
        else if (auto run = Get<WUX::Documents::Run>(id))
        {
            run->Text = text;
        }
        else if (auto button = Get<WUXC::AppBarButton>(id))
        {
            button->Label = text;
            WUX::Automation::AutomationProperties::SetName(button, text);
        }
        else if (auto item = Get<WUXC::MenuFlyoutItem>(id))
        {
            item->Text = text;
        }
        else if (auto control = Get<WUXC::ContentControl>(id))
        {
            control->Content = text;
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

    void
    Click(int id,
          WUX::RoutedEventHandler ^handler)
    {
        if (auto button = Get<WUXC::Primitives::ButtonBase>(id))
        {
            button->Click += handler;
        }
        else if (auto item = Get<WUXC::MenuFlyoutItem>(id))
        {
            item->Click += handler;
        }
    }
};

//
// Calls a member of an object that may be gone by then.
//
template <typename T>
WUX::RoutedEventHandler ^
Calls(T ^object,
      void (*call)(T ^))
{
    Platform::WeakReference weak(object);
    return ref new WUX::RoutedEventHandler(
        [weak, call](Object ^, WUX::RoutedEventArgs ^)
        {
            if (auto self = weak.Resolve<T>())
            {
                call(self);
            }
        });
}

//
// Fills one copy of an item template with the item it shows. Used for templates with connection
// ids.
//
ref class ItemView sealed : WUXM::IComponentConnector
{
  internal:
    ItemView(WUX::FrameworkElement ^root,
             std::function<void(ItemView ^)> show,
             std::function<void(ItemView ^,
                                int)> clicked = nullptr);

    template <typename T>
    T ^
    Get(int id)
    {
        auto found = m_parts.find(id);
        return found == m_parts.end() ? nullptr
                                      : dynamic_cast<T ^>(found->second.Resolve<Object>());
    }

    property Bindable ^Item
    {
        Bindable ^get()
        {
            return m_item;
        }
    }

    void
    Text(int id,
         std::wstring const &text)
    {
        if (auto block = Get<WUXC::TextBlock>(id))
        {
            block->Text = Str(text);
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
    WF::EventRegistrationToken m_token{};
    void
    OnDataContextChanged(WUX::FrameworkElement ^sender,
                         WUX::DataContextChangedEventArgs ^args);
    void
    OnPropertyChanged(Object ^sender,
                      WUXD::PropertyChangedEventArgs ^args);
    void
    OnClick(Object ^sender,
            WUX::RoutedEventArgs ^args);
};

//
// The same for templates whose elements only have names. Follows the containers of a list.
//
ref class Entry sealed
{
  internal:
    WUX::FrameworkElement ^root;
    WUXC::Primitives::SelectorItem ^container;
    Bindable ^item;
    std::function<void(Entry ^)> show;
    std::function<void()> cancel; // what a gesture on the item has begun
    bool hooked = false;          // its handlers are there
    bool hookedSwipe = false;     // the same for the field of a swipe
    bool swiping = false;         // a finger moves it, or it is about to go
    bool swiped = false;          // far enough to delete
    bool shownContents = false;
    bool shownTransfer = false;
    void
    Bind(Bindable ^to);

  private:
    WF::EventRegistrationToken m_token{};
};

void
FollowItems(WUXC::ListViewBase ^list,
            std::function<void(Entry ^)> made,
            std::function<void(Entry ^)> show);
Entry ^
EntryOf(Object ^container);
Object ^
ItemUnder(WUXC::ListViewBase ^list,
          WUX::Input::ContextRequestedEventArgs ^args);

//
// Only one dialog can be open in a window. Call completed after ShowAsync
// succeeds, including a dismissal that returns ContentDialogResult::None.
//
Task<WUXC::ContentDialogResult>
ShowDialog(WUXC::ContentDialog ^dialog,
           bool wait,
           std::function<void()> completed = nullptr);

Task<WUXC::ContentDialogResult>
Ask(String ^title,
    String ^text,
    String ^primary,
    String ^close = nullptr);

void
Open(std::wstring const &uri);
WUX::Controls::FontIcon ^
Glyph(wchar_t const *glyph,
      bool ownFont = false);
void
SetName(WUX::DependencyObject ^element,
        String ^name);
void
Announce(WUX::UIElement ^element,
         String ^text);
WUXC::ScrollViewer ^
FindScroller(WUX::DependencyObject ^under);
bool
IsHighContrast();
} // namespace Microsoft::Apps::Messaging
