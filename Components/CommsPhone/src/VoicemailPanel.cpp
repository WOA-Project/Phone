/*++

Module Name:

    VoicemailPanel.cpp

Abstract:

    Visual voicemail, and the question for its password.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "ViewHelpers.h"

namespace CallsApp
{
namespace Views
{
VisualVoicemailPanel::VisualVoicemailPanel()
{
    m_bindings = ref new Bindings();
    m_appBindings = ref new Bindings();
    m_timer = ref new WUX::DispatcherTimer();
    m_timer->Interval = WF::TimeSpan{2000000};
    m_timer->Tick += ref new WF::EventHandler<Object ^>(this, &VisualVoicemailPanel::OnTick);
    DataContextChanged += ref new DataContextHandler(this, &VisualVoicemailPanel::OnDataContext);
    LOAD(L"Views/VisualVoicemailPanel");
    m_player = VoicePlayer::Create(Dispatcher);
    Platform::WeakReference weak(this);
    m_player->ended = [weak]
    {
        if (auto self = weak.Resolve<VisualVoicemailPanel>())
        {
            self->Stop(true);
        }
    };
    m_player->callStarted = [weak]
    {
        if (auto self = weak.Resolve<VisualVoicemailPanel>())
        {
            self->Stop(false);
        }
    };
    m_player->changed = [weak]
    {
        auto self = weak.Resolve<VisualVoicemailPanel>();
        if (self && self->m_model)
        {
            self->UpdateCommandBar();
        }
    };
}

void
VisualVoicemailPanel::Connect(int id,
                              Object ^target)
{
    m_parts.all[id] = target;
    if (id == 22)
    {
        FollowMenuKey(safe_cast<WUXC::ListView ^>(target));
    }
    if (id == 22)
    {
        safe_cast<WUXC::ListView ^>(target)->SelectionChanged +=
            ref new WUXC::SelectionChangedEventHandler(this, &VisualVoicemailPanel::OnSelection);
    }
    if (id == 28)
    {
        safe_cast<WUXC::AppBarToggleButton ^>(target)->Click +=
            ref new RoutedEventHandler(this, &VisualVoicemailPanel::OnSpeaker);
    }
    if (id == 20 || id == 21)
    {
        FollowVisualState(safe_cast<WUX::FrameworkElement ^>(target));
    }
}

WUXM::IComponentConnector ^
VisualVoicemailPanel::GetBindingConnector(int id,
                                          Object ^target)
{
    if (id != 2)
    {
        return nullptr;
    }
    Platform::WeakReference weak(this);
    return WithMenu(
        ref new ItemView(
            safe_cast<WUX::FrameworkElement ^>(target),
            [weak](ItemView ^view)
            {
                auto item = dynamic_cast<VoicemailItem ^>(view->Item);
                auto self = weak.Resolve<VisualVoicemailPanel>();
                if (!item || !self)
                {
                    return;
                }
                if (auto picture = view->Get<People::PersonPicture>(3))
                {
                    picture->Show(item->PersonContact);
                }
                view->Text(12, item->VoiceMailIdentifier);
                view->Text(13, item->VoiceMailDetails);
                view->Text(14, item->MoreDetails);
                view->Text(15, item->RemainingPlaybackTime());
                if (auto text = view->Get<TextBlock>(12))
                {
                    text->FontWeight = item->message.heard
                                           ? Windows::UI::Text::FontWeights::Normal
                                           : Windows::UI::Text::FontWeights::SemiBold;
                }
                if (auto text = view->Get<TextBlock>(13))
                {
                    if (auto style = Convert<WUX::Style>(
                            L"VisualVoicemailItemDetailsStyleConverter", item->message.heard))
                    {
                        text->Style = style;
                    }
                    // The accent color of a new message can't be read on the selected one.
                    auto position = view->Get<TextBlock>(15);
                    if (item->IsSelected && position)
                    {
                        text->Foreground = position->Foreground;
                    }
                    else
                    {
                        text->ClearValue(TextBlock::ForegroundProperty);
                    }
                }
                if (auto text = view->Get<TextBlock>(14))
                {
                    if (auto style = Convert<WUX::Style>(
                            L"VisualVoicemailItemDetailsStyleConverter", item->message.heard))
                    {
                        text->Style = style;
                    }
                }
                view->Show(4, item->IsSelected);
                view->Show(14, !item->IsSelected);
                view->Show(15, item->IsSelected);
                view->Show(6, !item->IsPlaying);
                view->Show(7, item->IsPlaying);
                view->Get<WUXC::Button>(9)->IsEnabled = !item->message.number.empty();
                view->Get<WUXC::Button>(11)->IsEnabled = !item->message.number.empty();
                if (auto slider = view->Get<WUXC::Slider>(5))
                {
                    if (!slider->Tag)
                    {
                        slider->Tag = true;
                        slider->Maximum = 100;
                        slider->ValueChanged +=
                            ref new WUXC::Primitives::RangeBaseValueChangedEventHandler(
                                self, &VisualVoicemailPanel::OnSlider);
                    }
                    slider->Value = item->SliderPosition();
                }
            },
            [weak](ItemView ^view, int id)
            {
                auto item = dynamic_cast<VoicemailItem ^>(view->Item);
                auto self = weak.Resolve<VisualVoicemailPanel>();
                if (!item || !self)
                {
                    return;
                }
                switch (id)
                {
                case 6:
                    self->Play(item);
                    break;
                case 7:
                    self->Stop(false);
                    break;
                case 8:
                    item->Delete->Execute(nullptr);
                    break;
                case 9:
                    item->Call();
                    break;
                case 10:
                    item->Share->Execute(nullptr);
                    break;
                case 11:
                    item->GoToContactCard();
                    break;
                }
            }),
        [weak](ItemView ^view)
        {
            auto self = weak.Resolve<VisualVoicemailPanel>();
            if (!self || !self->m_model || self->m_model->IsInSelectionMode())
            {
                return false;
            }
            if (safe_cast<VoicemailItem ^>(view->Item)->IsPlaying)
            {
                self->Stop(false);
            }
            return true;
        });
}

void
VisualVoicemailPanel::Play(VoicemailItem ^item)
{
    if (m_playing != item)
    {
        Stop(true);
        m_playing = item;
        Platform::WeakReference weak(this);
        item->Fetch(
            [weak, item](std::wstring path)
            {
                auto self = weak.Resolve<VisualVoicemailPanel>();
                if (!self || self->m_playing != item)
                {
                    return;
                }
                if (path.empty())
                {
                    self->Stop(true);
                }
                else
                {
                    self->Open(item, path);
                }
            });
    }
    else
    {
        m_player->Play();
    }
    item->SetPlaying(true);
    m_model->SetHeard(item);
    m_timer->Start();
}

void
VisualVoicemailPanel::Open(VoicemailItem ^item,
                           std::wstring const &path)
{
    Platform::WeakReference weak(this);
    concurrency::create_task(Windows::Storage::StorageFile::GetFileFromPathAsync(Str(path)))
        .then([](Windows::Storage::StorageFile ^file) { return file->OpenReadAsync(); })
        .then(
            [weak, item](
                concurrency::task<Windows::Storage::Streams::IRandomAccessStreamWithContentType ^>
                    opened)
            {
                auto self = weak.Resolve<VisualVoicemailPanel>();
                if (!self || self->m_playing != item)
                {
                    return;
                }
                try
                {
                    auto stream = opened.get();
                    self->m_player->Open(stream);
                }
                catch (Platform::Exception ^)
                {
                    self->Stop(true);
                }
            },
            concurrency::task_continuation_context::use_current());
}

void
VisualVoicemailPanel::Stop(bool reset)
{
    m_timer->Stop();
    if (!m_playing)
    {
        return;
    }
    auto item = m_playing;
    if (reset)
    {
        m_playing = nullptr;
        m_player->Close();
        item->SetPosition(0, 0);
        item->CleanUp();
    }
    else
    {
        m_player->Pause();
    }
    item->SetPlaying(false);
}

void
VisualVoicemailPanel::OnTick(Object ^,
                             Object ^)
{
    if (m_playing && m_player->Length())
    {
        m_playing->SetPosition(m_player->Position(), m_player->Length());
    }
}

/*++

Routine Description:

    Moved by hand if it is not where the message is.

--*/

