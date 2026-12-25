/*++

Module Name:

    MessageList.cpp

Abstract:

    The messages of a conversation.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Controls.h"
#include "Texts.h"

using WUX::Input::KeyRoutedEventArgs;
using WUX::Input::PointerRoutedEventArgs;

namespace Microsoft::Apps::Messaging
{
namespace Controls
{
/*++

Routine Description:

    The whole list is upside down, and so is every item. This way the newest message stays at the
    bottom when more come in or older ones are loaded.

--*/

MessageList::MessageList()
{
    LOAD(L"MessageList");
    list->SelectionMode = WUXC::ListViewSelectionMode::None;
    Platform::WeakReference weak(this);
    FollowItems(list, nullptr,
                [weak](Entry ^entry)
                {
                    if (auto self = weak.Resolve<MessageList>())
                    {
                        self->ShowItem(entry);
                    }
                });
    list->ContextRequested +=
        ref new WF::TypedEventHandler<WUX::UIElement ^, WUX::Input::ContextRequestedEventArgs ^>(
            this, &MessageList::OnContext);
    list->SelectionChanged += ref new WUXC::SelectionChangedEventHandler(
        [weak](Object ^, WUXC::SelectionChangedEventArgs ^)
        {
            auto self = weak.Resolve<MessageList>();
            if (self && self->selectionChanged)
            {
                self->selectionChanged();
            }
        });
    list->AddHandler(WUX::UIElement::PointerWheelChangedEvent,
                     ref new WUX::Input::PointerEventHandler(this, &MessageList::OnWheel), true);
    list->PreviewKeyDown += ref new WUX::Input::KeyEventHandler(this, &MessageList::OnKey);
    Loaded += ref new WUX::RoutedEventHandler(this, &MessageList::OnLoaded);
}

void
MessageList::OnPart(int id,
                    Object ^target)
{
    if (id == 8)
    {
        list = safe_cast<WUXC::ListView ^>(target);
    }
}

WUXM::IComponentConnector ^
MessageList::Template(int,
                      Object ^)
{
    return nullptr;
}

void
MessageList::OnLoaded(Object ^,
                      RoutedEventArgs ^)
{
    if (m_scroller)
    {
        return;
    }
    m_scroller = FindScroller(list);
    if (!m_scroller)
    {
        return;
    }
    Platform::WeakReference weak(this);
    m_scroller->ViewChanged += ref new WF::EventHandler<WUXC::ScrollViewerViewChangedEventArgs ^>(
        [weak](Object ^, WUXC::ScrollViewerViewChangedEventArgs ^)
        {
            auto self = weak.Resolve<MessageList>();
            if (self && self->wantOlder &&
                self->m_scroller->VerticalOffset + self->m_scroller->ViewportHeight * 2 >
                    self->m_scroller->ScrollableHeight)
            {
                self->wantOlder();
            }
        });
}

void
MessageList::Show(WFC::IVector<Object ^> ^items)
{
    list->ItemsSource = items;
}

void
MessageList::Select(bool on)
{
    list->SelectionMode =
        on ? WUXC::ListViewSelectionMode::Multiple : WUXC::ListViewSelectionMode::None;
}

std::vector<MessageItem ^>
MessageList::Selected()
{
    std::vector<MessageItem ^> result;
    if (list->SelectionMode == WUXC::ListViewSelectionMode::None)
    {
        return result;
    }
    for (Object ^each : list->SelectedItems)
    {
        result.push_back(safe_cast<MessageItem ^>(each));
    }
    std::sort(result.begin(), result.end(),
              [](MessageItem ^a, MessageItem ^b) { return a->data.time < b->data.time; });
    return result;
}

void
MessageList::ScrollTo(MessageItem ^item)
{
    list->ScrollIntoView(item, WUXC::ScrollIntoViewAlignment::Leading);
}

void
MessageList::OnWheel(Object ^,
                     PointerRoutedEventArgs ^args)
{
    auto properties = args->GetCurrentPoint(list)->Properties;
    if (!m_scroller || properties->IsHorizontalMouseWheel)
    {
        return;
    }
    args->Handled = true;
    m_scroller->ChangeView(nullptr, m_scroller->VerticalOffset + properties->MouseWheelDelta,
                           nullptr);
}

