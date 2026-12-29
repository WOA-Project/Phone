/*++

Module Name:

    Conversations.cpp

Abstract:

    The list of conversations, its page and the search.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Sync.h"
#include "Texts.h"
#include "Tiles.h"
#include "Views.h"

using WUX::Input::ManipulationCompletedRoutedEventArgs;
using WUX::Input::ManipulationDeltaRoutedEventArgs;

namespace Microsoft::Apps::Messaging
{
namespace Controls
{
static int const UndoSeconds = 4;

ConversationList::ConversationList()
{
    LOAD(L"ConversationList");
    Platform::WeakReference weak(this);
    FollowItems(
        list,
        [weak](Entry ^entry)
        {
            if (auto self = weak.Resolve<ConversationList>())
            {
                self->Prepare(entry);
            }
        },
        &ConversationList::Show);
    list->ItemsSource = TheInbox()->items;
    list->SelectionMode = WUXC::ListViewSelectionMode::None;
    list->ItemClick += ref new WUXC::ItemClickEventHandler(this, &ConversationList::OnItemClick);
    list->ContextFlyout = nullptr;
    list->ContextRequested +=
        ref new WF::TypedEventHandler<WUX::UIElement ^, WUX::Input::ContextRequestedEventArgs ^>(
            this, &ConversationList::OnContext);
    list->SelectionChanged += ref new WUXC::SelectionChangedEventHandler(
        [weak](Object ^, WUXC::SelectionChangedEventArgs ^)
        {
            auto self = weak.Resolve<ConversationList>();
            if (self && self->selectionChanged)
            {
                self->selectionChanged();
            }
        });
    m_timer = ref new WUX::DispatcherTimer();
    m_timer->Interval = WF::TimeSpan{UndoSeconds * 10000000LL};
    m_timer->Tick += ref new WF::EventHandler<Object ^>(
        [weak](Object ^sender, Object ^)
        {
            safe_cast<WUX::DispatcherTimer ^>(sender)->Stop();
            if (auto self = weak.Resolve<ConversationList>())
            {
                self->EndUndo(false);
            }
        });
    Unloaded += ref new WUX::RoutedEventHandler(
        [weak](Object ^, RoutedEventArgs ^)
        {
            if (auto self = weak.Resolve<ConversationList>())
            {
                self->CancelBlock();
                self->EndUndo(false);
            }
        });
}

void
ConversationList::OnPart(int id,
                         Object ^target)
{
    if (id == 2)
    {
        list = safe_cast<WUXC::ListView ^>(target);
    }
}

static void
SetStyle(WUX::FrameworkElement ^root,
         wchar_t const *name,
         wchar_t const *style)
{
    if (auto block = Named<WUXC::TextBlock>(root, name))
    {
        block->Style = Resource<WUX::Style>(style);
    }
}

void
ConversationList::Show(Entry ^entry)
{
    auto item = safe_cast<ConversationItem ^>(entry->item);
    auto root = entry->root;
    auto unread = item->data.unread;
    SetStyle(root, L"DisplayName",
             unread ? L"ConversationListViewItemUnreadHeaderTextBlockStyle"
                    : L"ConversationListViewItemHeaderTextBlockStyle");
    for (auto name : {L"PreviewText", L"RecipientList"})
    {
        SetStyle(root, name,
                 unread ? L"ConversationListViewItemUnreadSubHeaderTextBlockStyle"
                        : L"ConversationListViewItemSubHeaderTextBlockStyle");
    }
    auto several = item->people.size() > 1;
    PutText(root, L"DisplayName", item->Name());
    PutText(root, L"RecipientList",
            several ? FormatCount(L"ConversationItem_RecipientsCountFormat",
                                  static_cast<unsigned>(item->people.size()))
                    : L"");
    PutText(root, L"PreviewText", item->Preview());
    PutText(root, L"TimeStamp", item->latest.time ? ListTime(item->latest.time) : L"");
    PutText(root, L"DisplayTime", item->latest.time ? ListTime(item->latest.time) : L"");
    PutText(root, L"LineAttributionText", item->LineName());
    if (auto preview = Named<WUXC::TextBlock>(root, L"PreviewText"))
    {
        preview->MaxLines = several ? 1 : 2;
        preview->Foreground = unread ? LineBrush(item->latest.line, L"DefaultLineBrush")
                                     : Resource<WUX::Media::Brush>(L"SubheaderPreviewTextBrush");
    }
    auto show = [&](wchar_t const *name, bool visible)
    {
        if (auto part = Named<WUX::FrameworkElement>(root, name))
        {
            part->Visibility = ToVisibility(visible);
        }
    };
    auto current = item->current && Go().isWide && Go().isWide();
    show(L"CurrentIndicator", current);
    if (auto grid = dynamic_cast<WUXC::Grid ^>(root))
    {
        grid->Background = Resource<WUX::Media::Brush>(
            current ? L"SelectedConversationItemBackgroundBrush"
                    : L"UnselectedConversaionItemBackgroundBrush"); // the name is spelled so
    }
    //
    // The page leaves these to the code. Its mark for unread messages is only for a list of nothing
    // but pictures.
    //
    root->MinHeight = item->LineName().empty() ? 82 : 100;
    if (auto grid = Named<WUXC::Grid>(root, L"PersonPictureGrid"))
    {
        grid->Margin = WUX::Thickness{12, 12, 12, 12};
    }
    show(L"MutedBackgroundEllipse", item->data.muted);
    if (auto grid = Named<WUXC::Panel>(root, L"PersonPictureGrid"))
    {
        for (WUX::UIElement ^part : grid->Children) // the mute sign, it has no name of its own
        {
            if (auto icon = dynamic_cast<WUXC::FontIcon ^>(part))
            {
                icon->Visibility = ToVisibility(item->data.muted);
            }
        }
    }
    if (auto picture = Named<PersonPicture>(root, L"PersonPicture"))
    {
        picture->Opacity = item->data.muted ? 0 : 1; // it still keeps the place
        if (several)
        {
            picture->ShowGroup();
        }
        else
        {
            picture->Show(item->people.empty() ? nullptr : item->people[0]->contact);
        }
    }
    auto spoken = Std(item->Representation()) + L", " + item->Preview() + L", " +
                  (item->latest.time ? ListTime(item->latest.time) : L"");
    if (item->data.muted)
    {
        spoken += L", " + Std(Text(L"ConversationItem_MutedNarratorDescription"));
    }
    SetName(entry->container, Str(spoken));
}

//
// How far a finger has to move for the item to be deleted: a third of the item, but no more than
// this. The field behind the finger starts a little earlier.
//
constexpr double SwipeMost = 67.2;
constexpr double SwipeShare = 0.33;
constexpr double SwipeStart = 16;

static double
SwipeNeeded(double width)
{
    return (std::min)(width * SwipeShare, SwipeMost);
}

/*++

Routine Description:

    Puts the red field of a swipe away.

--*/

