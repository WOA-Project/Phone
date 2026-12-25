/*++

Module Name:

    PageParts.cpp

Abstract:

    What the pages have in common: the items of the lists, the keypad and the choice of the
    line.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "ViewHelpers.h"

namespace CallsApp
{
Object ^
Resource(wchar_t const *name)
{
    auto key = ref new String(name);
    return WUX::Application::Current->Resources->HasKey(key)
               ? WUX::Application::Current->Resources->Lookup(key)
               : nullptr;
}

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
    if (auto button = dynamic_cast<WUXC::Button ^>(target))
    {
        button->Click += ref new RoutedEventHandler(this, &ItemView::OnClick);
    }
    if (auto button = dynamic_cast<WUXC::HyperlinkButton ^>(target))
    {
        button->Click += ref new RoutedEventHandler(this, &ItemView::OnClick);
    }
    if (auto element = dynamic_cast<WUX::UIElement ^>(target))
    {
        element->Holding += ref new WUX::Input::HoldingEventHandler(this, &ItemView::OnHolding);
        element->RightTapped +=
            ref new WUX::Input::RightTappedEventHandler(this, &ItemView::OnRightTapped);
    }
}

/*++

Routine Description:

    The pages attach the menus, opening them is up to the program.

--*/

bool
ItemView::ShowMenu(Object ^sender)
{
    auto element = dynamic_cast<WUX::FrameworkElement ^>(sender);
    if (!element || !m_item || !WUXC::Primitives::FlyoutBase::GetAttachedFlyout(element) ||
        (beforeMenu && !beforeMenu(this)))
    {
        return false;
    }
    WUXC::Primitives::FlyoutBase::ShowAttachedFlyout(element);
    return true;
}

void
ItemView::OnHolding(Object ^sender,
                    WUX::Input::HoldingRoutedEventArgs ^args)
{
    if (args->HoldingState == Windows::UI::Input::HoldingState::Started &&
        args->PointerDeviceType == Windows::Devices::Input::PointerDeviceType::Touch)
    {
        ShowMenu(sender);
    }
}

void
ItemView::OnRightTapped(Object ^sender,
                        WUX::Input::RightTappedRoutedEventArgs ^args)
{
    if (args->PointerDeviceType != Windows::Devices::Input::PointerDeviceType::Touch)
    {
        ShowMenu(sender);
    }
}

bool
ItemView::ShowMenu()
{
    for (auto &part : m_parts)
    {
        if (ShowMenu(part.second.Resolve<Object>()))
        {
            return true;
        }
    }
    return false;
}

/*++

Routine Description:

    The menu key and Shift+F10. Not in the original: its phones had no keyboard.

--*/

void
FollowMenuKey(WUXC::ItemsControl ^list)
{
    list->ContextRequested +=
        ref new WF::TypedEventHandler<WUX::UIElement ^, WUX::Input::ContextRequestedEventArgs ^>(
            [](WUX::UIElement ^list, WUX::Input::ContextRequestedEventArgs ^args)
            {
                WF::Point point;
                if (args->TryGetPosition(list, &point))
                {
                    return;
                }
                //
                // The focus is on the item of the list, which holds the view, or on a button in the
                // view.
                //
                for (auto at = dynamic_cast<WUX::DependencyObject ^>(args->OriginalSource);
                     at && at != list; at = WUX::Media::VisualTreeHelper::GetParent(at))
                {
                    auto element = dynamic_cast<WUX::FrameworkElement ^>(at);
                    if (auto item = dynamic_cast<WUXC::ContentControl ^>(at))
                    {
                        if (item->ContentTemplateRoot)
                        {
                            element =
                                dynamic_cast<WUX::FrameworkElement ^>(item->ContentTemplateRoot);
                        }
                    }
                    auto view = element ? dynamic_cast<ItemView ^>(element->Tag) : nullptr;
                    if (view)
                    {
                        args->Handled = view->ShowMenu();
                        return;
                    }
                }
            });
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
    if (!item)
    {
        return;
    }
    m_token = item->PropertyChanged +=
        ref new WUXD::PropertyChangedEventHandler(this, &ItemView::OnPropertyChanged);
    Show();
}