void
MessageList::OnKey(Object ^,
                   KeyRoutedEventArgs ^args)
{
    using Windows::System::VirtualKey;
    if (!m_scroller)
    {
        return;
    }
    auto page = m_scroller->ViewportHeight * 0.9;
    auto to = m_scroller->VerticalOffset;
    switch (args->Key)
    {
    case VirtualKey::PageUp:
        to += page;
        break;
    case VirtualKey::PageDown:
        to -= page;
        break;
    case VirtualKey::Home:
        to = m_scroller->ScrollableHeight;
        break;
    case VirtualKey::End:
        to = 0;
        break;
    case VirtualKey::Up:
    case VirtualKey::Down:
    {
        //
        // Moves the focus to the message that is above or below on the screen.
        //
        auto at = dynamic_cast<WUXC::ListViewItem ^>(WUX::Input::FocusManager::GetFocusedElement());
        auto index = at ? list->IndexFromContainer(at) : -1;
        if (index < 0)
        {
            return;
        }
        index += args->Key == VirtualKey::Up ? 1 : -1;
        if (index >= 0 && index < static_cast<int>(list->Items->Size))
        {
            list->ScrollIntoView(list->Items->GetAt(index));
            if (auto next = dynamic_cast<WUXC::ListViewItem ^>(list->ContainerFromIndex(index)))
            {
                next->Focus(WUX::FocusState::Keyboard);
            }
        }
        args->Handled = true;
        return;
    }
    default:
        return;
    }
    args->Handled = true;
    m_scroller->ChangeView(nullptr, to, nullptr);
}

/*++

Routine Description:

    The columns of the bubbles are in the styles of the original, once for each side.

--*/

static void
CopyColumns(WUXC::Grid ^to,
            wchar_t const *name)
{
    auto from = Resource<WUXC::Grid>(name);
    if (!from)
    {
        if (auto made = Resource<WUX::DataTemplate>(name))
        {
            from = dynamic_cast<WUXC::Grid ^>(made->LoadContent());
        }
    }
    if (!to || !from)
    {
        return;
    }
    to->ColumnDefinitions->Clear();
    for (auto column : from->ColumnDefinitions)
    {
        auto copy = ref new WUXC::ColumnDefinition();
        copy->Width = column->Width;
        copy->MinWidth = column->MinWidth;
        copy->MaxWidth = column->MaxWidth;
        to->ColumnDefinitions->Append(copy);
    }
}

static WUX::Thickness
MarginResource(wchar_t const *name)
{
    auto box = Resource<Platform::IBox<WUX::Thickness>>(name);
    return box ? box->Value : WUX::Thickness{};
}

/*++

Routine Description:

    A file of the chat service: what it is, how much of it is here, and the cross that refuses it.

--*/

void
MessageList::ShowTransfer(Entry ^entry,
                          WUX::Media::Brush ^textBrush)
{
    auto item = safe_cast<MessageItem ^>(entry->item);
    auto root = entry->root;
    auto file = item->data.kind == MessageKind::File;
    if (!file && !entry->shownTransfer)
    {
        return; // the parts are only made when they are needed
    }
    PutText(root, L"ContentsTransferSubject", item->TransferText());
    if (auto subject = Named<WUXC::TextBlock>(root, L"ContentsTransferSubject"))
    {
        subject->Foreground = textBrush;
    }
    auto show = [&](wchar_t const *name, ChatMessageStatus when)
    {
        if (auto bar = Named<WUXC::ProgressBar>(root, name))
        {
            bar->Visibility = ToVisibility(file && item->data.status == when);
            bar->Value = item->data.progress;
        }
    };
    show(L"IncomingContentsTransferProgressBar", ChatMessageStatus::ReceiveDownloading);
    show(L"OutgoingContentsTransferProgressBar", ChatMessageStatus::Sending);
    if (auto button = Named<WUXC::Button>(root, L"DeclineButton"))
    {
        button->Visibility =
            ToVisibility(file && item->data.status == ChatMessageStatus::ReceiveDownloadNeeded);
        button->FontFamily = ref new WUX::Media::FontFamily(L"Segoe MDL2 Assets");
        SetName(button, Text(L"MessageItemStatus_Action_Decline"));
        if (!entry->shownTransfer)
        {
            Platform::WeakReference weak(this), row(entry);
            button->Click += ref new WUX::RoutedEventHandler(
                [weak, row](Object ^, RoutedEventArgs ^)
                {
                    auto self = weak.Resolve<MessageList>();
                    auto entry = row.Resolve<Entry>();
                    if (self && entry && entry->item && self->command)
                    {
                        self->command(safe_cast<MessageItem ^>(entry->item), L"Decline");
                    }
                });
        }
    }
    entry->shownTransfer = true;
}

