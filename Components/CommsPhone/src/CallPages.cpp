/*++

Module Name:

    CallPages.cpp

Abstract:

    The pages around a call: its details, the choice of the line, the question before a call
    from a link, and the text of a call.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "ViewHelpers.h"

namespace CallsApp
{
namespace Views
{
CallDetailsPanel::CallDetailsPanel()
{
    LOAD(L"Views/CallDetailsPanel");
}

void
CallDetailsPanel::Connect(int id,
                          Object ^target)
{
    m_parts.all[id] = target;
    if (id == 16)
    {
        safe_cast<WUXC::Button ^>(target)->Click +=
            ref new RoutedEventHandler(this, &CallDetailsPanel::OnContactCard);
    }
}

WUXM::IComponentConnector ^
CallDetailsPanel::GetBindingConnector(int id,
                                      Object ^target)
{
    if (id != 2)
    {
        return nullptr;
    }
    return WithMenu(
        ref new ItemView(
            safe_cast<WUX::FrameworkElement ^>(target),
            [](ItemView ^view)
            {
                auto item = dynamic_cast<CallDetailsItem ^>(view->Item);
                if (!item)
                {
                    return;
                }
                view->Text(4, item->CallIdentifier);
                view->Text(6, item->CallDetails);
                if (auto text = view->Get<TextBlock>(6))
                {
                    if (auto style =
                            Convert<WUX::Style>(L"callDetailsItemDetailsStyleConverter", item))
                    {
                        text->Style = style;
                    }
                }
                if (auto text = view->Get<TextBlock>(5))
                {
                    if (auto style =
                            Convert<WUX::Style>(L"callDetailsItemDetailsGlyphStyleConverter", item))
                    {
                        text->Style = style;
                    }
                    auto glyph = Convert<String>(L"callTypeGlyphConverter", item->First().video);
                    text->Text = glyph ? glyph : L"";
                    text->Visibility = ToVisibility(item->First().video);
                }
                view->Text(7, item->CallAttribution);
                view->Show(7, !item->CallAttribution->IsEmpty());
                view->Get<WUXC::Button>(3)->IsEnabled = item->IsNumberActionable();
            },
            [](ItemView ^view, int) { safe_cast<CallItem ^>(view->Item)->CallBack(); }),
        [](ItemView ^view)
        { return safe_cast<CallItem ^>(view->Item)->First().rtt; }); // else the menu would be empty
}

void
CallDetailsPanel::Show(CallDetailsPageViewModel ^model)
{
    m_model = model;
    m_parts.Get<WUXC::ItemsControl>(14)->ItemsSource = model->CallDetailsList;
    m_parts.Text(18, model->CallIdentifier());
    m_parts.Text(19, model->CallerLocation());
    m_parts.Show(19, !model->CallerLocation()->IsEmpty());
    m_parts.Show(16, model->ContactCardNavigationEnabled());
    m_parts.Get<People::PersonPicture>(12)->Show(model->Item->PersonContact);
}

CallDetailsPage::CallDetailsPage()
{
    LOAD(L"Views/CallDetailsPage");
}

void
CallDetailsPage::Connect(int id,
                         Object ^target)
{
    m_parts.all[id] = target;
    if (id == 2)
    {
        auto button = safe_cast<WUXC::Button ^>(target);
        button->Click += ref new RoutedEventHandler(this, &CallDetailsPage::OnBack);
        button->VerticalAlignment = WUX::VerticalAlignment::Top; // the page centers it
    }
}

void
CallDetailsPage::OnNavigatedTo(WUX::Navigation::NavigationEventArgs ^args)
{
    if (auto item = dynamic_cast<CallItem ^>(args->Parameter))
    {
        m_parts.Get<CallDetailsPanel>(3)->Show(ref new CallDetailsPageViewModel(item));
    }
}

LinePickerPanel::LinePickerPanel()
{
    LOAD(L"Views/LinePickerPanel");
}

void
LinePickerPanel::Connect(int id,
                         Object ^target)
{
    m_parts.all[id] = target;
    if (id != 5)
    {
        return;
    }
    auto list = safe_cast<WUXC::ListView ^>(target);
    list->IsItemClickEnabled = true;
    list->ItemClick += ref new WUXC::ItemClickEventHandler(this, &LinePickerPanel::OnItemClick);
}

WUXM::IComponentConnector ^
LinePickerPanel::GetBindingConnector(int id,
                                     Object ^target)
{
    if (id != 2)
    {
        return nullptr;
    }
    return ref new ItemView(
        safe_cast<WUX::FrameworkElement ^>(target),
        [](ItemView ^view)
        {
            if (auto item = dynamic_cast<LinePickerItem ^>(view->Item))
            {
                view->Text(3, item->Description);
            }
        },
        nullptr);
}

void
LinePickerPanel::Show(LinePickerRequest ^request)
{
    m_request = request;
    m_parts.Text(4, request->title);
    auto items = ref new ObjectList();
    for (auto &line : App()->Lines())
    {
        if (line.cellular)
        {
            items->Append(ref new LinePickerItem(line));
        }
    }
    m_parts.Get<WUXC::ListView>(5)->ItemsSource = items;
}

void
LinePickerPanel::OnItemClick(Object ^,
                             WUXC::ItemClickEventArgs ^args)
{
    auto id = safe_cast<LinePickerItem ^>(args->ClickedItem)->id;
    auto request = m_request;
    Go().back();
    request->chosen(id);
}

LinePickerPage::LinePickerPage()
{
    LOAD(L"Views/LinePickerPage");
}

void
LinePickerPage::Connect(int id,
                        Object ^target)
{
    m_parts.all[id] = target;
}

void
LinePickerPage::OnNavigatedTo(WUX::Navigation::NavigationEventArgs ^args)
{
    if (auto request = dynamic_cast<LinePickerRequest ^>(args->Parameter))
    {
        m_parts.Get<LinePickerPanel>(2)->Show(request);
    }
}

LinkLinesPage::LinkLinesPage()
{
    LOAD(L"Views/LinkLinesPage");
}

void
LinkLinesPage::Connect(int id,
                       Object ^target)
{
    m_parts.all[id] = target;
}

void
LinkLinesPage::OnNavigatedTo(WUX::Navigation::NavigationEventArgs ^)
{
    auto model = ref new LinkLinesPageViewModel();
    DataContext = model;
    FindName(model->linked ? L"unlinkLinesPanel" : L"linkLinesPanel");
    m_parts.Show(model->linked ? 3 : 2, true);
    //
    // The arrow points the other way where text runs from right to left.
    //
    auto arrow = m_parts.Get<TextBlock>(model->linked ? 4 : 5);
    if (arrow && arrow->Text->IsEmpty())
    {
        if (auto glyph = As<String>(Resource(
                FlowDirection == WUX::FlowDirection::RightToLeft ? L"BackGlyph" : L"ForwardGlyph")))
        {
            arrow->Text = glyph;
        }
    }
}

PromptBeforeCall::PromptBeforeCall()
{
    LOAD(L"Views/PromptBeforeCall");
    if (auto content = dynamic_cast<WUX::FrameworkElement ^>(Content))
    {
        auto margin = content->Margin;
        margin.Top += 12; // the name of the network touches the title bar
        content->Margin = margin;
    }
}

void
PromptBeforeCall::Connect(int id,
                          Object ^target)
{
    m_parts.all[id] = target;
}

void
PromptBeforeCall::OnNavigatedTo(WUX::Navigation::NavigationEventArgs ^args)
{
    DataContext = args->Parameter;
}

RealTimeTextChatCardPage::RealTimeTextChatCardPage()
{
    LOAD(L"Views/RealTimeTextChatCardPage");
}

void
RealTimeTextChatCardPage::Connect(int id,
                                  Object ^target)
{
    m_parts.all[id] = target;
    if (id == 2)
    {
        safe_cast<WUXC::Button ^>(target)->Click +=
            ref new RoutedEventHandler(this, &RealTimeTextChatCardPage::OnBack);
    }
}

void
RealTimeTextChatCardPage::OnNavigatedTo(WUX::Navigation::NavigationEventArgs ^args)
{
    auto item = dynamic_cast<CallItem ^>(args->Parameter);
    if (!item)
    {
        return;
    }
    m_parts.Text(3, item->CallIdentifier);
    auto fill = [](Object ^target, std::vector<std::wstring> const &lines)
    {
        auto list = dynamic_cast<WUXC::ItemsControl ^>(target);
        if (!list)
        {
            return;
        }
        auto items = ref new ObjectList();
        for (auto &line : lines)
        {
            items->Append(Str(line));
        }
        list->ItemsSource = items;
    };
    fill(m_parts.Get<WUXC::ItemsControl>(4), item->First().received);
    fill(FindName(L"SentRealTimeTextListBox"), item->First().sent);
}

} // namespace Views

} // namespace CallsApp
