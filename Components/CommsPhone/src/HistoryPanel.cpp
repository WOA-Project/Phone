/*++

Module Name:

    HistoryPanel.cpp

Abstract:

    The call history.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "ViewHelpers.h"

namespace CallsApp
{
namespace Views
{
CallHistoryPanel::CallHistoryPanel()
{
    m_bindings = ref new Bindings();
    m_appBindings = ref new Bindings();
    LOAD(L"Views/CallHistoryPanel");
    DataContextChanged += ref new DataContextHandler(this, &CallHistoryPanel::OnDataContext);
}

void
CallHistoryPanel::Connect(int id,
                          Object ^target)
{
    m_parts.all[id] = target;
    if (id == 27)
    {
        m_parts.Show(27, m_model &&
                             m_model->FilteringOn()); // Windows may make it before it is asked for
    }
    if (id == 28)
    {
        safe_cast<WUXC::ListView ^>(target)->SelectionChanged +=
            ref new WUXC::SelectionChangedEventHandler(this, &CallHistoryPanel::OnSelection);
    }
}

static void
ShowCallItem(ItemView ^view,
             int identifier,
             int icon,
             int details,
             int picture)
{
    auto item = safe_cast<CallItem ^>(view->Item);
    if (auto text = view->Get<TextBlock>(identifier))
    {
        if (auto style = Convert<WUX::Style>(L"callHistoryItemIdentifierStyleConverter", item))
        {
            text->Style = style;
        }
    }
    if (auto text = view->Get<TextBlock>(details))
    {
        if (auto style = Convert<WUX::Style>(L"callHistoryItemDetailsStyleConverter", item))
        {
            text->Style = style;
        }
        text->Text = item->CallDetails;
        text->TextTrimming = WUX::TextTrimming::CharacterEllipsis;
    }
    if (auto text = view->Get<TextBlock>(icon))
    {
        if (auto style = Convert<WUX::Style>(L"callDetailsItemDetailsGlyphStyleConverter", item))
        {
            text->Style = style;
        }
        auto glyph = Convert<String>(L"callTypeGlyphConverter", item->First().video);
        text->Text = glyph ? glyph : L"";
        text->Visibility = ToVisibility(item->First().video);
    }
    if (auto person = view->Get<People::PersonPicture>(picture))
    {
        person->Show(item->PersonContact);
    }
}

ItemView ^
WithMenu(ItemView ^view,
         std::function<bool(ItemView ^)> before)
{
    view->beforeMenu = std::move(before);
    return view;
}

WUXM::IComponentConnector ^
CallHistoryPanel::GetBindingConnector(int id,
                                      Object ^target)
{
    Platform::WeakReference weak(this);
    auto notSelecting = [weak](ItemView ^view)
    {
        auto self = weak.Resolve<CallHistoryPanel>();
        if (!self || !self->m_model || self->m_model->IsInSelectionMode())
        {
            return false;
        }
        view->Item->Notify(
            {L"BlockNumberOrContactMenuContent"}); // may be blocked or not since the last time
        return true;
    };
    auto root = dynamic_cast<WUX::FrameworkElement ^>(target);
    if (id == 2)
    {
        return FooterView(target);
    }
    if (id == 13)
    {
        return WithMenu(ref new ItemView(
                            root,
                            [](ItemView ^view)
                            {
                                auto item = dynamic_cast<CallHistoryItem ^>(view->Item);
                                if (!item)
                                {
                                    return;
                                }
                                ShowCallItem(view, 20, 17, 18, 16);
                                view->Text(20, item->CallIdentifier);
                                view->Text(21, item->CallCount());
                                view->Text(19, item->MoreDetails);
                                if (auto text = view->Get<TextBlock>(19))
                                {
                                    if (auto style = Convert<WUX::Style>(
                                            L"callHistoryItemDetailsStyleConverter", item))
                                    {
                                        text->Style = style;
                                    }
                                }
                                view->Show(19, !item->MoreDetails->IsEmpty());
                                view->Get<WUXC::Button>(14)->IsEnabled = item->IsNumberActionable();
                                view->Get<WUXC::Button>(15)->IsEnabled = item->IsCallerActionable();
                                if (auto text = view->Get<TextBlock>(20))
                                {
                                    FollowVisualState(text);
                                }
                            },
                            [](ItemView ^view, int id)
                            {
                                auto item = safe_cast<CallItem ^>(view->Item);
                                if (id == 14)
                                {
                                    item->CallBack();
                                }
                                else if (id == 15)
                                {
                                    item->GoToContactCard();
                                }
                            }),
                        notSelecting);
    }
    if (id == 6)
    {
        return WithMenu(
            ref new ItemView(
                root,
                [](ItemView ^view)
                {
                    auto item = dynamic_cast<FilteredCallItem ^>(view->Item);
                    if (!item)
                    {
                        return;
                    }
                    ShowCallItem(view, 10, 11, 12, 9);
                    ShowRichText(view->Get<TextBlock>(10), item->HighlightedCallIdentifier);
                    auto main = view->Get<WUXC::Button>(7);
                    main->IsEnabled = item->IsInMultiSelectMode || item->IsNumberActionable();
                    main->IsHitTestVisible = !item->IsInMultiSelectMode; // the list selects
                    main->IsTabStop = !item->IsInMultiSelectMode;
                    view->Get<WUXC::Button>(8)->IsEnabled = item->IsCallerActionable();
                    view->Show(8, !item->IsInMultiSelectMode);
                },
                [](ItemView ^view, int id)
                {
                    auto item = safe_cast<CallItem ^>(view->Item);
                    if (id == 7)
                    {
                        item->CallBack();
                    }
                    else if (id == 8)
                    {
                        item->GoToContactCard();
                    }
                }),
            notSelecting);
    }
    return nullptr;
}

void
CallHistoryPanel::OnDataContext(WUX::FrameworkElement ^,
                                WUX::DataContextChangedEventArgs ^args)
{
    auto model = dynamic_cast<CallHistoryViewModel ^>(args->NewValue);
    if (!model || model == m_model)
    {
        return;
    }
    m_model = model;
    auto app = App();
    auto list = m_parts.Get<WUXC::ListView>(28);
    FollowMenuKey(list);
    list->Footer = model;
    m_parts.Command(31, app->LaunchVoicemail);
    m_parts.Command(32, app->LaunchPhonebook);
    m_parts.Command(33, model->Search);
    m_parts.Command(34, model->DeleteSelectedItems);
    m_parts.Command(35, model->CancelSelectionMode);
    m_parts.Command(39, model->SelectCalls);
    m_parts.Command(40, app->LaunchLinkLines);
    m_parts.Command(41, app->LaunchLinkLines);
    m_parts.Command(42, model->LaunchBlockedCallsApp);
    m_parts.Command(43, model->LaunchRecordedCallsApp);
    m_parts.Command(44, model->SelectAllCallHistoryItems);
    m_parts.Command(45, model->UnselectAllCallHistoryItems);
    m_parts.Command(46, app->LaunchSettings);
    m_parts.Command(48, model->SearchInContactsApp);
    Platform::WeakReference weakList(list);
    model->selectAll = [weakList]
    {
        if (auto view = weakList.Resolve<WUXC::ListView>())
        {
            view->SelectAll();
        }
    };
    model->unselectAll = [weakList]
    {
        if (auto view = weakList.Resolve<WUXC::ListView>())
        {
            view->SelectedItems->Clear();
        }
    };
    model->resetPosition = [weakList]
    {
        auto view = weakList.Resolve<WUXC::ListView>();
        if (view && view->Items->Size)
        {
            view->ScrollIntoView(view->Items->GetAt(0));
        }
    };
    Platform::WeakReference weak(this);
    m_bindings->On({L"List", L"ListSelectionMode"},
                   [weak]
                   {
                       auto self = weak.Resolve<CallHistoryPanel>();
                       auto view = self->m_parts.Get<WUXC::ListView>(28);
                       view->SelectionMode = self->m_model->ListSelectionMode();
                       if (view->ItemsSource != self->m_model->List)
                       {
                           view->ItemsSource = self->m_model->List;
                       }
                   });
    m_bindings->On(
        {L"IsCallHistoryListEmpty", L"ShouldShowEmptyListText", L"EmptyListText",
         L"ShouldShowNonCellularEmptyListPrompt", L"ShouldShowSearchInContactsApp", L"FilteringOn"},
        [weak]
        {
            auto self = weak.Resolve<CallHistoryPanel>();
            self->m_parts.Text(47, self->m_model->EmptyListText());
            self->m_parts.Show(47, self->m_model->ShouldShowEmptyListText());
            self->m_parts.Show(29, self->m_model->ShouldShowNonCellularEmptyListPrompt());
            self->m_parts.Show(48, self->m_model->ShouldShowSearchInContactsApp());
        });
    m_bindings->On(
        {L"FilteringOn"},
        [weak]
        {
            auto self = weak.Resolve<CallHistoryPanel>();
            auto on = self->m_model->FilteringOn();
            if (!on && !self->m_parts.Get<WUXC::TextBox>(27))
            {
                return;
            }
            self->FindName(L"searchBox");
            //
            // Not in the original: its wide layout makes the box as wide as the list and forgets
            // the margins, so both ends were cut off.
            //
            if (auto width =
                    dynamic_cast<Platform::IBox<double> ^>(Resource(L"ListViewItemMaxWidth")))
            {
                if (auto box = self->m_parts.Get<WUXC::TextBox>(27))
                {
                    box->MaxWidth = width->Value - box->Margin.Left - box->Margin.Right;
                }
            }
            self->m_parts.Show(27, on);
            if (on)
            {
                self->m_parts.Get<WUXC::TextBox>(27)->Focus(WUX::FocusState::Programmatic);
            }
        });
    auto update = [weak]
    {
        if (auto self = weak.Resolve<CallHistoryPanel>())
        {
            self->UpdateCommandBar();
        }
    };
    m_bindings->On({L"FilteringOn", L"IsInSelectionMode", L"MultiSelectAvailability",
                    L"IsSearchAvailable", L"ShouldShowSelectAllCalls"},
                   update);
    m_appBindings->On({L"VoicemailCount", L"ShouldShowVoicemailButton", L"IsBlockCallSettingOn",
                       L"IsCallRecordingEnabled", L"IsInLinkedTileMode"},
                      update);
    m_bindings->Set(model);
    m_appBindings->Set(app);
}

void
CallHistoryPanel::UpdateCommandBar()
{
    auto app = App();
    auto selecting = m_model->IsInSelectionMode(), filtering = m_model->FilteringOn();
    m_parts.Show(31, !selecting && app->ShouldShowVoicemailButton());
    m_parts.Show(32, !selecting);
    m_parts.Show(33, !selecting && !filtering);
    m_parts.Enable(33, m_model->IsSearchAvailable());
    m_parts.Show(34, selecting);
    m_parts.Show(35, selecting);
    m_parts.Show(39, m_model->MultiSelectAvailability());
    m_parts.Show(40, !selecting && HasTwoSims() && !app->IsInLinkedTileMode());
    m_parts.Show(41, !selecting && HasTwoSims() && app->IsInLinkedTileMode());
    m_parts.Show(42, !selecting && app->IsBlockCallSettingOn());
    m_parts.Show(43, !selecting && app->IsCallRecordingEnabled());
    m_parts.Show(44, selecting && m_model->ShouldShowSelectAllCalls());
    m_parts.Show(45, selecting && !m_model->ShouldShowSelectAllCalls());
    m_parts.Show(46, !selecting);
    ShowVoicemailCount(m_parts, 31, 36, 37, 38);
}

void
CallHistoryPanel::OnSelection(Object ^sender,
                              WUXC::SelectionChangedEventArgs ^)
{
    if (m_model)
    {
        m_model->SetSelection(safe_cast<WUXC::ListView ^>(sender)->SelectedItems);
    }
}

} // namespace Views

} // namespace CallsApp