void
VisualVoicemailPanel::OnSlider(Object ^,
                               WUXC::Primitives::RangeBaseValueChangedEventArgs ^args)
{
    if (!m_playing || !m_playing->total || fabs(args->NewValue - m_playing->SliderPosition()) < 0.5)
    {
        return;
    }
    m_player->SetPosition(static_cast<long long>(args->NewValue / 100 * m_playing->total));
}

void
VisualVoicemailPanel::OnSpeaker(Object ^sender,
                                WUX::RoutedEventArgs ^)
{
    auto button = safe_cast<WUXC::AppBarToggleButton ^>(sender);
    m_player->SetSpeaker(button->IsChecked && button->IsChecked->Value);
    button->IsChecked = m_player->SpeakerOn();
}

void
VisualVoicemailPanel::OnSelection(Object ^sender,
                                  WUXC::SelectionChangedEventArgs ^)
{
    if (!m_model)
    {
        return;
    }
    auto list = safe_cast<WUXC::ListView ^>(sender);
    if (m_model->IsInSelectionMode())
    {
        m_model->SetSelection(list->SelectedItems);
        return;
    }
    auto item = dynamic_cast<VoicemailItem ^>(list->SelectedItem);
    if (item == m_open)
    {
        return;
    }
    Stop(true);
    if (m_open)
    {
        m_open->SetSelected(false);
    }
    m_open = item;
    if (item)
    {
        item->SetSelected(true);
    }
}