void
MessageList::ShowItem(Entry ^entry)
{
    auto item = safe_cast<MessageItem ^>(entry->item);
    auto root = entry->root;
    auto incoming = item->data.incoming;
    if (auto grid = dynamic_cast<WUXC::Grid ^>(root))
    {
        if (!grid->ColumnDefinitions->Size)
        {
            CopyColumns(grid, L"MessageItemContainerGridTemplate");
            CopyColumns(Named<WUXC::Grid>(root, L"BubbleContainer"), L"MessageItemGridTemplate");
        }
        grid->HorizontalAlignment =
            incoming ? WUX::HorizontalAlignment::Left : WUX::HorizontalAlignment::Right;
        grid->Margin = MarginResource(incoming ? L"IncomingBubbleMargin" : L"OutgoingBubbleMargin");
    }
    auto textBrush = Resource<WUX::Media::Brush>(incoming ? L"IncomingMessageItemTextTextBrush"
                                                          : L"MessageItemTextTextBrush");
    auto statusBrush = Resource<WUX::Media::Brush>(incoming ? L"IncomingMessageItemStatusTextBrush"
                                                            : L"MessageItemStatusTextBrush");
    if (auto bubble = Named<WUXC::Grid>(root, L"BubbleContainer"))
    {
        bubble->Background = LineBrush(item->data.line, incoming ? L"DefaultMessageIncomingBrush"
                                                                 : L"DefaultMessageOutgoingBrush");
    }
    if (IsHighContrast())
    {
        if (auto outer = Named<WUXC::Border>(root, L"OuterBubbleContainer"))
        {
            outer->BorderBrush = Resource<WUX::Media::Brush>(L"DefaultMessageBorderBrush");
            outer->BorderThickness = WUX::Thickness{1, 1, 1, 1};
        }
    }

    auto textOnly = item->IsTextOnly();
    auto waiting = incoming && item->data.kind == MessageKind::File &&
                   item->data.status != ChatMessageStatus::Received;
    if (auto text = Named<WUXC::RichTextBlock>(root, L"TextOnlyMessageContent"))
    {
        text->Visibility = ToVisibility(textOnly && !item->BodyText().empty());
        if (textOnly)
        {
            text->Margin = MarginResource(L"MessageItemContentListMargin");
            FillText(text, item->BodyText(), item->data.time, textBrush);
        }
    }
    if (!textOnly && waiting)
    {
        Named<ContentList>(root, L"MessageItemContentList")->Visibility =
            WUX::Visibility::Collapsed; // the line of the transfer says what it is
    }
    else if (!textOnly)
    {
        if (auto contents = Named<ContentList>(root, L"MessageItemContentList"))
        {
            contents->Visibility = WUX::Visibility::Visible;
            contents->textBrush = textBrush;
            contents->Foreground = textBrush;
            if (contents->DataContext != item->contents)
            {
                contents->Show(item->contents);
            }
            Platform::WeakReference weak(this), message(item);
            contents->command = [weak, message](ContentItem ^, wchar_t const *what)
            {
                auto self = weak.Resolve<MessageList>();
                auto item = message.Resolve<MessageItem>();
                if (self && item && self->command)
                {
                    self->command(item, what);
                }
            };
        }
    }
    else if (entry->shownContents)
    {
        Named<ContentList>(root, L"MessageItemContentList")->Visibility =
            WUX::Visibility::Collapsed;
    }
    entry->shownContents = entry->shownContents || !textOnly;

    PutText(root, L"Subject", item->data.subject);
    if (auto subject = Named<WUXC::TextBlock>(root, L"Subject"))
    {
        subject->Foreground = statusBrush;
    }
    ShowTransfer(entry, textBrush);

    auto status = item->StatusText();
    auto action = item->ActionText();
    auto needsDownload = item->data.status == ChatMessageStatus::ReceiveDownloadNeeded;
    auto outside = item->data.status == ChatMessageStatus::Sent ? status : L"";
    PutText(root, L"OutsideMetadata", outside);
    if (auto grid = dynamic_cast<WUXC::Grid ^>(root))
    {
        grid->RowDefinitions->GetAt(2)->Height =
            outside.empty() ? WUX::GridLengthHelper::FromPixels(8) : WUX::GridLengthHelper::Auto;
    }
    if (auto button = Named<WUXC::Button>(root, L"ActionButton"))
    {
        button->Visibility = ToVisibility(needsDownload);
        button->Content = Str(action);
        if (!entry->hooked)
        {
            entry->hooked = true;
            Platform::WeakReference weak(this), row(entry);
            button->Click += ref new WUX::RoutedEventHandler(
                [weak, row](Object ^, RoutedEventArgs ^)
                {
                    auto self = weak.Resolve<MessageList>();
                    auto entry = row.Resolve<Entry>();
                    if (self && entry && entry->item && self->command)
                    {
                        self->command(safe_cast<MessageItem ^>(entry->item), L"Action");
                    }
                });
        }
    }

    //
    // What went wrong and what can be done about it stands before the time.
    //
    auto metadata = Named<WUXC::TextBlock>(root, L"Metadata");
    if (!metadata)
    {
        return;
    }
    metadata->Visibility = WUX::Visibility::Visible;
    metadata->Foreground = statusBrush;
    metadata->Inlines->Clear();
    if (!status.empty() && outside.empty())
    {
        auto run = ref new WUX::Documents::Run();
        run->Text = Str(status);
        metadata->Inlines->Append(run);
        if (!action.empty() && !needsDownload)
        {
            auto space = ref new WUX::Documents::Run();
            space->Text = L" ";
            metadata->Inlines->Append(space);
            auto link = ref new WUX::Documents::Hyperlink();
            auto text = ref new WUX::Documents::Run();
            text->Text = Str(action);
            link->Inlines->Append(text);
            link->Foreground = statusBrush;
            Platform::WeakReference weak(this), message(item);
            link->Click += ref new WF::TypedEventHandler<WUX::Documents::Hyperlink ^,
                                                         WUX::Documents::HyperlinkClickEventArgs ^>(
                [weak, message](WUX::Documents::Hyperlink ^,
                                WUX::Documents::HyperlinkClickEventArgs ^)
                {
                    auto self = weak.Resolve<MessageList>();
                    auto item = message.Resolve<MessageItem>();
                    if (self && item && self->command)
                    {
                        self->command(item, L"Action");
                    }
                });
            metadata->Inlines->Append(link);
        }
        metadata->Inlines->Append(ref new WUX::Documents::LineBreak());
    }
    auto details = ref new WUX::Documents::Run();
    details->Text = Str(item->Details());
    metadata->Inlines->Append(details);
}