static void
EndSwipe(Entry ^entry)
{
    if (!entry->swiping)
    {
        return; // asking for the field would make it
    }
    entry->swiping = entry->swiped = false;
    entry->container->IsHitTestVisible = true;
    if (auto indicator = Named<WUXC::Grid>(entry->root, L"DeleteIndicator"))
    {
        indicator->Width = 0;
    }
}

static void
PlaySwipe(WUX::FrameworkElement ^indicator,
          wchar_t const *name,
          double to)
{
    auto story = Named<WUX::Media::Animation::Storyboard>(indicator, name);
    if (!story)
    {
        return;
    }
    if (auto move =
            dynamic_cast<WUX::Media::Animation::DoubleAnimation ^>(story->Children->GetAt(0)))
    {
        move->To = ref new Platform::Box<double>(to);
    }
    story->Begin();
}

/*++

Routine Description:

    A finger that moves to the left deletes. The red field behind the item, its line and its
    animations are in the page.

--*/

void
ConversationList::Prepare(Entry ^entry)
{
    auto root = entry->root;
    Platform::WeakReference weak(this), row(entry);

    //
    // The ItemContainer in SharedStyles.xaml selects horizontal rails for the swipe.
    // Keep that mode when the list reuses a row.
    //
    root->SizeChanged += ref new WUX::SizeChangedEventHandler(
        [row](Object ^, WUX::SizeChangedEventArgs ^args)
        {
            auto entry = row.Resolve<Entry>();
            if (!entry)
            {
                return;
            }
            if (auto info = Named<WUXC::Grid>(entry->root, L"ConversationItemInfoGrid"))
            {
                info->Width = (std::max)(0.0, args->NewSize.Width - 4.0);
            }
            if (entry->swiping)
            {
                Named<WUXC::Grid>(entry->root, L"DeleteIndicator")->MaxWidth =
                    args->NewSize.Width + SwipeStart;
            }
        });

    root->ManipulationStarted += ref new WUX::Input::ManipulationStartedEventHandler(
        [weak, row](Object ^, WUX::Input::ManipulationStartedRoutedEventArgs ^args)
        {
            auto entry = row.Resolve<Entry>();
            auto self = weak.Resolve<ConversationList>();
            if (!entry || !self || entry->swiping ||
                args->PointerDeviceType != Windows::Devices::Input::PointerDeviceType::Touch ||
                self->list->SelectionMode != WUXC::ListViewSelectionMode::None)
            {
                return;
            }
            auto indicator = Named<WUXC::Grid>(entry->root, L"DeleteIndicator");
            if (!indicator)
            {
                return;
            }
            if (auto menu = self->p.Get<WUXC::MenuFlyout>(8))
            {
                menu->Hide();
            }
            for (auto name : {L"HideDeleteIndicator", L"MoveToBeDeleted", L"MoveNotToBeDeleted"})
            {
                if (auto story = Named<WUX::Media::Animation::Storyboard>(indicator, name))
                {
                    story->Stop(); // or it holds on to the widths
                }
            }
            indicator->Width = 0;
            entry->swiping = true;
            entry->swiped = false;
            indicator->MaxWidth = entry->root->ActualWidth + SwipeStart;
            PutText(indicator, L"DeleteIndicatorLabel",
                    Std(Text(L"ConversationItem_DeleteIndicatorLabel")));
            if (entry->hookedSwipe)
            {
                return;
            }
            entry->hookedSwipe = true;
            if (auto story = Named<WUX::Media::Animation::Storyboard>(indicator, L"AnimateDelete"))
            {
                story->Completed += ref new WF::EventHandler<Object ^>(
                    [weak, row](Object ^sender, Object ^)
                    {
                        safe_cast<WUX::Media::Animation::Storyboard ^>(sender)->Stop();
                        auto entry = row.Resolve<Entry>();
                        auto self = weak.Resolve<ConversationList>();
                        if (!entry || !entry->swiping)
                        {
                            return;
                        }
                        EndSwipe(entry);
                        if (self && entry->item)
                        {
                            self->Delete({safe_cast<ConversationItem ^>(entry->item)});
                        }
                    });
            }
        });
    root->ManipulationDelta += ref new WUX::Input::ManipulationDeltaEventHandler(
        [row](Object ^, ManipulationDeltaRoutedEventArgs ^args)
        {
            auto entry = row.Resolve<Entry>();
            if (!entry || !entry->swiping)
            {
                return;
            }
            auto indicator = Named<WUXC::Grid>(entry->root, L"DeleteIndicator");
            auto line = Named<WUX::Shapes::Line>(indicator, L"FillLine");
            auto width = indicator->Width - args->Delta.Translation.X * (IsRightToLeft() ? -1 : 1);
            if (width < 0 || args->Position.X > indicator->MaxWidth)
            {
                indicator->Width = 0;
                if (line)
                {
                    line->Width = 0;
                }
                entry->swiped = false;
                return;
            }
            indicator->Width = width;
            auto needed = SwipeNeeded(entry->root->ActualWidth);
            auto before = entry->swiped;
            entry->swiped = width - SwipeStart > needed;
            if (entry->swiped != before)
            {
                PlaySwipe(indicator, entry->swiped ? L"MoveToBeDeleted" : L"MoveNotToBeDeleted",
                          entry->swiped ? needed / 2 : needed / 2 + 10);
            }
            else if (!entry->swiped && line)
            {
                line->Width = width / 2;
            }
        });
    root->ManipulationCompleted += ref new WUX::Input::ManipulationCompletedEventHandler(
        [row](Object ^, ManipulationCompletedRoutedEventArgs ^)
        {
            auto entry = row.Resolve<Entry>();
            if (!entry || !entry->swiping)
            {
                return;
            }
            auto indicator = Named<WUXC::Grid>(entry->root, L"DeleteIndicator");
            auto story = Named<WUX::Media::Animation::Storyboard>(
                indicator, entry->swiped ? L"AnimateDelete" : L"HideDeleteIndicator");
            if (entry->swiped)
            {
                indicator->Width = indicator->MaxWidth;
                entry->container->IsHitTestVisible = false;
            }
            else
            {
                entry->swiping = false;
            }
            if (story)
            {
                story->Begin();
            }
        });
    entry->cancel = [row]
    {
        if (auto entry = row.Resolve<Entry>())
        {
            EndSwipe(entry);
        }
    };
}