void
VisualVoicemailPanel::OnDataContext(WUX::FrameworkElement ^,
                                    WUX::DataContextChangedEventArgs ^args)
{
    auto model = dynamic_cast<VisualVoicemailViewModel ^>(args->NewValue);
    if (!model || model == m_model)
    {
        return;
    }
    m_model = model;
    auto app = App();
    m_parts.Get<WUXC::ListView>(22)->ItemsSource = model->List;
    m_parts.Command(20, model->DialVoicemail);
    m_parts.Command(24, model->DialVoicemail);
    m_parts.Command(25, app->LaunchPhonebook);
    m_parts.Command(26, model->DeleteSelectedVoicemails);
    m_parts.Command(27, model->CancelSelectionMode);
    m_parts.Command(32, model->SelectVoicemails);
    m_parts.Command(33, model->DeleteAll);
    m_parts.Command(34, app->LaunchLinkLines);
    m_parts.Command(35, app->LaunchLinkLines);
    m_parts.Command(36, app->LaunchSettings);
    m_parts.Text(37, CallsApp::Text(L"IDS_VVM_LEGACY_NAME"));
    m_parts.Text(38, CallsApp::Text(L"IDS_VVM_LEGACY_COUNT_UNKNOWN"));
    Platform::WeakReference weak(this);
    model->stopPlaying = [weak]
    {
        if (auto self = weak.Resolve<VisualVoicemailPanel>())
        {
            self->Stop(true);
        }
    };
    m_bindings->On({L"ShowDialVoicemailOption"},
                   [weak]
                   {
                       auto self = weak.Resolve<VisualVoicemailPanel>();
                       self->m_parts.Show(20, self->m_model->ShowDialVoicemailOption());
                   });
    m_bindings->On({L"IsListEmpty"},
                   [weak]
                   {
                       auto self = weak.Resolve<VisualVoicemailPanel>();
                       self->m_parts.Show(21, self->m_model->IsListEmpty());
                   });
    m_bindings->On({L"EmptyListText"},
                   [weak]
                   {
                       auto self = weak.Resolve<VisualVoicemailPanel>();
                       self->m_parts.Text(21, self->m_model->EmptyListText());
                   });
    m_bindings->On({L"ListSelectionMode"},
                   [weak]
                   {
                       auto self = weak.Resolve<VisualVoicemailPanel>();
                       self->m_parts.Get<WUXC::ListView>(22)->SelectionMode =
                           self->m_model->ListSelectionMode();
                   });
    auto update = [weak]
    {
        if (auto self = weak.Resolve<VisualVoicemailPanel>())
        {
            self->UpdateCommandBar();
        }
    };
    m_bindings->On({L"IsInSelectionMode", L"MultiSelectAvailability"}, update);
    m_appBindings->On({L"VoicemailCount", L"IsInLinkedTileMode"}, update);
    m_bindings->Set(model);
    m_appBindings->Set(app);
}

