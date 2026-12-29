/*++

Module Name:

    MainPage.cpp

Abstract:

    The main page with its tabs.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "ViewHelpers.h"

namespace CallsApp
{
namespace Views
{
MainPage::MainPage()
{
    NavigationCacheMode = WUX::Navigation::NavigationCacheMode::Required;
    m_model = ref new MainPageViewModel();
    m_bindings = ref new Bindings();
    m_appBindings = ref new Bindings();
    LOAD(L"Views/MainPage");
    DataContext = m_model;
    FindName(L"phonePivot");
    UpdateTabs();
    Platform::WeakReference weak(this);
    App()->phoneChanged = [weak]
    {
        if (auto self = weak.Resolve<MainPage>())
        {
            self->m_model->OnPhoneChanged();
        }
    };
    m_bindings->On({L"CurrentTabIndex"}, [weak] { weak.Resolve<MainPage>()->ShowPanel(); });
    m_bindings->On({L"MainPageBrandingText"},
                   [weak]
                   {
                       auto self = weak.Resolve<MainPage>();
                       auto several = App()->HasMultipleLines();
                       self->FindName(several ? L"linePickerDropdown" : L"brandingText");
                       self->m_parts.Show(9, several);
                       self->m_parts.Show(8, !several);
                       self->m_parts.Text(8, self->m_model->MainPageBrandingText());
                   });
    m_appBindings->On({L"DoesLineSupportingDialExist", L"IsVisualVoicemailEnabled"},
                      [weak] { weak.Resolve<MainPage>()->UpdateTabs(); });
    m_appBindings->On({L"DisplayColor"}, [weak] { weak.Resolve<MainPage>()->ApplyColor(); });
    m_bindings->Set(m_model);
    m_appBindings->Set(App());
    auto back = ref new Bindings();
    back->On({L"ShouldShowBackButton", L"FilteringOn"},
             [weak]
             {
                 if (auto self = weak.Resolve<MainPage>())
                 {
                     self->m_parts.Show(6, self->m_model->CallHistoryVM->ShouldShowBackButton());
                 }
             });
    back->Set(m_model->CallHistoryVM);
}

void
MainPage::Connect(int id,
                  Object ^target)
{
    m_parts.all[id] = target;
    if (id == 6)
    {
        safe_cast<WUXC::Button ^>(target)->Click +=
            ref new RoutedEventHandler(this, &MainPage::OnBack);
    }
}

void
MainPage::OnNavigatedTo(WUX::Navigation::NavigationEventArgs ^args)
{
    if (auto tab = dynamic_cast<Platform::IBox<int> ^>(args->Parameter))
    {
        if (static_cast<unsigned>(tab->Value) < m_parts.Get<WUXC::Pivot>(5)->Items->Size)
        {
            m_model->SetCurrentTabIndex(tab->Value);
        }
    }

    //
    // On return from Settings, the active tab may still be selected.
    // Refresh its picker preference even when there is no tab change.
    //
    switch (static_cast<Tab>(m_model->CurrentTabIndex()))
    {
    case Tab::CallHistory:
        m_model->CallHistoryVM->YellowPageVM->CheckProvider();
        break;

    case Tab::Dialer:
        m_model->DialerVM()->YellowPageVM->CheckProvider();
        break;

    default:
        break;
    }
}

WUXC::PivotItem ^
MainPage::AddTab(Tab tab,
                 String ^name,
                 wchar_t const *glyph,
                 wchar_t const *automationId)
{
    using WUX::Automation::AutomationProperties;
    auto header = ref new Controls::TabHeaderTemplate();
    if (auto text = Resource(glyph))
    {
        header->SetValue(Controls::TabHeaderTemplate::GlyphProperty, text);
    }
    auto item = ref new WUXC::PivotItem();
    item->Name = name;
    item->Header = header;
    item->IsTabStop = false;
    AutomationProperties::SetAutomationId(item, ref new String(automationId));
    AutomationProperties::SetName(item, m_model->GetPivotAutomationName(tab));
    m_parts.Get<WUXC::Pivot>(5)->Items->Append(item);
    return item;
}

void
MainPage::UpdateTabs()
{
    auto pivot = m_parts.Get<WUXC::Pivot>(5);
    auto remove = [this, pivot](WUXC::PivotItem ^tab) -> WUXC::PivotItem ^
    {
        unsigned index;
        if (!tab || !pivot->Items->IndexOf(tab, &index))
        {
            return nullptr;
        }
        if (pivot->SelectedIndex >= static_cast<int>(index))
        {
            m_model->SetCurrentTabIndex(0);
        }
        pivot->Items->RemoveAt(index);
        return nullptr;
    };
    auto voicemail = m_model->ShouldShowDialer() && App()->IsVisualVoicemailEnabled();
    if (!voicemail)
    {
        m_voicemailTab = remove(m_voicemailTab);
    }
    if (!m_model->ShouldShowDialer())
    {
        m_dialerTab = remove(m_dialerTab);
    }
    else if (!m_dialerTab)
    {
        m_dialerTab = AddTab(Tab::Dialer, L"dialerTab", L"DialpadGlyph", L"DialerTab");
    }
    if (!voicemail || m_voicemailTab)
    {
        return;
    }
    m_voicemailTab =
        AddTab(Tab::VisualVoicemail, L"visualVoicemailTab", L"MemoGlyph", L"VisualVoicemailTab");
    auto bind = [this](WUX::DependencyProperty ^property, wchar_t const *converter)
    {
        auto binding = ref new WUXD::Binding();
        binding->Path = ref new WUX::PropertyPath(L"UnheardVoicemailCount");
        binding->Source = m_model;
        binding->Converter = dynamic_cast<WUXD::IValueConverter ^>(Resource(converter));
        safe_cast<Controls::TabHeaderTemplate ^>(m_voicemailTab->Header)
            ->SetBinding(property, binding);
    };
    bind(Controls::TabHeaderTemplate::BadgeTextProperty, L"intToBadgeTextConverter");
    bind(Controls::TabHeaderTemplate::BadgeVisibilityProperty, L"intToBadgeVisibilityConverter");
}

/*++

Routine Description:

    The contents of a tab are made when it is first shown.

--*/

