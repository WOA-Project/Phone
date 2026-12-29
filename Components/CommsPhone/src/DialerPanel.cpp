/*++

Module Name:

    DialerPanel.cpp

Abstract:

    The dialer.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "ViewHelpers.h"
#include "DialMedia.h"

namespace CallsApp
{
namespace Views
{
DialerPanel::DialerPanel(DialerPageViewModel ^model) : m_model(model)
{
    m_bindings = ref new Bindings();
    m_smartBindings = ref new Bindings();
    m_yellowBindings = ref new Bindings();
    m_appBindings = ref new Bindings();
    LOAD(L"Views/DialerPanel");
    DataContext = model;
    m_parts.Get<Controls::Keypad>(37)->SetCommands(model->ProcessDialedKey, model->ProcessHeldKey);
    m_parts.Command(27, model->DialAccumulator);
    m_parts.Command(31, model->DialAccumulator);
    m_parts.Command(29, model->DialRealTimeTextAccumulator);
    m_parts.Command(32, model->DialRealTimeTextAccumulator);
    m_parts.Command(45, model->SaveContact);
    m_parts.Command(46, model->ProcessStringAppend);
    m_parts.Command(48, model->ProcessBackspace);
    auto list = m_parts.Get<WUXC::ListView>(41);
    list->ItemsSource = model->SmartDialerVM->List;
    list->Footer = model;
    list->Loaded += ref new RoutedEventHandler(this, &DialerPanel::OnListLoaded);

    m_move = ref new WUX::Media::TranslateTransform();
    if (auto grid = dynamic_cast<WUX::FrameworkElement ^>(
            WUX::Media::VisualTreeHelper::GetParent(m_parts.Get<WUX::DependencyObject>(36))))
    {
        grid->RenderTransform = m_move;
    }

    //
    // Digits can be typed as well.
    //
    CharacterReceived +=
        ref new WF::TypedEventHandler<WUX::UIElement ^,
                                      WUX::Input::CharacterReceivedRoutedEventArgs ^>(
            this, &DialerPanel::OnKey);
    KeyDown += ref new WUX::Input::KeyEventHandler(this, &DialerPanel::OnKeyDown);
    SizeChanged += ref new WUX::SizeChangedEventHandler(this, &DialerPanel::OnLayout);

    Platform::WeakReference weak(this);
    model->hideKeypad = [weak]
    {
        if (auto self = weak.Resolve<DialerPanel>())
        {
            self->MoveKeypad(true, 200);
        }
    };
    m_bindings->On(
        {L"FormattedDialString"},
        [weak]
        {
            auto self = weak.Resolve<DialerPanel>();
            auto text = self->m_model->FormattedDialString();
            self->m_parts.Text(51, text);
            auto any = self->m_model->ShouldShowAccumulatorText();
            self->m_parts.Show(45, any);
            self->m_parts.Show(48, any);
            self->PlaceCursor();
            if (!self->m_model->ShouldNarrateAccumulatorChange())
            {
                return;
            }
            std::wstring spoken = Std(CallsApp::Text(L"IDS_ACCUMULATOR_PHONE_NUMBER_NAME_PREFIX"));
            for (auto c : Std(text))
            {
                spoken += c == L'-' ? std::wstring(L", ") : std::wstring(L" ") + c;
            }
            auto announcer = self->m_parts.Get<TextBlock>(24);
            announcer->Text = Str(spoken);
            WUX::Automation::AutomationProperties::SetName(announcer, Str(spoken));
            if (auto peer =
                    WUX::Automation::Peers::FrameworkElementAutomationPeer::FromElement(announcer))
            {
                peer->RaiseAutomationEvent(
                    WUX::Automation::Peers::AutomationEvents::LiveRegionChanged);
            }
        });
    m_bindings->On({L"FormattedDialString", L"CanPaste"},
                   [weak]
                   {
                       auto self = weak.Resolve<DialerPanel>();
                       self->m_parts.Show(46, !self->m_model->ShouldShowAccumulatorText() &&
                                                  self->m_model->ProcessStringAppend->CanExecute(
                                                      nullptr)); // the place of 45
                   });
    m_bindings->On({L"FormattedCursorPosition"},
                   [weak] { weak.Resolve<DialerPanel>()->PlaceCursor(); });

    //
    // The provider query may complete after the smart dialer list. Either
    // notification can change whether the original footer is visible.
    //
    auto showList = [weak]
    {
        auto self = weak.Resolve<DialerPanel>();
        if (self)
        {
            self->m_parts.Show(41, !self->m_model->SmartDialerVM->ListEmpty() ||
                                       self->m_model->YellowPageVM->Visible);
        }
    };

    m_bindings->On({L"YellowPageVM"}, showList);
    m_smartBindings->On(
        {L"ListEmpty"},
        [weak, showList]
        {
            showList();
            auto self = weak.Resolve<DialerPanel>();
            if (self && self->m_model->SmartDialerVM->ListEmpty())
            {
                self->MoveKeypad(false, 0);
            }
        });

    m_appBindings->On(
        {L"IsRealTimeTextCallingEnabled", L"IsRealTimeTextCallingAutomaticEnabled"},
        [weak] { weak.Resolve<DialerPanel>()->ShowCallButtons(); });

    m_bindings->Set(model);
    m_smartBindings->Set(model->SmartDialerVM);
    m_appBindings->Set(App());
}

void
DialerPanel::Connect(int id,
                     Object ^target)
{
    m_parts.all[id] = target;
    switch (id)
    {
    case 36:
    {
        auto splitter = safe_cast<WUXC::Button ^>(target);
        splitter->Click += ref new RoutedEventHandler(this, &DialerPanel::OnSplitterClick);
        splitter->ManipulationMode = WUX::Input::ManipulationModes::TranslateY;
        splitter->ManipulationDelta +=
            ref new WUX::Input::ManipulationDeltaEventHandler(this, &DialerPanel::OnDrag);
        splitter->ManipulationCompleted +=
            ref new WUX::Input::ManipulationCompletedEventHandler(this, &DialerPanel::OnDragged);
        break;
    }
    case 38:
        safe_cast<WUXC::Button ^>(target)->Click +=
            ref new RoutedEventHandler(this, &DialerPanel::OnMiniKeypadClick);
        break;
    case 47:
        safe_cast<WUX::UIElement ^>(target)->Tapped +=
            ref new WUX::Input::TappedEventHandler(this, &DialerPanel::OnNumberTapped);
        break;
    }
}

WUXM::IComponentConnector ^
DialerPanel::GetBindingConnector(int id,
                                 Object ^target)
{
    if (id == 2)
    {
        return FooterView(target);
    }
    if (id != 6)
    {
        return nullptr;
    }
    return ref new ItemView(
        safe_cast<WUX::FrameworkElement ^>(target),
        [](ItemView ^view)
        {
            auto item = dynamic_cast<SmartDialerItem ^>(view->Item);
            if (!item)
            {
                return;
            }
            ShowRichText(view->Get<TextBlock>(12), item->HighlightedCallIdentifier);
            ShowRichText(view->Get<TextBlock>(11), item->HighlightedCallerNumber);
            view->Text(10, item->PhoneDetail);
            view->Show(9, !item->IsNumberUsedAsName || !item->PhoneDetail->IsEmpty());
        },
        [](ItemView ^view, int id)
        {
            auto item = safe_cast<SmartDialerItem ^>(view->Item);
            if (id == 7)
            {
                item->Call();
            }
            else if (id == 8)
            {
                item->GoToContactCard();
            }
        });
}

void
DialerPanel::ShowCallButtons()
{
    auto mode = SelectDialButtons(App()->IsRealTimeTextCallingEnabled(),
                                  App()->IsRealTimeTextCallingAutomaticEnabled());

    //
    // Both full-width buttons and the two half-width buttons are part of
    // DialerPanel.xaml. The automatic setting selects the full RTT button.
    //
    m_parts.Show(27, mode == DialButtons::Audio);
    m_parts.Show(28, mode == DialButtons::Split);
    m_parts.Show(29, mode == DialButtons::RealTimeText);
    m_parts.Show(31, mode == DialButtons::Split);
    m_parts.Show(32, mode == DialButtons::Split);
}

double
DialerPanel::HiddenOffset()
{
    auto height = [this](int id) { return m_parts.Get<WUX::FrameworkElement>(id)->ActualHeight; };
    return (std::max)(0.0, height(36) + height(37) - height(38));
}

void
DialerPanel::MoveKeypad(bool hide,
                        int milliseconds)
{
    using namespace WUX::Media::Animation;
    if (hide && m_model->SmartDialerVM->ListEmpty())
    {
        return;
    }
    auto offset = hide ? HiddenOffset() : 0.0;
    auto mini = m_parts.Get<WUXC::Button>(38);
    auto splitter = m_parts.Get<WUXC::Button>(36);
    WUX::Automation::AutomationProperties::SetName(
        splitter, CallsApp::Text(hide ? L"IDS_SMARTDIALER_SHOW_SPLITTER_NAME"
                                      : L"IDS_SMARTDIALER_HIDE_SPLITTER_NAME"));
    if (hide == m_hidden && m_move->Y == offset)
    {
        return;
    }
    m_hidden = hide;
    mini->IsEnabled = hide;
    mini->IsHitTestVisible = hide;
    m_parts.Get<WUX::UIElement>(37)->IsHitTestVisible = !hide;
    if (auto fade = m_parts.Get<Storyboard>(hide ? 26 : 25))
    {
        fade->Stop();
    }
    if (hide)
    {
        m_parts.Get<Storyboard>(25)->Begin();
        m_parts.Get<Storyboard>(26)->Begin();
    }
    else
    {
        m_parts.Get<Storyboard>(25)->Stop();
        m_parts.Get<Storyboard>(26)->Stop();
    }
    if (m_moving)
    {
        m_moving->Stop();
    }
    auto animation = ref new DoubleAnimation();
    animation->From = m_move->Y;
    animation->To = offset;
    animation->Duration = WUX::DurationHelper::FromTimeSpan(WF::TimeSpan{milliseconds * 10000ll});
    Storyboard::SetTarget(animation, m_move);
    Storyboard::SetTargetProperty(animation, L"Y");
    m_moving = ref new Storyboard();
    m_moving->Children->Append(animation);
    m_move->Y = offset;
    m_moving->Begin();
}

void
DialerPanel::OnSplitterClick(Object ^,
                             WUX::RoutedEventArgs ^)
{
    if (m_dragged)
    {
        m_dragged = false;
        return;
    }
    MoveKeypad(!m_hidden, 200);
}

void
DialerPanel::OnDrag(Object ^,
                    WUX::Input::ManipulationDeltaRoutedEventArgs ^args)
{
    if (m_model->SmartDialerVM->ListEmpty())
    {
        return;
    }
    if (m_moving)
    {
        m_moving->Stop();
    }
    m_dragged = true;
    m_move->Y = (std::min)(HiddenOffset(), (std::max)(0.0, m_move->Y + args->Delta.Translation.Y));
}

void
DialerPanel::OnDragged(Object ^,
                       WUX::Input::ManipulationCompletedRoutedEventArgs ^)
{
    if (!m_dragged)
    {
        return;
    }
    m_dragged = false;
    MoveKeypad(m_move->Y > HiddenOffset() / 2, 100);
}

void
DialerPanel::OnLayout(Object ^,
                      WUX::SizeChangedEventArgs ^)
{
    if (m_hidden)
    {
        if (m_moving)
        {
            m_moving->Stop();
        }
        m_move->Y = HiddenOffset();
    }
    PlaceCursor();
}

static WUXC::ScrollViewer ^
FindScroller(WUX::DependencyObject ^from)
{
    for (int i = 0; i < WUX::Media::VisualTreeHelper::GetChildrenCount(from); i++)
    {
        auto child = WUX::Media::VisualTreeHelper::GetChild(from, i);
        if (auto scroller = dynamic_cast<WUXC::ScrollViewer ^>(child))
        {
            return scroller;
        }
        if (auto scroller = FindScroller(child))
        {
            return scroller;
        }
    }
    return nullptr;
}

void
DialerPanel::OnListLoaded(Object ^sender,
                          WUX::RoutedEventArgs ^)
{
    if (auto scroller = FindScroller(safe_cast<WUX::DependencyObject ^>(sender)))
    {
        scroller->DirectManipulationStarted += ref new WF::EventHandler<Object ^>(
            [weak = Platform::WeakReference(this)](Object ^, Object ^)
            {
                if (auto self = weak.Resolve<DialerPanel>())
                {
                    self->OnListScrolled(nullptr, nullptr);
                }
            });
    }
}

double
DialerPanel::TextWidth(String ^text)
{
    auto shown = m_parts.Get<TextBlock>(51);
    auto measure = ref new TextBlock();
    measure->Style = shown->Style;
    measure->FontSize = shown->FontSize;
    measure->Text = text;
    measure->Measure(WF::Size(100000, 1000));
    return measure->DesiredSize.Width;
}

void
DialerPanel::PlaceCursor()
{
    auto any = m_model->ShouldShowAccumulatorText();
    if (any)
    {
        FindName(L"accumulatorCursor");
    }
    if (!m_parts.Get<WUX::UIElement>(50))
    {
        return;
    }
    m_parts.Show(50, any);
    WUX::VisualStateManager::GoToState(this, any ? L"BlinkingCursorState" : L"HiddenCursorState",
                                       false);
    if (!any)
    {
        return;
    }
    auto text = Std(m_model->FormattedDialString());
    auto position = m_model->FormattedCursorPosition();
    auto x = TextWidth(Str(text.substr(0, position)));
    if (auto move = m_parts.Get<WUX::Media::TranslateTransform>(52))
    {
        move->X = x;
    }
    if (auto scroller = m_parts.Get<WUXC::ScrollViewer>(47))
    {
        scroller->UpdateLayout();
        if (position == text.size())
        {
            scroller->ChangeView(ref new Platform::Box<double>(scroller->ScrollableWidth), nullptr,
                                 nullptr, true);
        }
    }
}

void
DialerPanel::OnNumberTapped(Object ^,
                            WUX::Input::TappedRoutedEventArgs ^args)
{
    auto text = Std(m_model->FormattedDialString());
    auto x = args->GetPosition(m_parts.Get<TextBlock>(51)).X;
    unsigned best = 0;
    double distance = 1e9;
    for (unsigned i = 0; i <= text.size(); i++)
    {
        auto from = fabs(TextWidth(Str(text.substr(0, i))) - x);
        if (from < distance)
        {
            distance = from;
            best = i;
        }
    }
    m_model->SetFormattedCursorPosition(best);
}

void
DialerPanel::OnKey(WUX::UIElement ^,
                   WUX::Input::CharacterReceivedRoutedEventArgs ^args)
{
    wchar_t text[] = {static_cast<wchar_t>(args->Character), 0};
    if (!text[0] || !wcschr(L"0123456789+*#", text[0]))
    {
        return;
    }
    m_model->ProcessDialedKey->Execute(ref new String(text));
    args->Handled = true;
}

void
DialerPanel::OnKeyDown(Object ^,
                       WUX::Input::KeyRoutedEventArgs ^args)
{
    if (args->Key != Windows::System::VirtualKey::Back || !m_model->ShouldShowAccumulatorText())
    {
        return;
    }
    m_model->ProcessBackspace->Execute(nullptr);
    args->Handled = true;
}

} // namespace Views

} // namespace CallsApp
