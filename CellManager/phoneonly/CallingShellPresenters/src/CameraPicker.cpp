/*++

Module Name:

    CameraPicker.cpp

Abstract:

    The list from which the user takes the camera of a video call: front, back or none

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include "CameraPicker.h"
#include "EventSinks.h"
#include "PresenterObject.h"
#include "PresenterSupport.h"
#include "ResourceText.h"

using namespace Microsoft::WRL;

namespace
{
const DWORD CameraChoiceCount = 3;

class CameraPicker : public PresenterObject<ICameraPicker, ICameraPickerPage>
{
public:
    CameraPicker() = default;
    ~CameraPicker();

    void Initialize();

    //
    // ICameraPicker
    //
    IFACEMETHODIMP Show(CameraChoice current) override;
    IFACEMETHODIMP Hide() override;
    IFACEMETHODIMP_(BOOL) IsShown() override;
    IFACEMETHODIMP AddEvents(ICameraPickerEvents *events) override;
    IFACEMETHODIMP RemoveEvents(ICameraPickerEvents *events) override;

    //
    // ICameraPickerPage
    //
    IFACEMETHODIMP_(BOOL) IsVisible() override;
    IFACEMETHODIMP GetItems(ITextSequence **items) override;
    IFACEMETHODIMP_(DWORD) GetSelected() override;
    IFACEMETHODIMP Select(UINT index) override;
    IFACEMETHODIMP AddEvents(ICameraPickerPageEvents *events) override;
    IFACEMETHODIMP RemoveEvents(ICameraPickerPageEvents *events) override;
    IFACEMETHODIMP Shutdown() override;

private:
    HRESULT LoadItems(TextList *items);
    HRESULT NotifyVisibility();
    HRESULT NotifySelected(CameraChoice choice);

    CriticalSection m_lock;
    BOOL m_isShutDown = TRUE;
    BOOL m_isVisible = FALSE;
    DWORD m_selected = CameraChoiceFront;
    EventSinks<ICameraPickerEvents> m_events;
    EventSinks<ICameraPickerPageEvents> m_pageEvents;
};

CameraPicker::~CameraPicker()
{
    ScopedLock lock(m_lock);
    Expect(m_pageEvents.IsEmpty());
    Expect(m_events.IsEmpty());
    Expect(m_isShutDown);
}

void CameraPicker::Initialize()
{
    m_isShutDown = FALSE;
}

//
// As in the original the picker counts as visible even if the camera is not a valid one
//
HRESULT CameraPicker::Show(CameraChoice current)
{
    ScopedLock lock(m_lock);
    BOOL wasVisible = m_isVisible;
    m_isVisible = TRUE;
    if (current == CameraChoiceCount)
    {
        return E_INVALIDARG;
    }
    m_selected = current;
    if (!wasVisible)
    {
        HRESULT hr = NotifyVisibility();
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

HRESULT CameraPicker::Hide()
{
    ScopedLock lock(m_lock);
    if (m_isVisible)
    {
        m_isVisible = FALSE;
        HRESULT hr = NotifyVisibility();
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

BOOL CameraPicker::IsShown()
{
    return IsVisible();
}

HRESULT CameraPicker::AddEvents(ICameraPickerEvents *events)
{
    ScopedLock lock(m_lock);
    return m_events.Add(events);
}

HRESULT CameraPicker::RemoveEvents(ICameraPickerEvents *events)
{
    ScopedLock lock(m_lock);
    return m_events.Remove(events);
}

BOOL CameraPicker::IsVisible()
{
    ScopedLock lock(m_lock);
    return m_isVisible;
}

HRESULT CameraPicker::GetItems(ITextSequence **items)
{
    ScopedLock lock(m_lock);
    TextList texts;
    HRESULT hr = LoadItems(&texts);
    if (FAILED(hr))
    {
        return hr;
    }
    ComPtr<ITextSequence> sequence;
    hr = CreateTextSequence(&texts, &sequence);
    if (FAILED(hr))
    {
        return hr;
    }
    *items = sequence.Detach();
    return S_OK;
}

DWORD CameraPicker::GetSelected()
{
    return m_selected;
}

HRESULT CameraPicker::Select(UINT index)
{
    ScopedLock lock(m_lock);
    if (!IsVisible())
    {
        return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
    }
    if (index >= CameraChoiceCount)
    {
        return E_INVALIDARG;
    }

    HRESULT hr;
    if (FAILED(hr = NotifySelected(static_cast<CameraChoice>(index))) || FAILED(hr = Hide()))
    {
        return hr;
    }
    return S_OK;
}

HRESULT CameraPicker::AddEvents(ICameraPickerPageEvents *events)
{
    ScopedLock lock(m_lock);
    return m_pageEvents.Add(events);
}

HRESULT CameraPicker::RemoveEvents(ICameraPickerPageEvents *events)
{
    ScopedLock lock(m_lock);
    return m_pageEvents.Remove(events);
}

HRESULT CameraPicker::Shutdown()
{
    ScopedLock lock(m_lock);
    m_isShutDown = TRUE;
    Hide();
    return S_OK;
}

//
// In the order of CameraChoice
//
HRESULT CameraPicker::LoadItems(TextList *items)
{
    ScopedLock lock(m_lock);
    items->Clear();

    Text front;
    Text back;
    Text off;
    HRESULT hr;
    if (FAILED(hr = LoadResourceText(L"IDS_CAMERAPICKER_FRONT_CAMERA", &front)) ||
        FAILED(hr = LoadResourceText(L"IDS_CAMERAPICKER_BACK_CAMERA", &back)) ||
        FAILED(hr = LoadResourceText(L"IDS_CAMERAPICKER_CAMERA_OFF", &off)))
    {
        return hr;
    }
    return items->Append(front) && items->Append(back) && items->Append(off) ? S_OK : E_OUTOFMEMORY;
}

HRESULT CameraPicker::NotifyVisibility()
{
    return SendToAll(m_lock, m_pageEvents, [](ICameraPickerPageEvents *events) { events->OnPropertyChanged(0); });
}

HRESULT CameraPicker::NotifySelected(CameraChoice choice)
{
    return SendToAll(m_lock, m_events, [choice](ICameraPickerEvents *events) { events->OnCameraSelected(choice); });
}
}

HRESULT CreateProgressPart1(IProgressPart1 **part)
{
    *part = nullptr;
    ComPtr<CameraPicker> made = MakePresenter<CameraPicker>();
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    made->Initialize();
    *part = made.Detach();
    return S_OK;
}

HRESULT ShutdownProgressPart1(IProgressPart1 *part)
{
    return static_cast<CameraPicker*>(part)->Shutdown();
}

ICameraPickerPage *GetCameraPickerPage(ICameraPicker *picker)
{
    return static_cast<CameraPicker*>(picker);
}
