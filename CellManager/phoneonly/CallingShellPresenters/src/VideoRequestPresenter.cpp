/*++

Module Name:

    VideoRequestPresenter.cpp

Abstract:

    The question whether a call becomes a video call

Environment:

    User mode, ARM64

--*/

#include <wrl/client.h>
#include "PresenterObject.h"
#include "PresenterSupport.h"
#include "ResourceText.h"
#include "VideoRequestPresenter.h"

using Microsoft::WRL::ComPtr;

namespace
{
//
// Values of ICallInfoItem::GetVideoRequest()
//
const DWORD RequestOfOtherSide = 1;
const DWORD RequestOfThisSide = 2;

class VideoRequestPresenter : public PresenterObject<IVideoRequestPresenter, IVideoRequestView>
{
public:
    VideoRequestPresenter() = default;

    IFACEMETHODIMP QueryInterface(REFIID iid, void **object) override;

    IFACEMETHODIMP Show(ICallInfoItem *call) override;
    IFACEMETHODIMP Hide() override;
    IFACEMETHODIMP_(BOOL) IsShown() override;

    IFACEMETHODIMP_(BOOL) IsVisible() override;
    IFACEMETHODIMP_(BOOL) IsOutgoing() override;
    IFACEMETHODIMP_(BOOL) IsIncoming() override;
    IFACEMETHODIMP GetDismissText(HSTRING *text) override;
    IFACEMETHODIMP_(BOOL) IsConfirmation() override;
    IFACEMETHODIMP_(BOOL) IsConfirmationToo() override;
    IFACEMETHODIMP Accept() override;
    IFACEMETHODIMP Dismiss() override;
    IFACEMETHODIMP_(BOOL) OnBackKey() override;
    IFACEMETHODIMP Advise(IVideoRequestViewEvents *events) override;
    IFACEMETHODIMP Unadvise(IVideoRequestViewEvents *events) override;

private:
    ~VideoRequestPresenter();
    HRESULT NotifyAll();
    HRESULT Notify(VideoRequestProperty property);

    CriticalSection m_lock;                         // 0x20
    BOOL m_isShown = FALSE;                         // 0x48
    BOOL m_isOutgoing = FALSE;                      // 0x4c
    ComPtr<ICallInfoItem> m_call;                   // 0x50
    EventSinks<IVideoRequestViewEvents> m_sinks;    // 0x58
};

VideoRequestPresenter::~VideoRequestPresenter()
{
    ScopedLock lock(m_lock);
    Expect(m_sinks.IsEmpty());
}

IFACEMETHODIMP VideoRequestPresenter::QueryInterface(REFIID iid, void **object)
{
    if (object != nullptr && iid == __uuidof(IVideoRequestView))
    {
        *object = static_cast<IVideoRequestView*>(this);
        AddRef();
        return S_OK;
    }
    return PresenterObject::QueryInterface(iid, object);
}

IFACEMETHODIMP VideoRequestPresenter::Show(ICallInfoItem *call)
{
    ScopedLock lock(m_lock);
    m_call = call;
    m_isShown = TRUE;
    m_isOutgoing = call->GetVideoRequest() == RequestOfThisSide;
    return NotifyAll();
}

IFACEMETHODIMP VideoRequestPresenter::Hide()
{
    ScopedLock lock(m_lock);
    if (!m_isShown)
    {
        return S_OK;
    }
    m_isShown = FALSE;
    return NotifyAll();
}

IFACEMETHODIMP_(BOOL) VideoRequestPresenter::IsShown()
{
    return IsVisible();
}

HRESULT VideoRequestPresenter::NotifyAll()
{
    static const VideoRequestProperty properties[] = {
        VideoRequestProperty::IsVisible,      VideoRequestProperty::IsOutgoing,  VideoRequestProperty::IsIncoming,
        VideoRequestProperty::IsConfirmation, VideoRequestProperty::DismissText, VideoRequestProperty::IsConfirmationToo,
    };
    for (VideoRequestProperty property : properties)
    {
        HRESULT hr = Notify(property);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

HRESULT VideoRequestPresenter::Notify(VideoRequestProperty property)
{
    return SendToAll(m_lock, m_sinks,
                     [property](IVideoRequestViewEvents *events) { events->OnPropertyChanged(property); });
}

//
// Nothing to ask once the call cannot be ended any more
//
IFACEMETHODIMP_(BOOL) VideoRequestPresenter::IsVisible()
{
    ScopedLock lock(m_lock);
    return m_isShown && m_call->CanEnd();
}

IFACEMETHODIMP_(BOOL) VideoRequestPresenter::IsOutgoing()
{
    ScopedLock lock(m_lock);
    return m_isOutgoing;
}

IFACEMETHODIMP_(BOOL) VideoRequestPresenter::IsIncoming()
{
    ScopedLock lock(m_lock);
    return !m_isOutgoing;
}

IFACEMETHODIMP VideoRequestPresenter::GetDismissText(HSTRING *text)
{
    PCWSTR name = L"IDS_NON_SEAMLESS_UPGRADE_CANCEL";
    if (IsVisible() && !m_call->IsUpgradeConfirmationNeeded())
    {
        name = m_call->GetVideoRequest() == RequestOfOtherSide ? L"IDS_REJECT" : L"IDS_VIDEOCALL_UPGRADE_DISMISS";
    }
    HRESULT hr = LoadResourceText(name, text);
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP_(BOOL) VideoRequestPresenter::IsConfirmation()
{
    ScopedLock lock(m_lock);
    return IsVisible() && m_call->IsUpgradeConfirmationNeeded();
}

IFACEMETHODIMP_(BOOL) VideoRequestPresenter::IsConfirmationToo()
{
    return IsConfirmation();
}

IFACEMETHODIMP VideoRequestPresenter::Accept()
{
    HRESULT hr = m_call->IsUpgradeConfirmationNeeded() ? m_call->ConfirmUpgrade() : m_call->AcceptVideo();
    return FAILED(hr) ? hr : S_OK;
}

//
// A question of this side cannot be taken back, it is only not shown any more
//
IFACEMETHODIMP VideoRequestPresenter::Dismiss()
{
    HRESULT hr;
    if (m_call->IsUpgradeConfirmationNeeded())
    {
        hr = m_call->CancelUpgrade();
    }
    else if (m_call->GetVideoRequest() == RequestOfThisSide)
    {
        hr = Hide();
    }
    else
    {
        hr = m_call->RejectVideo();
    }
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP_(BOOL) VideoRequestPresenter::OnBackKey()
{
    if (!m_call->IsUpgradeConfirmationNeeded())
    {
        return FALSE;
    }
    Dismiss();
    return TRUE;
}

IFACEMETHODIMP VideoRequestPresenter::Advise(IVideoRequestViewEvents *events)
{
    ScopedLock lock(m_lock);
    return m_sinks.Add(events);
}

IFACEMETHODIMP VideoRequestPresenter::Unadvise(IVideoRequestViewEvents *events)
{
    ScopedLock lock(m_lock);
    return m_sinks.Remove(events);
}
}

HRESULT CreateVideoRequestPresenter(IVideoRequestPresenter **presenter)
{
    *presenter = new (std::nothrow) VideoRequestPresenter;
    return *presenter != nullptr ? S_OK : E_OUTOFMEMORY;
}
