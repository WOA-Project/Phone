/*++

Module Name:

    Host.cpp

Abstract:

    The window: the conversations on the left, what was chosen on the right.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "TypeInfo.h"
#include "Views.h"

using Windows::System::VirtualKey;

namespace Microsoft::Apps::Messaging
{
namespace Views
{
enum
{
    RootGrid = 2,
    Split = 3,
};

static double const twoPanes = 700;
static double const masterWidth = 320;
static wchar_t const landing[] = L"Microsoft.Apps.Messaging.Views.LandingPage";

SplitViewHost::SplitViewHost()
{
    LOAD(L"SplitViewHost");
    m_master = ref new WUXC::Frame();
    m_detail = ref new WUXC::Frame();
    auto split = p.Get<WUXC::SplitView>(Split);
    split->DisplayMode = WUXC::SplitViewDisplayMode::Inline;
    split->Pane = m_master;
    split->Content = m_detail;
    split->IsPaneOpen = true;
    Platform::WeakReference weak(this);
    SizeChanged += ref new WUX::SizeChangedEventHandler(
        [weak](Object ^, WUX::SizeChangedEventArgs ^)
        {
            if (auto self = weak.Resolve<SplitViewHost>())
            {
                self->Update();
            }
        });
    KeyDown += ref new WUX::Input::KeyEventHandler(this, &SplitViewHost::OnKey);
    m_detail->Navigate(PageType(landing));
}

bool
SplitViewHost::IsWide()
{
    return ActualWidth >= twoPanes;
}

void
SplitViewHost::Update()
{
    auto split = p.Get<WUXC::SplitView>(Split);
    auto wide = IsWide();
    if (ActualWidth > 0)
    {
        split->OpenPaneLength = wide ? masterWidth : ActualWidth;
    }
    split->IsPaneOpen = wide || !m_open;
    //
    // Two pages have no button of their own to go back.
    //
    using Windows::UI::Core::AppViewBackButtonVisibility;
    auto page = dynamic_cast<WUXC::Page ^>(m_detail->Content);
    auto back = m_open && !m_over && page && !page->FindName(L"BackButton");
    Windows::UI::Core::SystemNavigationManager::GetForCurrentView()->AppViewBackButtonVisibility =
        back ? AppViewBackButtonVisibility::Visible : AppViewBackButtonVisibility::Collapsed;
}

void
SplitViewHost::ShowMaster(wchar_t const *page,
                          Object ^parameter)
{
    m_master->Navigate(PageType(page), parameter);
    Update();
}

void
SplitViewHost::ShowDetail(wchar_t const *page,
                          Object ^parameter,
                          bool fresh)
{
    m_open = true;
    m_detail->Navigate(PageType(page), parameter);
    if (fresh)
    {
        m_detail->BackStack->Clear();
    }
    Update();
}

void
SplitViewHost::CloseDetail()
{
    if (!m_open)
    {
        return;
    }
    m_open = false;
    m_detail->Navigate(PageType(landing));
    m_detail->BackStack->Clear();
    Update();
}

void
SplitViewHost::ShowList()
{
    while (m_master->CanGoBack)
    {
        m_master->GoBack();
    }
    CloseDetail();
}

void
SplitViewHost::ShowOver(ContentItem ^item)
{
    auto grid = p.Get<WUXC::Grid>(RootGrid);
    auto viewer = ref new ImmersiveContentViewer(item);
    Platform::WeakReference weak(this);
    viewer->close = [weak]
    {
        if (auto self = weak.Resolve<SplitViewHost>())
        {
            self->Back();
        }
    };
    m_over = viewer;
    grid->Children->Append(viewer);
    Update();
}

/*++

Routine Description:

    Leaves what is on top: a picture, then the page on the right, then the search.

--*/

bool
SplitViewHost::Back()
{
    if (m_over)
    {
        auto children = p.Get<WUXC::Grid>(RootGrid)->Children;
        unsigned at;
        if (children->IndexOf(m_over, &at))
        {
            children->RemoveAt(at);
        }
        m_over = nullptr;
        Update();
        return true;
    }
    if (m_open)
    {
        auto page = dynamic_cast<PageBase ^>(m_detail->Content);
        if (page && page->GoBack())
        {
            return true;
        }
        if (m_detail->CanGoBack)
        {
            m_detail->GoBack();
            Update();
        }
        else
        {
            CloseDetail();
        }
        return true;
    }
    auto page = dynamic_cast<PageBase ^>(m_master->Content);
    if (page && page->GoBack())
    {
        return true;
    }
    if (m_master->CanGoBack)
    {
        m_master->GoBack();
        Update();
        return true;
    }
    return false;
}

void
SplitViewHost::OnKey(Object ^,
                     WUX::Input::KeyRoutedEventArgs ^args)
{
    using Windows::UI::Core::CoreVirtualKeyStates;
    if (args->Handled)
    {
        return;
    }
    if (args->Key == VirtualKey::Escape)
    {
        args->Handled = Back();
        return;
    }
    auto control =
        (static_cast<unsigned>(WUX::Window::Current->CoreWindow->GetKeyState(VirtualKey::Control)) &
         static_cast<unsigned>(CoreVirtualKeyStates::Down)) != 0;
    for (auto frame : {m_detail, m_master})
    {
        auto page = dynamic_cast<PageBase ^>(frame->Content);
        if (page && page->OnShortcut(args->Key, control))
        {
            args->Handled = true;
            return;
        }
    }
}
} // namespace Views
} // namespace Microsoft::Apps::Messaging