void
ConversationList::OnItemClick(Object ^,
                              WUXC::ItemClickEventArgs ^args)
{
    auto item = dynamic_cast<ConversationItem ^>(args->ClickedItem);
    if (item && list->SelectionMode == WUXC::ListViewSelectionMode::None)
    {
        Go().chat(item->data.id);
    }
}

void
ConversationList::OnContext(WUX::UIElement ^,
                            WUX::Input::ContextRequestedEventArgs ^args)
{
    auto item = dynamic_cast<ConversationItem ^>(ItemUnder(list, args));
    if (!item || list->SelectionMode != WUXC::ListViewSelectionMode::None)
    {
        return;
    }
    auto at = dynamic_cast<WUX::FrameworkElement ^>(list->ContainerFromItem(item));
    if (!at)
    {
        return;
    }
    args->Handled = true;
    WF::Point point;
    if (!args->TryGetPosition(at, &point))
    {
        point = WF::Point{0, static_cast<float>(at->ActualHeight)};
    }
    Start(ShowMenu(item, at, point));
}

Task<void>
ConversationList::ShowMenu(ConversationItem ^item,
                           WUX::FrameworkElement ^at,
                           WF::Point point)
{
    auto self = this;
    self->FindName(L"ConversationListFlyout");
    auto menu = self->p.Get<WUXC::MenuFlyout>(8);
    if (!menu)
    {
        co_return;
    }
    self->m_menuItem = item;
    self->p.Text(9, Text(item->data.muted ? L"ConversationItem_UnmuteButtonLabel"
                                          : L"ConversationItem_MuteButtonLabel"));
    self->p.Text(10, Text(L"ConversationItem_DeleteButtonLabel"));
    self->p.Show(11, false);
    self->CancelBlock();
    static wchar_t const hooked[] = L"hooked";
    auto first = self->p.Get<WUXC::MenuFlyoutItem>(9);
    if (!first->Tag)
    {
        first->Tag = ref new String(hooked);
        self->p.Click(9, Calls<ConversationList>(self, [](ConversationList ^self)
                                                 { Start(self->ToggleMute(self->m_menuItem)); }));
        self->p.Click(10, Calls<ConversationList>(self, [](ConversationList ^self)
                                                  { self->Delete({self->m_menuItem}); }));
        self->p.Click(
            11, Calls<ConversationList>(self,
                                        [](ConversationList ^self)
                                        {
                                            auto &people = self->m_menuItem->people;
                                            bool block;
                                            if (people.size() == 1 &&
                                                self->list->SelectionMode == WUXC::ListViewSelectionMode::None &&
                                                self->m_blockMenu.Take(block, people[0]->number))
                                            {
                                                Start(RequestBlock(people[0], block));
                                            }
                                        }));
    }
    // Mute and delete need not wait for the provider. A lookup can complete after the
    // same flyout has opened again, even for the same recipient.
    auto person = item->people.size() == 1 ? item->people[0] : nullptr;
    auto request = person ? self->m_blockMenu.Begin(person->number) : 0;
    menu->ShowAt(at, point);
    if (person)
    {
        auto state = co_await Store().BlockingState(person->number);
        auto blocked = state == BlockState::Blocked;
        if (state != BlockState::Unknown && self->m_menuItem == item &&
            self->list->SelectionMode == WUXC::ListViewSelectionMode::None &&
            self->list->ContainerFromItem(item) == at && item->people.size() == 1 &&
            item->people[0] == person && Store().CanBlock() &&
            self->m_blockMenu.Answer(request, blocked, person->number))
        {
            self->p.Text(11, Text(person->contact ? (blocked ? L"MessageItem_UnblockContactLabel"
                                                             : L"MessageItem_BlockContactLabel")
                                                  : (blocked ? L"MessageItem_UnblockNumberLabel"
                                                             : L"MessageItem_BlockNumberLabel")));
            self->p.Show(11, true);
        }
    }
}

