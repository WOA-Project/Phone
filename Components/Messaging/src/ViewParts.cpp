/*++

Module Name:

    ViewParts.cpp

Abstract:

    What the pages and controls share.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "ViewParts.h"

using WUX::Media::VisualTreeHelper;

namespace Microsoft::Apps::Messaging
{
ItemView::ItemView(WUX::FrameworkElement ^root,
                   std::function<void(ItemView ^)> show,
                   std::function<void(ItemView ^,
                                      int)> clicked)
    : m_show(std::move(show)),
      m_clicked(std::move(clicked))
{
    root->Tag = this; // lives as long as the elements
    root->DataContextChanged +=
        ref new WF::TypedEventHandler<WUX::FrameworkElement ^, WUX::DataContextChangedEventArgs ^>(
            this, &ItemView::OnDataContextChanged);
}

void
ItemView::Connect(int id,
                  Object ^target)
{
    m_parts[id] = Platform::WeakReference(target);
    if (auto button = dynamic_cast<WUXC::Primitives::ButtonBase ^>(target))
    {
        button->Click += ref new WUX::RoutedEventHandler(this, &ItemView::OnClick);
    }
}

void
ItemView::OnDataContextChanged(WUX::FrameworkElement ^,
                               WUX::DataContextChangedEventArgs ^args)
{
    auto item = dynamic_cast<Bindable ^>(args->NewValue);
    if (item == m_item)
    {
        return;
    }
    if (m_item)
    {
        m_item->PropertyChanged -= m_token;
    }
    m_item = item;
    if (item)
    {
        m_token = item->PropertyChanged +=
            ref new WUXD::PropertyChangedEventHandler(this, &ItemView::OnPropertyChanged);
        m_show(this);
    }
}

void
ItemView::OnPropertyChanged(Object ^,
                            WUXD::PropertyChangedEventArgs ^)
{
    m_show(this);
}

void
ItemView::OnClick(Object ^sender,
                  WUX::RoutedEventArgs ^)
{
    if (!m_item || !m_clicked)
    {
        return;
    }
    for (auto &part : m_parts)
    {
        if (part.second.Resolve<Object>() == sender)
        {
            m_clicked(this, part.first);
            return;
        }
    }
}

void
Entry::Bind(Bindable ^to)
{
    if (item != to)
    {
        if (cancel)
        {
            cancel();
        }
        if (item)
        {
            item->PropertyChanged -= m_token;
        }
        item = to;
        if (to)
        {
            Platform::WeakReference weak(this);
            m_token = to->PropertyChanged += ref new WUXD::PropertyChangedEventHandler(
                [weak](Object ^, WUXD::PropertyChangedEventArgs ^)
                {
                    auto self = weak.Resolve<Entry>();
                    if (self && self->item)
                    {
                        self->show(self);
                    }
                });
        }
    }
    if (item)
    {
        show(this);
    }
}

Entry ^
EntryOf(Object ^container)
{
    auto item = dynamic_cast<WUXC::Primitives::SelectorItem ^>(container);
    auto root = item ? dynamic_cast<WUX::FrameworkElement ^>(item->ContentTemplateRoot) : nullptr;
    return root ? dynamic_cast<Entry ^>(root->Tag) : nullptr;
}

void
FollowItems(WUXC::ListViewBase ^list,
            std::function<void(Entry ^)> made,
            std::function<void(Entry ^)> show)
{
    list->ContainerContentChanging +=
        ref new WF::TypedEventHandler<WUXC::ListViewBase ^,
                                      WUXC::ContainerContentChangingEventArgs ^>(
            [made, show](WUXC::ListViewBase ^, WUXC::ContainerContentChangingEventArgs ^args)
            {
                auto container = args->ItemContainer;
                auto root = dynamic_cast<WUX::FrameworkElement ^>(container->ContentTemplateRoot);
                if (!root)
                {
                    return;
                }
                auto entry = dynamic_cast<Entry ^>(root->Tag);
                if (!entry)
                {
                    entry = ref new Entry();
                    entry->root = root;
                    entry->container = container;
                    entry->show = show;
                    root->Tag = entry;
                    container->HorizontalContentAlignment = WUX::HorizontalAlignment::Stretch;
                    if (made)
                    {
                        made(entry);
                    }
                }
                auto item = args->InRecycleQueue ? nullptr : dynamic_cast<Bindable ^>(args->Item);
                if (item)
                {
                    SetName(container, item->Representation());
                }
                entry->Bind(item);
            });
}

/*++

Routine Description:

    The item that a menu is asked for, with the pointer, by holding or with the menu key.

--*/