void
MessageList::OnContext(WUX::UIElement ^,
                       WUX::Input::ContextRequestedEventArgs ^args)
{
    auto item = dynamic_cast<MessageItem ^>(ItemUnder(list, args));
    if (!item || args->Handled || list->SelectionMode != WUXC::ListViewSelectionMode::None)
    {
        return;
    }
    args->Handled = true;
    auto at = dynamic_cast<WUX::FrameworkElement ^>(list->ContainerFromItem(item));
    auto entry = EntryOf(at);
    at = entry ? entry->root : at;
    WF::Point point;
    if (!args->TryGetPosition(at, &point))
    {
        point = WF::Point{0, static_cast<float>(at->ActualHeight)};
    }
    ShowMenu(item, at, point);
}

void
MessageList::ShowMenu(MessageItem ^item,
                      WUX::FrameworkElement ^at,
                      WF::Point point)
{
    auto menu = ref new WUXC::MenuFlyout();
    if (auto style = Resource<WUX::Style>(L"MenuFlyoutAcrylicStyle"))
    {
        menu->MenuFlyoutPresenterStyle = style;
    }
    Platform::WeakReference weak(this);
    auto add = [&](wchar_t const *text, wchar_t const *what)
    {
        auto entry = ref new WUXC::MenuFlyoutItem();
        entry->Text = Messaging::Text(text);
        entry->Click += ref new WUX::RoutedEventHandler(
            [weak, item, what](Object ^, RoutedEventArgs ^)
            {
                auto self = weak.Resolve<MessageList>();
                if (self && self->command)
                {
                    self->command(item, what);
                }
            });
        menu->Items->Append(entry);
    };
    if (!item->BodyText().empty())
    {
        add(L"MessageItem_CopyCommandLabel", L"Copy");
    }
    if (!item->data.noForward)
    {
        add(L"MessageItem_ForwardCommandLabel", L"Forward");
    }
    add(L"MessageItem_DeleteCommandLabel", L"Delete");
    if (item->data.status == ChatMessageStatus::SendFailed ||
        item->data.status == ChatMessageStatus::SendRetryNeeded ||
        item->data.status == ChatMessageStatus::ReceiveDownloadFailed ||
        item->data.status == ChatMessageStatus::ReceiveRetryNeeded)
    {
        add(L"MessageItem_ViewErrorCommandLabel", L"Error");
    }
    add(L"MessageItem_DetailsCommandLabel", L"Details");
    menu->ShowAt(at, point);
}
} // namespace Controls
} // namespace Microsoft::Apps::Messaging