void
ItemView::Show()
{
    m_show(this);
    //
    // For screen readers, not in the original: what has no name of its own is called like the item.
    //
    auto name = m_item->Representation();
    if (name->IsEmpty() || name == m_item->GetType()->FullName)
    {
        return;
    }
    using Automation = WUX::Automation::AutomationProperties;
    for (auto &part : m_parts)
    {
        auto control = dynamic_cast<WUXC::Control ^>(part.second.Resolve<Object>());
        if (!control ||
            !(dynamic_cast<WUXC::Button ^>(control) || dynamic_cast<WUXC::Slider ^>(control)))
        {
            continue;
        }
        auto old = Automation::GetName(control);
        if (old->IsEmpty() || old == m_name)
        {
            Automation::SetName(control, name);
        }
    }
    m_name = name;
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

ItemView ^
FooterView(Object ^target)
{
    return ref new ItemView(
        safe_cast<WUX::FrameworkElement ^>(target),
        [](ItemView ^view)
        {
            YellowPageViewModel ^yellow;
            if (auto history = dynamic_cast<CallHistoryViewModel ^>(view->Item))
            {
                yellow = history->YellowPageVM;
            }
            else if (auto dialer = dynamic_cast<DialerPageViewModel ^>(view->Item))
            {
                yellow = dialer->YellowPageVM;
            }
            else
            {
                yellow = dynamic_cast<YellowPageViewModel ^>(view->Item);
            }
            view->Show(3, yellow && yellow->Visible);
            if (yellow)
            {
                view->Text(5, yellow->Description);
            }
        },
        [](ItemView ^view, int)
        {
            if (auto history = dynamic_cast<CallHistoryViewModel ^>(view->Item))
            {
                history->YellowPageVM->Search->Execute(nullptr);
            }
            else if (auto dialer = dynamic_cast<DialerPageViewModel ^>(view->Item))
            {
                dialer->YellowPageVM->Search->Execute(nullptr);
            }
        });
}

/*++

Routine Description:

    The number of messages and the symbol of the voicemail button. The page puts one above the
    other, but a closed command bar only has room for one line.

--*/

void
ShowVoicemailCount(Parts &parts,
                   int button,
                   int text,
                   int smallIcon,
                   int icon)
{
    auto count = App()->VoicemailCount();
    parts.Text(text, count ? count.ToString() : L"");
    parts.Show(text, count != 0);
    if (auto control = parts.Get<WUXC::ContentControl>(button))
    {
        if (auto panel = dynamic_cast<WUXC::StackPanel ^>(control->Content))
        {
            panel->Orientation = WUXC::Orientation::Horizontal;
        }
    }
    if (auto label = parts.Get<TextBlock>(text))
    {
        label->Margin = WUX::Thickness(0, 0, 4, 0);
        label->VerticalAlignment = WUX::VerticalAlignment::Center;
    }
    parts.Show(smallIcon, App()->VoicemailCountVisibility());
    parts.Show(icon, !App()->VoicemailCountVisibility());
}

bool
HasTwoSims()
{
    int count = 0;
    for (auto &line : App()->Lines())
    {
        count += line.cellular;
    }
    return count > 1;
}

namespace Controls
{
Keypad::Keypad()
{
    LOAD(L"Views/Keypad");
}

void
Keypad::Connect(int id,
                Object ^target)
{
    m_parts.all[id] = target;
}

void
Keypad::SetCommands(ICommand ^clicked,
                    ICommand ^holding)
{
    for (int id = 3; id <= 14; id++)
    {
        if (auto button = m_parts.Get<KeypadButton>(id))
        {
            button->SetCommands(clicked, id == 3 || id == 13 ? holding : nullptr);
        }
    }
}

WUX::DependencyProperty ^
LinePickerDropdown::SelectedPhoneLineIdProperty::get()
{
    static auto property = WUX::DependencyProperty::Register(
        L"SelectedPhoneLineId", WUXI::TypeName{L"Object", WUXI::TypeKind::Metadata},
        WUXI::TypeName{L"CallsApp.Controls.LinePickerDropdown", WUXI::TypeKind::Custom},
        ref new WUX::PropertyMetadata(
            nullptr,
            ref new WUX::PropertyChangedCallback(
                [](WUX::DependencyObject ^sender, WUX::DependencyPropertyChangedEventArgs ^)
                {
                    if (auto self = dynamic_cast<LinePickerDropdown ^>(sender))
                    {
                        self->Fill();
                    }
                })));
    return property;
}

LinePickerDropdown::LinePickerDropdown()
{
    LOAD(L"Views/LinePickerDropdown");
    Loaded += ref new RoutedEventHandler(this, &LinePickerDropdown::OnLoaded);
}

void
LinePickerDropdown::Connect(int,
                            Object ^target)
{
    if (auto box = dynamic_cast<WUXC::ComboBox ^>(target))
    {
        m_box = box;
        box->DisplayMemberPath = L"Description";
        box->SelectionChanged +=
            ref new WUXC::SelectionChangedEventHandler(this, &LinePickerDropdown::OnSelected);
    }
}

void
LinePickerDropdown::Fill()
{
    if (!m_box)
    {
        return;
    }
    m_filling = true;
    auto selected =
        dynamic_cast<Platform::IBox<Platform::Guid> ^>(GetValue(SelectedPhoneLineIdProperty));
    auto items = ref new ObjectList();
    int index = -1;
    for (auto &line : App()->DialLines())
    {
        if (selected && selected->Value == ToGuid(line.id))
        {
            index = static_cast<int>(items->Size);
        }
        items->Append(ref new LinePickerItem(line));
    }
    m_box->ItemsSource = items;
    m_box->SelectedIndex = index;
    m_filling = false;
}

void
LinePickerDropdown::OnSelected(Object ^,
                               WUXC::SelectionChangedEventArgs ^)
{
    if (m_filling)
    {
        return;
    }
    if (auto item = dynamic_cast<LinePickerItem ^>(m_box->SelectedItem))
    {
        SetValue(SelectedPhoneLineIdProperty, ToGuid(item->id));
    }
}

} // namespace Controls

} // namespace CallsApp