void
VisualVoicemailPanel::UpdateCommandBar()
{
    auto selecting = m_model->IsInSelectionMode();
    m_parts.Show(24, !selecting);
    m_parts.Show(25, !selecting);
    m_parts.Show(26, selecting);
    m_parts.Show(27, selecting);
    m_parts.Show(28, !selecting);
    m_parts.Show(32, m_model->MultiSelectAvailability());
    m_parts.Show(33, m_model->MultiSelectAvailability());
    m_parts.Show(34, !selecting && HasTwoSims() && !App()->IsInLinkedTileMode());
    m_parts.Show(35, !selecting && HasTwoSims() && App()->IsInLinkedTileMode());
    m_parts.Show(36, !selecting);
    if (auto speaker = m_parts.Get<WUXC::AppBarToggleButton>(28))
    {
        speaker->IsChecked = m_player->SpeakerOn();
    }
    ShowVoicemailCount(m_parts, 24, 29, 30, 31);
}

VisualVoicemailContentDialog::VisualVoicemailContentDialog(VisualVoicemailViewModel ^model)
    : m_model(model)
{
    LOAD(L"Views/VisualVoicemailContentDialog");
    DataContext = model;
    PrimaryButtonText = CallsApp::Text(L"IDS_VVMWIZ_TUI_SETUP_DONE");
    SecondaryButtonText = CallsApp::Text(L"IDS_VVMWIZ_TUI_SETUP_CANCEL");
    IsPrimaryButtonEnabled = false;
    m_parts.Show(3, !model->passwordRefused);
    m_parts.Show(4, model->passwordRefused);
    m_parts.Show(5, model->passwordRefused);
    PrimaryButtonClick += ref new WF::TypedEventHandler<WUXC::ContentDialog ^,
                                                        WUXC::ContentDialogButtonClickEventArgs ^>(
        this, &VisualVoicemailContentDialog::OnDone);
    SecondaryButtonClick +=
        ref new WF::TypedEventHandler<WUXC::ContentDialog ^,
                                      WUXC::ContentDialogButtonClickEventArgs ^>(
            this, &VisualVoicemailContentDialog::OnCancel);
}

void
VisualVoicemailContentDialog::Connect(int id,
                                      Object ^target)
{
    m_parts.all[id] = target;
    if (id == 7)
    {
        safe_cast<WUXC::PasswordBox ^>(target)->PasswordChanged +=
            ref new RoutedEventHandler(this, &VisualVoicemailContentDialog::OnPassword);
    }
}

void
VisualVoicemailContentDialog::OnPassword(Object ^sender,
                                         WUX::RoutedEventArgs ^)
{
    IsPrimaryButtonEnabled = !safe_cast<WUXC::PasswordBox ^>(sender)->Password->IsEmpty();
}

void
VisualVoicemailContentDialog::OnDone(WUXC::ContentDialog ^,
                                     WUXC::ContentDialogButtonClickEventArgs ^args)
{
    m_model->SavePassword(m_parts.Get<WUXC::PasswordBox>(7)->Password);
    if (!m_model->passwordRefused)
    {
        return;
    }
    args->Cancel = true;
    m_parts.Show(3, false);
    m_parts.Show(4, true);
    m_parts.Show(5, true);
}

} // namespace Views

} // namespace CallsApp