Task<void>
ConversationList::ToggleMute(ConversationItem ^item)
{
    auto mute = !item->data.muted;
    if (mute && co_await Ask(Text(L"MuteThread_Title"), Text(L"MuteThread_Message"),
                             Text(L"MuteThread_MuteButton"), Text(L"MuteThread_CancelButton")) !=
                    WUXC::ContentDialogResult::Primary)
    {
        co_return;
    }
    co_await Store().Mute(item->data.id, mute);
}

Task<void>
RequestBlock(Recipient ^person,
             bool block)
{
    if (!Store().CanBlock())
    {
        co_return;
    }
    auto launched = false;
    try
    {
        launched = co_await Store().Block(person->number, block);
    }
    catch (Platform::Exception ^)
    {
    }
    if (launched)
    {
        co_return;
    }
    auto contact = person->contact != nullptr;
    co_await Ask(
        Text(block ? (contact ? L"ContactBlockFailure_Title" : L"NumberBlockFailure_Title")
                   : (contact ? L"ContactUnblockFailure_Title" : L"NumberUnblockFailure_Title")),
        Text(block ? (contact ? L"ContactBlockFailure_Message" : L"NumberBlockFailure_Message")
                   : (contact ? L"ContactUnblockFailure_Message" : L"NumberUnblockFailure_Message")),
        Text(L"BlockFailureWarning_CloseButton"));
}

