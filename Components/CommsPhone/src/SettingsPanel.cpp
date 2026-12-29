/*++

Module Name:

    SettingsPanel.cpp

Abstract:

    The settings of the app.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "ViewHelpers.h"
#include "YellowPageSupport.h"

namespace CallsApp
{
namespace Views
{
//
// An app that can look up numbers.
//
ref class LookupApp sealed : Bindable
{
  internal:
    LookupApp(String ^family,
              String ^text)
        : id(family),
          name(text)
    {
    }

    String ^id;
    String ^name;
};

SettingsPanel::SettingsPanel()
{
    LOAD(L"Views/SettingsPanel");
}

void
SettingsPanel::Connect(int id,
                       Object ^target)
{
    m_parts.all[id] = target;
    switch (id)
    {
    case 9:
    {
        auto version = Windows::ApplicationModel::Package::Current->Id->Version;
        safe_cast<TextBlock ^>(target)->Text =
            Str(Format(L"IDS_APPLICATION_VERSION_FORMAT",
                       {std::to_wstring(version.Major), std::to_wstring(version.Minor),
                        std::to_wstring(version.Build), std::to_wstring(version.Revision)}));
        break;
    }
    case 10:
        safe_cast<WUX::Documents::Hyperlink ^>(target)->NavigateUri =
            ref new WF::Uri(L"https://go.microsoft.com/fwlink/?LinkID=529064");
        break;
    case 11:
        safe_cast<WUX::Documents::Hyperlink ^>(target)->NavigateUri =
            ref new WF::Uri(L"https://go.microsoft.com/fwlink/?LinkID=822631");
        break;
    case 12:
        safe_cast<WUX::Documents::Hyperlink ^>(target)->NavigateUri =
            ref new WF::Uri(L"https://go.microsoft.com/fwlink/?LinkID=521839");
        break;
    case 13:
        safe_cast<WUXC::HyperlinkButton ^>(target)->Click +=
            ref new RoutedEventHandler(this, &SettingsPanel::OnPhoneSettings);
        break;
    case 14:
        safe_cast<WUXC::ComboBox ^>(target)->SelectionChanged +=
            ref new WUXC::SelectionChangedEventHandler(this, &SettingsPanel::OnAppChosen);
        FindApps();
        break;
    case 15:
    {
        auto toggle = safe_cast<WUXC::ToggleSwitch ^>(target);
        toggle->IsOn = App()->IsSmartDialerNameMatchEnabled();
        toggle->Toggled += ref new RoutedEventHandler(this, &SettingsPanel::OnNameMatch);
        break;
    }
    }
}

WUXM::IComponentConnector ^
SettingsPanel::GetBindingConnector(int id,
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
            if (auto app = dynamic_cast<LookupApp ^>(view->Item))
            {
                view->Text(3, app->name);
            }
        },
        nullptr);
}

void
SettingsPanel::FindApps()
{
    Platform::WeakReference weak(this);

    try
    {
        QueryYellowPageSupport(true).then(
            [weak](concurrency::task<YellowPageStatus> result)
            {
                auto self = weak.Resolve<SettingsPanel>();

                try
                {
                    auto status = result.get();
                    if (!self)
                    {
                        return;
                    }

                    auto items = ref new ObjectList();
                    items->Append(ref new LookupApp(
                        ref new String(YellowPageDisableItem),
                        CallsApp::Text(L"IDS_YELLOWPAGEAPPPICKER_ITEM_DISABLE")));

                    for (auto const &handler : status.handlers)
                    {
                        items->Append(ref new LookupApp(Str(handler.family), Str(handler.name)));
                    }

                    self->m_filling = true;
                    auto box = self->m_parts.Get<WUXC::ComboBox>(14);
                    box->ItemsSource = items;
                    box->SelectedIndex = YellowPagePickerIndex(status);
                    self->m_filling = false;
                    self->m_parts.Show(7, status.available);
                }
                catch (Platform::Exception ^)
                {
                    if (self)
                    {
                        self->m_filling = false;
                    }

                    Note(L"Yellow page picker query failed");
                }
            },
            concurrency::task_continuation_context::use_current());
    }
    catch (Platform::Exception ^)
    {
        Note(L"Yellow page picker unavailable");
    }
}

void
SettingsPanel::OnAppChosen(Object ^sender,
                           WUXC::SelectionChangedEventArgs ^)
{
    if (m_filling)
    {
        return;
    }

    auto box = safe_cast<WUXC::ComboBox ^>(sender);
    auto app = dynamic_cast<LookupApp ^>(box->SelectedItem);
    if (!app)
    {
        return;
    }

    try
    {
        WriteYellowPagePreference(SelectYellowPageProvider({Std(app->id), Std(app->name)}));
    }
    catch (Platform::Exception ^)
    {
        Note(L"Yellow page preference unavailable");
    }
}

void
SettingsPanel::ScrollToAppPicker()
{
    if (auto section = m_parts.Get<WUX::UIElement>(7))
    {
        section->StartBringIntoView();
    }
}

SettingsPage::SettingsPage()
{
    LOAD(L"Views/SettingsPage");
}

void
SettingsPage::Connect(int id,
                      Object ^target)
{
    m_parts.all[id] = target;
    if (id == 4)
    {
        safe_cast<WUXC::Button ^>(target)->Click +=
            ref new RoutedEventHandler(this, &SettingsPage::OnBack);
    }
}

void
SettingsPage::OnNavigatedTo(WUX::Navigation::NavigationEventArgs ^args)
{
    auto argument = As<String>(args->Parameter);
    if (argument && Std(argument).find(L"SelectDefaultYellowPageApp") != std::wstring::npos)
    {
        m_parts.Get<SettingsPanel>(3)->ScrollToAppPicker();
    }
}

} // namespace Views

} // namespace CallsApp