Object ^
ItemUnder(WUXC::ListViewBase ^list,
          WUX::Input::ContextRequestedEventArgs ^args)
{
    for (auto at = dynamic_cast<WUX::DependencyObject ^>(args->OriginalSource); at && at != list;
         at = VisualTreeHelper::GetParent(at))
    {
        if (auto container = dynamic_cast<WUXC::Primitives::SelectorItem ^>(at))
        {
            return list->ItemFromContainer(container);
        }
    }
    return nullptr;
}

Task<WUXC::ContentDialogResult>
ShowDialog(WUXC::ContentDialog ^dialog,
           bool wait,
           std::function<void()> completed)
{
    struct Dialogs
    {
        bool open = false;
        concurrency::task_completion_event<void> closed;
    };

    auto &dialogs = PerWindow<Dialogs>();
    while (dialogs.open)
    {
        if (!wait)
        {
            co_return WUXC::ContentDialogResult::None;
        }
        co_await Task<void>(dialogs.closed);
    }

    dialogs.open = true;
    dialogs.closed = concurrency::task_completion_event<void>();
    auto result = WUXC::ContentDialogResult::None;

    try
    {
        result = co_await dialog->ShowAsync();
    }
    catch (Platform::Exception ^)
    {
        completed = nullptr;
    }

    dialogs.open = false;
    dialogs.closed.set();

    if (completed)
    {
        completed();
    }

    co_return result;
}

Task<WUXC::ContentDialogResult>
Ask(String ^title,
    String ^text,
    String ^primary,
    String ^close)
{
    auto dialog = ref new WUXC::ContentDialog();
    dialog->Title = title;
    if (!text->IsEmpty())
    {
        auto block = ref new WUXC::TextBlock();
        block->Text = text;
        block->TextWrapping = WUX::TextWrapping::Wrap;
        dialog->Content = block;
    }
    if (close->IsEmpty())
    {
        dialog->CloseButtonText = primary;
    }
    else
    {
        dialog->PrimaryButtonText = primary;
        dialog->CloseButtonText = close;
        dialog->DefaultButton = WUXC::ContentDialogButton::Primary;
    }
    return ShowDialog(dialog, false);
}

void
Open(std::wstring const &uri)
{
    try
    {
        Windows::System::Launcher::LaunchUriAsync(ref new WF::Uri(Str(uri)));
    }
    catch (Platform::Exception ^)
    {
    }
}

WUXC::FontIcon ^
Glyph(wchar_t const *glyph,
      bool ownFont)
{
    auto icon = ref new WUXC::FontIcon();
    icon->Glyph = ref new String(glyph);
    if (ownFont)
    {
        icon->FontFamily = Resource<WUX::Media::FontFamily>(L"MessagingGlyphFont");
    }
    return icon;
}

void
SetName(WUX::DependencyObject ^element,
        String ^name)
{
    WUX::Automation::AutomationProperties::SetName(element, name);
}

void
Announce(WUX::UIElement ^element,
         String ^text)
{
    using namespace WUX::Automation::Peers;
    if (auto peer = FrameworkElementAutomationPeer::FromElement(element))
    {
        try
        {
            peer->RaiseNotificationEvent(AutomationNotificationKind::ActionCompleted,
                                         AutomationNotificationProcessing::ImportantMostRecent,
                                         text, L"Messaging");
        }
        catch (Platform::Exception ^)
        {
        }
    }
}

WUXC::ScrollViewer ^
FindScroller(WUX::DependencyObject ^under)
{
    if (auto found = dynamic_cast<WUXC::ScrollViewer ^>(under))
    {
        return found;
    }
    for (int i = 0; i < VisualTreeHelper::GetChildrenCount(under); i++)
    {
        if (auto found = FindScroller(VisualTreeHelper::GetChild(under, i)))
        {
            return found;
        }
    }
    return nullptr;
}

bool
IsHighContrast()
{
    static auto settings = ref new Windows::UI::ViewManagement::AccessibilitySettings();
    return settings->HighContrast;
}
} // namespace Microsoft::Apps::Messaging
