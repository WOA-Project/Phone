/*++

Module Name:

    App.cpp

Abstract:

    The app: its start, its windows, links, tasks and the back button.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "AppInternal.h"

namespace CallsApp
{

using Arguments = std::map<std::wstring, std::wstring>;

static Arguments
ReadArguments(std::wstring const &text)
{
    Arguments result;
    if (text.empty())
    {
        return result;
    }
    try
    {
        auto decoder = ref new WF::WwwFormUrlDecoder(Str(text[0] == L'?' ? text.substr(1) : text));
        for (unsigned i = 0; i < decoder->Size; i++)
        {
            auto entry = decoder->GetAt(i);
            result[Std(entry->Name)] = Std(entry->Value);
        }
    }
    catch (Platform::Exception ^)
    {
    }
    return result;
}

static bool
StartsWith(std::wstring const &text,
           wchar_t const *with)
{
    return _wcsnicmp(text.c_str(), with, wcslen(with)) == 0;
}

ref class PhoneApplication sealed : WUX::Application,
                                    WUXM::IXamlMetadataProvider,
                                    WUXM::IComponentConnector
{
  internal:
    PhoneApplication()
    {
        //
        // Windows loads App.xaml by itself.
        //
        Suspending += ref new WUX::SuspendingEventHandler(this, &PhoneApplication::OnSuspending);
    }

  public:
    virtual void
        Connect(int,
                Object ^){}[Windows::Foundation::Metadata::DefaultOverload] virtual WUXM::IXamlType
        ^ GetXamlType(WUXI::TypeName type)
    {
        return FindType(type.Name);
    }

    virtual WUXM::IXamlType ^GetXamlType(String ^name)
    {
        return FindType(name);
    }

  virtual Platform::Array<WUXM::XmlnsDefinition> ^
      GetXmlnsDefinitions() { return ref new Platform::Array<WUXM::XmlnsDefinition>(0); }

      protected : virtual void OnLaunched(LaunchActivatedEventArgs ^args) override
    {
        auto text = args->Arguments ? Std(args->Arguments) : L"";
        auto restore = args->PreviousExecutionState == ApplicationExecutionState::Terminated;
        Begin(
            [this, text, restore]
            {
                if (StartsWith(text, L"PromptBeforeCall") || StartsWith(text, L"EditBeforeCall"))
                {
                    ShowPrompt(ReadArguments(Query(text)));
                    return;
                }
                ShowMain(ReadArguments(text), restore);
            });
    }

    virtual void
    OnActivated(IActivatedEventArgs ^args) override
    {
        if (args->Kind == ActivationKind::Protocol)
        {
            auto uri = Std(safe_cast<ProtocolActivatedEventArgs ^>(args)->Uri->RawUri);
            Begin([this, uri] { OpenUri(uri); });
        }
        else if (args->Kind == ActivationKind::ToastNotification)
        {
            auto text = Std(safe_cast<ToastNotificationActivatedEventArgs ^>(args)->Argument);
            Begin([this, text] { ShowMain(ReadArguments(text), false); });
        }
        else
        {
            Begin([this] { ShowMain({}, false); });
        }
    }

    virtual void
    OnBackgroundActivated(BackgroundActivatedEventArgs ^args) override
    {
        RunTask(args);
    }

  private:
    WUXC::Frame ^m_frame;

    static std::wstring
    Query(std::wstring const &text)
    {
        auto mark = text.find(L'?');
        return mark == std::wstring::npos ? L"" : text.substr(mark + 1);
    }

    //
    // Everything the pages show is read before the first one.
    //
    void
    Begin(std::function<void()> show)
    {
        if (m_frame)
        {
            show();
            WUX::Window::Current->Activate();
            return;
        }
        m_frame = ref new WUXC::Frame();
        m_frame->Navigated +=
            ref new WUX::Navigation::NavigatedEventHandler(this, &PhoneApplication::OnNavigated);
        //
        // The original asks the context of the view, which has no value yet at this point on 29712.
        //
        using Windows::ApplicationModel::Resources::Core::ResourceContext;
        if (ResourceContext::GetForViewIndependentUse()->QualifierValues->Lookup(
                L"LayoutDirection") == L"RTL")
        {
            m_frame->FlowDirection = WUX::FlowDirection::RightToLeft;
        }
        WUX::Window::Current->Content = m_frame;
        Windows::UI::Core::SystemNavigationManager::GetForCurrentView()->BackRequested +=
            ref new WF::EventHandler<Windows::UI::Core::BackRequestedEventArgs ^>(
                this, &PhoneApplication::OnBack);
        SetNavigation();
        CallsApp::App()->Start().then(
            [show]
            {
                show();
                WUX::Window::Current->Activate();
                RegisterTasks();
            },
            concurrency::task_continuation_context::use_current());
    }

    void
    Open(wchar_t const *page,
         Object ^parameter)
    {
        m_frame->Navigate(PageType(page), parameter);
    }

    void
    SetNavigation()
    {
        auto &go = Go();
        go.main = [this](Tab tab) { ShowTab(static_cast<int>(tab)); };
        go.details = [this](Object ^item) { Open(L"CallsApp.Views.CallDetailsPage", item); };
        go.chat = [this](Object ^item) { Open(L"CallsApp.Views.RealTimeTextChatCardPage", item); };
        go.linePicker = [this](String ^title, std::function<void(GUID const &)> chosen)
        {
            Open(L"CallsApp.Views.LinePickerPage", ref new Views::LinePickerRequest(title, chosen));
        };
        go.linkLines = [this] { Open(L"CallsApp.Views.LinkLinesPage", nullptr); };
        go.settings = [this](String ^argument) { Open(L"CallsApp.Views.SettingsPage", argument); };
        go.editBeforeCall = [this](std::wstring const &number, std::wstring const &name)
        {
            Open(L"CallsApp.Views.PromptBeforeCall",
                 ref new PromptBeforeCallViewModel(number, name));
        };
        go.back = [this] { GoBack(); };
        go.close = [this]
        {
            if (!GoBack())
            {
                concurrency::create_task(
                    Windows::UI::ViewManagement::ApplicationView::GetForCurrentView()
                        ->TryConsolidateAsync())
                    .then(
                        [](concurrency::task<bool> done)
                        {
                            try
                            {
                                done.get();
                            }
                            catch (Platform::Exception ^)
                            {
                            }
                        });
            }
        };
    }

    void
    ShowTab(int tab)
    {
        if (auto main = dynamic_cast<Views::MainPage ^>(m_frame->Content))
        {
            main->Model()->SetCurrentTabIndex(tab);
            return;
        }
        Open(L"CallsApp.Views.MainPage", tab);
        m_frame->BackStack->Clear();
    }

    void
    ShowMain(Arguments arguments,
             bool restore)
    {
        GUID line;
        if (arguments.count(L"LineId") &&
            SUCCEEDED(IIDFromString(arguments[L"LineId"].c_str(), &line)))
        {
            CallsApp::App()->SetLaunchLine(line);
        }
        auto tab = arguments.count(L"NotificationPivotId")
                       ? _wtoi(arguments[L"NotificationPivotId"].c_str())
                   : arguments.count(L"InitialPivotId")
                       ? _wtoi(arguments[L"InitialPivotId"].c_str())
                       : -1;
        auto app = CallsApp::App();
        if (restore && tab < 0)
        {
            if (auto saved = app->Setting(L"CurrentPivotId"))
            {
                tab = _wtoi(saved->Data());
            }
        }
        auto main = dynamic_cast<Views::MainPage ^>(m_frame->Content);
        if (!main || tab >= 0)
        {
            ShowTab((std::max)(tab, 0));
        }
        main = dynamic_cast<Views::MainPage ^>(m_frame->Content);
        if (!main)
        {
            return;
        }
        if (arguments.count(L"PhoneNumber") && arguments.count(L"AddToFavorites"))
        {
            app->addToSpeedDial(SpeedDial{arguments[L"DisplayName"], arguments[L"PhoneNumber"], L"",
                                          arguments[L"ContactId"]});
        }
        else if (arguments.count(L"PhoneNumber"))
        {
            main->Model()->DialerVM()->SetNumber(arguments[L"PhoneNumber"]);
        }
        else if (restore)
        {
            if (auto number = app->Setting(L"Accumulator"))
            {
                main->Model()->DialerVM()->SetNumber(Std(number));
            }
        }
    }

    //
    // Links never dial by themselves.
    //
    void
    ShowPrompt(Arguments arguments)
    {
        auto number = arguments[L"PhoneNumber"];
        if (number.empty() && arguments.count(L"UrlParams"))
        {
            number = NumberOf(arguments[L"UrlParams"]);
        }
        Go().editBeforeCall(number, arguments[L"DisplayName"]);
    }

    static std::wstring
    NumberOf(std::wstring uri)
    {
        auto colon = uri.find(L':');
        if (colon != std::wstring::npos)
        {
            uri.erase(0, colon + 1);
        }
        while (!uri.empty() && uri[0] == L'/')
        {
            uri.erase(0, 1);
        }
        uri = uri.substr(0, uri.find_first_of(L";?"));
        try
        {
            uri = Std(WF::Uri::UnescapeComponent(Str(uri)));
        }
        catch (Platform::Exception ^)
        {
        }
        return uri;
    }

    void
    OpenUri(std::wstring const &uri)
    {
        if (StartsWith(uri, L"tel:") || StartsWith(uri, L"callto:"))
        {
            Arguments arguments;
            arguments[L"UrlParams"] = uri;
            ShowPrompt(arguments);
            return;
        }
        auto rest = uri.substr((std::min)(uri.size(), uri.find(L':') + 1));
        if (StartsWith(rest, L"settings"))
        {
            Go().settings(Str(Query(rest)));
            m_frame->BackStack->Clear();
        }
        else if (StartsWith(rest, L"EditBeforeCall"))
        {
            ShowPrompt(ReadArguments(Query(rest)));
        }
        else
        {
            ShowMain(ReadArguments(Query(rest)), false);
        }
    }

    bool
    GoBack()
    {
        if (auto page = dynamic_cast<Common::PageBase ^>(m_frame->Content))
        {
            if (page->HandleGoBack())
            {
                return true;
            }
        }
        if (m_frame->CanGoBack)
        {
            m_frame->GoBack();
            return true;
        }
        //
        // Opened by a link: the main page was never there.
        //
        if (dynamic_cast<Views::SettingsPage ^>(m_frame->Content))
        {
            ShowTab(0);
            return true;
        }
        return false;
    }

    void
    OnBack(Object ^,
           Windows::UI::Core::BackRequestedEventArgs ^args)
    {
        if (!args->Handled)
        {
            args->Handled = GoBack();
        }
    }

    //
    // Pages for one question are not come back to.
    //
    void
    OnNavigated(Object ^,
                WUX::Navigation::NavigationEventArgs ^args)
    {
        if (args->NavigationMode != WUX::Navigation::NavigationMode::New)
        {
            return;
        }
        auto stack = m_frame->BackStack;
        for (auto i = stack->Size; i-- > 0;)
        {
            auto name = stack->GetAt(i)->SourcePageType.Name;
            if (name == L"CallsApp.Views.LinePickerPage" ||
                name == L"CallsApp.Views.PromptBeforeCall" ||
                name == L"CallsApp.Views.RealTimeTextChatCardPage")
            {
                stack->RemoveAt(i);
            }
        }
    }

    void
    OnSuspending(Object ^,
                 SuspendingEventArgs ^)
    {
        auto main = m_frame ? dynamic_cast<Views::MainPage ^>(m_frame->Content) : nullptr;
        if (!main)
        {
            return;
        }
        CallsApp::App()->SetSetting(L"CurrentPivotId", main->Model()->CurrentTabIndex().ToString());
        CallsApp::App()->SetSetting(L"Accumulator", main->Model()->CurrentTabIndex() ==
                                                            static_cast<int>(Tab::Dialer)
                                                        ? Str(main->Model()->DialerVM()->Number())
                                                        : L"");
    }
};

} // namespace CallsApp

int
main(Platform::Array<Platform::String ^> ^)
{
    WUX::Application::Start(ref new WUX::ApplicationInitializationCallback(
        [](WUX::ApplicationInitializationCallbackParams ^)
        { ref new CallsApp::PhoneApplication(); }));
    return 0;
}
