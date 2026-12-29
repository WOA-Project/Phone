/*++

Module Name:

    Store.cpp

Abstract:

    Makes the parts of the call window and hands them out

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#include <functional>
#include "Controller.h"
#include "ControllerNeeds.h"
#include "DeferredCall.h"
#include "EventSinks.h"
#include "IncomingCallPresenter.h"
#include "ListPicker.h"
#include "MinimizedCallPresenter.h"
#include "ProximitySensor.h"
#include "RemindMePresenter.h"
#include "Store.h"
#include "Wrapper.h"
#include "StoreNeeds.h"
#include "TextReplyPresenter.h"

using namespace Microsoft::WRL;

namespace
{
//
// Shuts a part down at the end of the scope if the store did not come to life
//
class ShutdownOnFailure
{
public:
    ShutdownOnFailure(const bool &failed, std::function<void()> function) : m_failed(failed), m_function(std::move(function))
    {
    }

    ~ShutdownOnFailure()
    {
        if (m_failed)
        {
            m_function();
        }
    }

    ShutdownOnFailure(const ShutdownOnFailure&) = delete;
    ShutdownOnFailure& operator=(const ShutdownOnFailure&) = delete;

private:
    const bool &m_failed;
    const std::function<void()> m_function;
};

class Store : public RuntimeClass<RuntimeClassFlags<ClassicCom>,
                                  ChainInterfaces<ICallingShellPresenterStore, ICallingShellPresenterStoreBase>>
{
public:
    ~Store();

    HRESULT RuntimeClassInitialize();

    IFACEMETHODIMP Shutdown() override;
    IFACEMETHODIMP GetController(IController **controller) override;
    IFACEMETHODIMP GetMinimizedCall(IMinimizedCallView **view) override;
    IFACEMETHODIMP GetSecondaryMinimizedCall(IMinimizedCallView **view) override;
    IFACEMETHODIMP GetIncomingCall(IIncomingCallPage **page) override;
    IFACEMETHODIMP GetNotice(INoticeView **view) override;
    IFACEMETHODIMP GetCallProgress(ICallProgressView **view) override;

private:
    BOOL m_isShutDown = TRUE;
    ComPtr<IController> m_controller;
    ComPtr<IMinimizedCallPresenter> m_minimized;
    ComPtr<IMinimizedCallPresenter> m_secondaryMinimized;
    ComPtr<IIncomingCallPresenter> m_incoming;
    ComPtr<ITextReplyPresenter> m_textReply;
    ComPtr<IRemindMePresenter> m_remindMe;
    ComPtr<INoticePresenter> m_notice;
    ComPtr<ICallProgressPresenter> m_progress;
    ComPtr<IListPicker> m_picker;
    ComPtr<IProgressPart1> m_progressPart1;
    ComPtr<IListModel> m_progressPart2;
};

void ShutdownPicker(IUnknown *picker)
{
    ComPtr<IPickerPage> page;
    if (picker != nullptr && SUCCEEDED(picker->QueryInterface(IID_PPV_ARGS(&page))))
    {
        page->Shutdown();
    }
}

void ShutdownIncoming(IIncomingCallPresenter *presenter)
{
    ComPtr<IIncomingCallPage> page;
    if (presenter != nullptr && SUCCEEDED(presenter->QueryInterface(IID_PPV_ARGS(&page))))
    {
        page->Shutdown();
    }
}

Store::~Store()
{
    Expect(m_isShutDown);
}

//
// Each part that works on the thread of the window gets a dispatcher of its own
//
HRESULT Store::RuntimeClassInitialize()
{
    bool failed = true;

    ComPtr<IPresenterDispatcher> dispatcher;
    HRESULT hr = CreatePresenterDispatcher(&dispatcher);
    if (FAILED(hr))
    {
        return hr;
    }
    ShutdownOnFailure dispatcherGuard(failed, [&] { dispatcher->Shutdown(); });
    hr = CreateMinimizedCallPresenter(dispatcher.Get(), &m_minimized);
    if (FAILED(hr))
    {
        return hr;
    }
    ShutdownOnFailure minimizedGuard(failed, [&] { GetMinimizedCallView(m_minimized.Get())->Shutdown(); });

    ComPtr<IPresenterDispatcher> secondaryDispatcher;
    hr = CreatePresenterDispatcher(&secondaryDispatcher);
    if (FAILED(hr))
    {
        return hr;
    }
    ShutdownOnFailure secondaryDispatcherGuard(failed, [&] { secondaryDispatcher->Shutdown(); });
    hr = CreateMinimizedCallPresenter(secondaryDispatcher.Get(), &m_secondaryMinimized);
    if (FAILED(hr))
    {
        return hr;
    }
    ShutdownOnFailure secondaryMinimizedGuard(
        failed, [&] { GetMinimizedCallView(m_secondaryMinimized.Get())->Shutdown(); });

    hr = CreateTextReplyPresenter(&m_textReply);
    if (FAILED(hr))
    {
        return hr;
    }
    ShutdownOnFailure textReplyGuard(failed, [&] { ShutdownPicker(m_textReply.Get()); });
    hr = CreateRemindMePresenter(&m_remindMe);
    if (FAILED(hr))
    {
        return hr;
    }
    ShutdownOnFailure remindMeGuard(failed, [&] { ShutdownPicker(m_remindMe.Get()); });

    ComPtr<IPresenterDispatcher> incomingDispatcher;
    hr = CreatePresenterDispatcher(&incomingDispatcher);
    if (FAILED(hr))
    {
        return hr;
    }
    ShutdownOnFailure incomingDispatcherGuard(failed, [&] { incomingDispatcher->Shutdown(); });
    ComPtr<IPickerPage> textReplyPage;
    ComPtr<IPickerPage> remindMePage;
    m_textReply.As(&textReplyPage);
    m_remindMe.As(&remindMePage);
    hr = CreateIncomingCallPresenter(incomingDispatcher.Get(), textReplyPage.Get(), remindMePage.Get(), &m_incoming);
    if (FAILED(hr))
    {
        return hr;
    }
    ShutdownOnFailure incomingGuard(failed, [&] { ShutdownIncoming(m_incoming.Get()); });

    ComPtr<IPresenterDispatcher> noticeDispatcher;
    hr = CreatePresenterDispatcher(&noticeDispatcher);
    if (FAILED(hr))
    {
        return hr;
    }
    ShutdownOnFailure noticeDispatcherGuard(failed, [&] { noticeDispatcher->Shutdown(); });
    hr = CreateNoticePresenter(noticeDispatcher.Get(), &m_notice);
    if (FAILED(hr))
    {
        return hr;
    }
    ShutdownOnFailure noticeGuard(failed, [&] { ShutdownNoticePresenter(m_notice.Get()); });

    hr = CreateListPicker(&m_picker);
    if (FAILED(hr))
    {
        return hr;
    }
    ShutdownOnFailure pickerGuard(failed, [&] { ShutdownPicker(m_picker.Get()); });
    hr = CreateProgressPart1(&m_progressPart1);
    if (FAILED(hr))
    {
        return hr;
    }
    ShutdownOnFailure part1Guard(failed, [&] { ShutdownProgressPart1(m_progressPart1.Get()); });
    hr = CreateListModel(&m_progressPart2);
    if (FAILED(hr))
    {
        return hr;
    }
    ShutdownOnFailure part2Guard(failed, [&] { GetListModelPage(m_progressPart2.Get())->Shutdown(); });

    ComPtr<IPresenterDispatcher> progressDispatcher;
    hr = CreatePresenterDispatcher(&progressDispatcher);
    if (FAILED(hr))
    {
        return hr;
    }
    ShutdownOnFailure progressDispatcherGuard(failed, [&] { progressDispatcher->Shutdown(); });
    hr = CreateCallProgressPresenter(m_picker.Get(), m_progressPart1.Get(), progressDispatcher.Get(),
                                     m_progressPart2.Get(), &m_progress);
    if (FAILED(hr))
    {
        return hr;
    }
    ShutdownOnFailure progressGuard(failed, [&] { ShutdownCallProgressPresenter(m_progress.Get()); });

    ComPtr<IProximitySensor> sensor;
    hr = CreateProximitySensor(&sensor);
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<IPresenterDispatcher> controllerDispatcher;
    hr = CreatePresenterDispatcher(&controllerDispatcher);
    if (FAILED(hr))
    {
        return hr;
    }
    ShutdownOnFailure controllerDispatcherGuard(failed, [&] { controllerDispatcher->Shutdown(); });
    hr = CreateController(m_minimized.Get(), m_secondaryMinimized.Get(), m_incoming.Get(), m_textReply.Get(),
                          m_remindMe.Get(), m_notice.Get(), m_progress.Get(), controllerDispatcher.Get(), sensor.Get(),
                          &m_controller);
    if (FAILED(hr))
    {
        return hr;
    }

    failed = false;
    m_isShutDown = FALSE;
    return S_OK;
}

//
// The desktop store closes both reply pickers, including the reminder list
// omitted by the original. The second progress part has its own lifetime.
//
IFACEMETHODIMP Store::Shutdown()
{
    if (m_isShutDown)
    {
        return S_FALSE;
    }
    m_isShutDown = TRUE;
    if (m_controller != nullptr)
    {
        m_controller->Shutdown();
    }
    if (m_progress != nullptr)
    {
        ShutdownCallProgressPresenter(m_progress.Get());
    }
    ShutdownPicker(m_picker.Get());
    if (m_progressPart1 != nullptr)
    {
        ShutdownProgressPart1(m_progressPart1.Get());
    }
    if (m_notice != nullptr)
    {
        ShutdownNoticePresenter(m_notice.Get());
    }
    ShutdownPicker(m_textReply.Get());
    ShutdownPicker(m_remindMe.Get());
    ShutdownIncoming(m_incoming.Get());
    if (m_secondaryMinimized != nullptr)
    {
        GetMinimizedCallView(m_secondaryMinimized.Get())->Shutdown();
    }
    if (m_minimized != nullptr)
    {
        GetMinimizedCallView(m_minimized.Get())->Shutdown();
    }
    return S_OK;
}

IFACEMETHODIMP Store::GetController(IController **controller)
{
    m_controller.CopyTo(controller);
    return S_OK;
}

IFACEMETHODIMP Store::GetMinimizedCall(IMinimizedCallView **view)
{
    ComPtr<IMinimizedCallView> found = GetMinimizedCallView(m_minimized.Get());
    *view = found.Detach();
    return S_OK;
}

IFACEMETHODIMP Store::GetSecondaryMinimizedCall(IMinimizedCallView **view)
{
    ComPtr<IMinimizedCallView> found = GetMinimizedCallView(m_secondaryMinimized.Get());
    *view = found.Detach();
    return S_OK;
}

IFACEMETHODIMP Store::GetIncomingCall(IIncomingCallPage **page)
{
    ComPtr<IIncomingCallPage> found;
    m_incoming.As(&found);
    *page = found.Detach();
    return S_OK;
}

IFACEMETHODIMP Store::GetNotice(INoticeView **view)
{
    return GetNoticeView(m_notice.Get(), view);
}

IFACEMETHODIMP Store::GetCallProgress(ICallProgressView **view)
{
    return GetCallProgressView(m_progress.Get(), view);
}
}

STDAPI CreateCallingShellPresenterStore(ICallingShellPresenterStore **store)
{
    if (!store)
    {
        return E_POINTER;
    }
    *store = nullptr;
    ComPtr<Store> made = Make<Store>();
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = made->RuntimeClassInitialize();
    if (FAILED(hr))
    {
        return hr;
    }
    hr = CaptureCallStore(made.Get());
    if (FAILED(hr))
    {
        made->Shutdown();
        return hr;
    }
    *store = made.Detach();
    return S_OK;
}