/*++

Routine Description:

    Deleted conversations are only hidden until the banner is gone.

--*/

void
ConversationList::Delete(std::vector<ConversationItem ^> items)
{
    EndUndo(false);
    for (auto item : items)
    {
        m_deleted.push_back(item->data.id);
        TheInbox()->Hide(item->data.id);
        if (TheInbox()->Current() == item->data.id && Go().list)
        {
            Go().list();
        }
    }
    if (!m_deleted.empty())
    {
        ShowUndo();
    }
}

void
ConversationList::ShowUndo()
{
    auto first = !p.Get<WUXC::Button>(7);
    FindName(L"UndoDeleteBanner");
    p.Text(6, Text(L"ConversationPage_UndeleteBannerLabel"));
    p.Text(7, Text(L"ConversationPage_UndeleteBannerUndoButton"));
    if (first)
    {
        p.Click(7,
                Calls<ConversationList>(this, [](ConversationList ^self) { self->EndUndo(true); }));
    }
    if (auto show = p.Get<WUX::Media::Animation::Storyboard>(4))
    {
        show->Begin();
    }
    Announce(this, Text(L"ConversationPage_UndeleteBannerLabel"));
    m_timer->Start();
}

void
ConversationList::EndUndo(bool undo)
{
    m_timer->Stop();
    if (m_deleted.empty())
    {
        return;
    }
    if (auto hide = p.Get<WUX::Media::Animation::Storyboard>(5))
    {
        hide->Begin();
    }
    auto deleted = std::move(m_deleted);
    m_deleted.clear();
    for (auto &id : deleted)
    {
        if (undo)
        {
            TheInbox()->Unhide(id);
        }
        else
        {
            Start(Store().DeleteConversation(id));
        }
    }
}

SearchItemList::SearchItemList()
{
    LOAD(L"SearchItemList");
    list->SelectionMode = WUXC::ListViewSelectionMode::None;
    FollowItems(list, nullptr,
                [](Entry ^entry)
                {
                    auto item = safe_cast<MessageItem ^>(entry->item);
                    auto person = item->data.incoming     ? item->sender
                                  : item->data.to.empty() ? nullptr
                                                          : FindRecipient(item->data.to[0]);
                    PutText(entry->root, L"DisplayName", person ? person->name : L"");
                    PutText(entry->root, L"PreviewText", PreviewOf(item->data));
                    PutText(entry->root, L"DisplayTime", ListTime(item->data.time));
                });
}