void
MainPage::ShowPanel()
{
    switch (static_cast<Tab>(m_model->CurrentTabIndex()))
    {
    case Tab::CallHistory:
        FindName(L"callHistoryPanel");
        break;
    case Tab::SpeedDial:
        FindName(L"favoritesPanel");
        break;
    case Tab::Dialer:
        if (m_dialerTab && !m_dialerTab->Content)
        {
            m_dialerTab->Content = ref new DialerPanel(m_model->DialerVM());
        }
        break;
    case Tab::VisualVoicemail:
        if (!m_voicemailTab)
        {
            break;
        }
        if (!m_voicemailTab->Content)
        {
            auto panel = ref new VisualVoicemailPanel();
            panel->DataContext = m_model->VisualVoicemailVM();
            m_voicemailTab->Content = panel;
        }
        AskPassword();
        break;
    }
}

void
MainPage::AskPassword()
{
    if (m_asking || !m_model->VisualVoicemailVM()->IsPasswordSetupPopupVisible())
    {
        return;
    }
    m_asking = true;
    auto dialog = ref new VisualVoicemailContentDialog(m_model->VisualVoicemailVM());
    Platform::WeakReference weak(this);
    concurrency::create_task(dialog->ShowAsync())
        .then(
            [weak](concurrency::task<WUXC::ContentDialogResult> shown)
            {
                try
                {
                    shown.get();
                }
                catch (Platform::Exception ^)
                {
                }
                if (auto self = weak.Resolve<MainPage>())
                {
                    self->m_asking = false;
                }
            },
            concurrency::task_continuation_context::use_current());
}

/*++

Routine Description:

    The colour of the SIM in use.

--*/

void
MainPage::ApplyColor()
{
    if ((ref new Windows::UI::ViewManagement::AccessibilitySettings())->HighContrast)
    {
        return;
    }
    auto color = App()->DisplayColor();
    for (auto name :
         {L"TabAccentForegroundColor", L"AccentButtonBackgroundBrush",
          L"KeypadButtonPressedBackgroundBrush", L"InlineHighlightBrush",
          L"SliderThumbForegroundThemeBrush", L"SliderTrackDecreasePressedBackgroundThemeBrush",
          L"SliderTrackPressedBackgroundThemeBrush", L"SliderTrackDecreaseBackgroundThemeBrush"})
    {
        if (auto brush = dynamic_cast<WUX::Media::SolidColorBrush ^>(Resource(name)))
        {
            brush->Color = color;
        }
    }
}

} // namespace Views

} // namespace CallsApp