void
SearchItemList::OnPart(int id,
                       Object ^target)
{
    if (id == 2)
    {
        list = safe_cast<WUXC::ListView ^>(target);
    }
}
} // namespace Controls

namespace Views
{
using Windows::System::VirtualKey;

enum
{
    PageHeader = 3,
    NoMessages = 4,
    List = 5,
    New = 7,
    SelectSome = 8,
    SearchFor = 9,
    DeleteThem = 10,
    CancelIt = 11,
    SelectIcon = 12,
    SelectAll = 13,
    DualSim = 14,
    Blocked = 15,
    ToSettings = 16,
    Account = 17,
    HeaderText = 18,
};

ConversationPage::ConversationPage()
{
    LOAD(L"ConversationPage");
    m_list = p.Get<ConversationList>(List);
    for (auto name :
         {L"AppBarNewButton", L"AppBarSelectButton", L"AppBarSearchButton", L"AppBarDeleteButton",
          L"AppBarCancelButton", L"AppBarSelectAllButton", L"AppBarBlockedMessagesButton",
          L"AppBarSettingsButton"})
    {
        FindName(ref new String(name)); // the page puts them off
    }
    p.Text(NoMessages, Messaging::Text(L"ConversationPage_NoMessagesLabel"));
    p.Text(New, Messaging::Text(L"Compose_PageTitle"));
    p.Text(SelectSome, Messaging::Text(L"AppBar_SelectConversationsButtonLabel"));
    p.Text(SearchFor, Messaging::Text(L"AppBar_SearchButtonLabel"));
    p.Text(DeleteThem, Messaging::Text(L"AppBar_DeleteSelectedButtonLabel"));
    p.Text(CancelIt, Messaging::Text(L"AppBar_CancelButtonLabel"));
    p.Text(ToSettings, Messaging::Text(L"AppBar_SettingsButtonLabel"));
    p.Text(Blocked, Messaging::Text(L"AppBar_BlockedMessagesButtonLabel"));
    if (Sync().IsPresent())
    {
        FindName(L"AppBarAccountButton");
        p.Show(Account, true);
    }
    if (auto icon = p.Get<WUXC::FontIcon>(SelectIcon))
    {
        icon->Glyph = L"\xE762";
    }
    if (auto button = p.Get<WUXC::Button>(New))
    {
        WUXC::ToolTipService::SetToolTip(button, Messaging::Text(L"ComposeNewMessage_ToolTip"));
    }
    if (auto button = p.Get<WUXC::Button>(SearchFor))
    {
        WUXC::ToolTipService::SetToolTip(button, Messaging::Text(L"Search_ToolTip"));
    }
    p.Click(New, Calls<ConversationPage>(this, [](ConversationPage ^) { Go().compose({}); }));
    p.Click(SearchFor, Calls<ConversationPage>(this, [](ConversationPage ^) { Go().search(); }));
    p.Click(ToSettings, Calls<ConversationPage>(this, [](ConversationPage ^) { Go().settings(); }));
    p.Click(Blocked, Calls<ConversationPage>(this,
                                             [](ConversationPage ^self)
                                             {
                                                 if (!Store().ShowBlockedMessages())
                                                 {
                                                     self->m_canBlock = false;
                                                     self->p.Show(Blocked, false);
                                                 }
                                             }));
    p.Click(DualSim, Calls<ConversationPage>(this, [](ConversationPage ^) { Go().tiles(); }));
    p.Click(SelectSome,
            Calls<ConversationPage>(this, [](ConversationPage ^self) { self->Select(true); }));
    p.Click(CancelIt,
            Calls<ConversationPage>(this, [](ConversationPage ^self) { self->Select(false); }));
    p.Click(DeleteThem, Calls<ConversationPage>(this, [](ConversationPage ^self)
                                                { Start(self->DeleteSelected()); }));
    p.Click(SelectAll,
            Calls<ConversationPage>(this,
                                    [](ConversationPage ^self)
                                    {
                                        auto list = self->m_list->list;
                                        if (list->SelectedItems->Size == list->Items->Size)
                                        {
                                            list->SelectedItems->Clear();
                                        }
                                        else
                                        {
                                            list->SelectAll();
                                        }
                                    }));
    Platform::WeakReference weak(this);
    m_list->selectionChanged = [weak]
    {
        if (auto self = weak.Resolve<ConversationPage>())
        {
            self->UpdateCommands();
        }
    };
    TheInbox()->PropertyChanged += ref new WUXD::PropertyChangedEventHandler(
        [weak](Object ^, WUXD::PropertyChangedEventArgs ^)
        {
            if (auto self = weak.Resolve<ConversationPage>())
            {
                self->UpdateCommands();
            }
        });
    UpdateCommands();
}

void
ConversationPage::OnNavigatedTo(NavigationEventArgs ^)
{
    m_window = WUX::Window::Current->Activated +=
        ref new WUX::WindowActivatedEventHandler(this, &ConversationPage::OnWindow);
    m_canBlock = Store().CanBlock();
    UpdateCommands();
}

void
ConversationPage::OnNavigatedFrom(NavigationEventArgs ^)
{
    m_list->CancelBlock();
    WUX::Window::Current->Activated -= m_window;
}

void
ConversationPage::OnWindow(Object ^,
                           Windows::UI::Core::WindowActivatedEventArgs ^args)
{
    if (args->WindowActivationState != Windows::UI::Core::CoreWindowActivationState::Deactivated)
    {
        m_canBlock = Store().CanBlock();
        UpdateCommands();
    }
}

void
ConversationPage::Select(bool on)
{
    m_list->CancelBlock();
    m_list->list->SelectionMode =
        on ? WUXC::ListViewSelectionMode::Multiple : WUXC::ListViewSelectionMode::None;
    m_list->list->IsItemClickEnabled = !on;
    Announce(this, Messaging::Text(on ? L"Multiselect_Mode_On_Announcement"
                                      : L"Multiselect_Mode_Off_Announcement"));
    UpdateCommands();
}

void
ConversationPage::UpdateHeader()
{
    auto line = FindLine(TheInbox()->OnlyLine());
    p.Text(HeaderText, line ? Str(Format(L"ConversationPage_UnlinkedModeHeaderLabel", {line->name}))
                            : Messaging::Text(L"ConversationPage_HeaderLabel"));
    p.Text(DualSim,
           Messaging::Text(TilesLinked() ? L"ConversationPage_Unlink" : L"ConversationPage_Link"));
}

void
ConversationPage::UpdateCommands()
{
    UpdateHeader();
    auto list = m_list->list;
    auto any = TheInbox()->items->Size > 0;
    auto selecting = list->SelectionMode != WUXC::ListViewSelectionMode::None;
    auto selected = selecting ? list->SelectedItems->Size : 0;
    p.Show(NoMessages, !any && TheInbox()->loaded);
    p.Show(New, !selecting);
    p.Show(SearchFor, !selecting);
    p.Show(SelectSome, !selecting && any);
    p.Show(ToSettings, !selecting);
    p.Show(Blocked, !selecting && m_canBlock);
    p.Show(DualSim, !selecting && CanUnlinkTiles());
    p.Show(DeleteThem, selecting);
    p.Enable(DeleteThem, selected > 0);
    p.Show(CancelIt, selecting);
    p.Show(SelectAll, selecting);
    p.Text(SelectAll, Messaging::Text(selected && selected == list->Items->Size
                                          ? L"AppBar_UnselectAllButtonLabel"
                                          : L"AppBar_SelectAllButtonLabel"));
}

Task<void>
ConversationPage::DeleteSelected()
{
    auto self = this;
    std::vector<ConversationItem ^> items;
    for (Object ^each : self->m_list->list->SelectedItems)
    {
        items.push_back(safe_cast<ConversationItem ^>(each));
    }
    if (items.empty() ||
        co_await Ask(Messaging::Text(items.size() > 1 ? L"DeleteMultipleThreads_Title"
                                                      : L"DeleteThread_Title"),
                     L"", Messaging::Text(L"DeleteThread_DeleteButton"),
                     Messaging::Text(L"DeleteThread_CancelButton")) !=
            WUXC::ContentDialogResult::Primary)
    {
        co_return;
    }
    self->Select(false);
    self->m_list->Delete(items);
}

bool
ConversationPage::GoBack()
{
    if (m_list->list->SelectionMode == WUXC::ListViewSelectionMode::None)
    {
        return false;
    }
    Select(false);
    return true;
}

bool
ConversationPage::OnShortcut(VirtualKey key,
                             bool control)
{
    if (control && key == VirtualKey::N)
    {
        Go().compose({});
        return true;
    }
    if (control && (key == VirtualKey::F || key == VirtualKey::E))
    {
        Go().search();
        return true;
    }
    return false;
}

LandingPage::LandingPage()
{
    LOAD(L"LandingPage");
    p.Text(2, Messaging::Text(L"LandingPageText_Text"));
}

SearchPage::SearchPage()
{
    LOAD(L"SearchPage");
    p.Click(9, Calls<SearchPage>(this, [](SearchPage ^) { Go().back(); }));
    SetName(p.Get<WUXC::Button>(9), Messaging::Text(L"BackButtonLabel"));
    p.Show(3, false);
    p.Show(4, false);
    //
    // The text for no results has the words that were searched for in its middle.
    //
    auto text = Std(Messaging::Text(L"SearchPage_NoSearchResultsLabel"));
    auto at = text.find(L"{0}");
    p.Text(6, Str(Trim(text.substr(0, at))));
    p.Text(8, Str(at == std::wstring::npos ? L"" : Trim(text.substr(at + 3))));

    auto box = p.Get<WUXC::AutoSuggestBox>(10);
    box->PlaceholderText = Messaging::Text(L"SearchPage_PlaceholderText");
    SetName(box, box->PlaceholderText);
    Platform::WeakReference weak(this);
    m_timer = ref new WUX::DispatcherTimer();
    m_timer->Interval = WF::TimeSpan{3000000};
    m_timer->Tick += ref new WF::EventHandler<Object ^>(
        [weak](Object ^sender, Object ^)
        {
            safe_cast<WUX::DispatcherTimer ^>(sender)->Stop();
            if (auto self = weak.Resolve<SearchPage>())
            {
                Start(self->Search());
            }
        });
    box->TextChanged += ref new WF::TypedEventHandler<WUXC::AutoSuggestBox ^,
                                                      WUXC::AutoSuggestBoxTextChangedEventArgs ^>(
        [weak](WUXC::AutoSuggestBox ^, WUXC::AutoSuggestBoxTextChangedEventArgs ^)
        {
            if (auto self = weak.Resolve<SearchPage>())
            {
                self->m_timer->Start();
            }
        });
    p.Get<SearchItemList>(5)->list->ItemClick += ref new WUXC::ItemClickEventHandler(
        [](Object ^, WUXC::ItemClickEventArgs ^args)
        {
            auto item = safe_cast<MessageItem ^>(args->ClickedItem);
            Store()
                .ConversationOf(item->data)
                .then([](std::wstring id) { Go().chat(id); },
                      concurrency::task_continuation_context::use_current());
        });
    Loaded += ref new WUX::RoutedEventHandler(
        [weak](Object ^, RoutedEventArgs ^)
        {
            if (auto self = weak.Resolve<SearchPage>())
            {
                self->p.Get<WUXC::AutoSuggestBox>(10)->Focus(WUX::FocusState::Programmatic);
            }
        });
}

void
SearchPage::OnNavigatedTo(NavigationEventArgs ^args)
{
    if (auto text = As<String>(args->Parameter))
    {
        p.Get<WUXC::AutoSuggestBox>(10)->Text = text;
    }
}

Task<void>
SearchPage::Search()
{
    auto self = this;
    auto version = ++self->m_version;
    auto text = Trim(Std(self->p.Get<WUXC::AutoSuggestBox>(10)->Text));
    auto results = ref new Platform::Collections::Vector<Object ^>();
    if (!text.empty())
    {
        self->p.Show(3, true);
        auto found = co_await Store().Search(text, 100);
        if (version != self->m_version)
        {
            co_return;
        }
        for (auto &message : found)
        {
            results->Append(ref new MessageItem(message, false));
        }
    }
    self->p.Show(3, false);
    self->p.Text(7, Str(text));
    self->p.Show(4, !text.empty() && !results->Size);
    self->p.Get<SearchItemList>(5)->list->ItemsSource = results;
}
} // namespace Views
} // namespace Microsoft::Apps::Messaging
