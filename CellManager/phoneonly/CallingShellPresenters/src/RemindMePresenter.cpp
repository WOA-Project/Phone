/*++

Module Name:

    RemindMePresenter.cpp

Abstract:

    The list of times for a reminder to call back

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#include "EventSinks.h"
#include "ListPicker.h"
#include "PresenterSupport.h"
#include "RemindMePresenter.h"
#include "StoreNeeds.h"

using namespace Microsoft::WRL;

namespace
{
//
// Works like the list of text replies, but with one listener for the page and one for the controller
//
class RemindMePresenter : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IRemindMePresenter, IPickerPage>
{
public:
    ~RemindMePresenter();

    HRESULT RuntimeClassInitialize();

    //
    // IRemindMePresenter
    //
    IFACEMETHODIMP Show(const TextList *times) override;
    IFACEMETHODIMP Hide() override;
    IFACEMETHODIMP_(BOOL) IsShown() override;
    IFACEMETHODIMP AddEvents(IPickerEvents *events) override;
    IFACEMETHODIMP RemoveEvents(IPickerEvents *events) override;

    //
    // IPickerPage
    //
    IFACEMETHODIMP_(BOOL) IsVisible() override;
    IFACEMETHODIMP GetItems(ITextSequence **items) override;
    IFACEMETHODIMP Select(UINT index) override;
    IFACEMETHODIMP AddEvents(IPickerPageEvents *events) override;
    IFACEMETHODIMP RemoveEvents(IPickerPageEvents *events) override;
    IFACEMETHODIMP Shutdown() override;

private:
    HRESULT NotifySelected(PCWSTR text);
    HRESULT NotifyHidden();
    HRESULT NotifyPage(PickerProperty property);

    CriticalSection m_lock;
    BOOL m_isShutDown = TRUE;
    BOOL m_isVisible = FALSE;
    ULONGLONG m_generation = 0;
    bool m_selecting = false;
    TextList m_times;
    ComPtr<IPickerEvents> m_events;
    ComPtr<IPickerPageEvents> m_pageEvents;
};

RemindMePresenter::~RemindMePresenter()
{
    ScopedLock lock(m_lock);
    Expect(m_pageEvents == nullptr);
    Expect(m_events == nullptr);
    Expect(m_isShutDown);
}

HRESULT RemindMePresenter::RuntimeClassInitialize()
{
    m_isShutDown = FALSE;
    return S_OK;
}

//
// As in the original a time that does not fit into memory is missing in the list
//
IFACEMETHODIMP RemindMePresenter::Show(const TextList *times)
{
    ScopedLock lock(m_lock);
    if (m_isShutDown)
    {
        return RO_E_CLOSED;
    }
    if (!times)
    {
        return E_INVALIDARG;
    }

    const auto generation = ++m_generation;
    m_times.Clear();
    for (const TextList::Node *node = times->First(); node != nullptr; node = node->Next)
    {
        m_times.Append(node->Value);
    }

    m_isVisible = TRUE;
    HRESULT hr = NotifyPage(PickerProperty::Visible);
    if (FAILED(hr) || generation != m_generation)
    {
        return hr;
    }
    hr = NotifyPage(PickerProperty::Items);
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP RemindMePresenter::Hide()
{
    ScopedLock lock(m_lock);
    if (m_isVisible)
    {
        const auto generation = ++m_generation;
        m_isVisible = FALSE;
        HRESULT hr = NotifyPage(PickerProperty::Visible);
        if (FAILED(hr) || generation != m_generation)
        {
            return hr;
        }
        hr = NotifyHidden();
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

IFACEMETHODIMP_(BOOL) RemindMePresenter::IsShown()
{
    return IsVisible();
}

IFACEMETHODIMP_(BOOL) RemindMePresenter::IsVisible()
{
    ScopedLock lock(m_lock);
    return m_isVisible;
}

IFACEMETHODIMP RemindMePresenter::AddEvents(IPickerEvents *events)
{
    ScopedLock lock(m_lock);
    Expect(m_events == nullptr);
    m_events = events;
    return S_OK;
}

IFACEMETHODIMP RemindMePresenter::RemoveEvents(IPickerEvents *)
{
    ScopedLock lock(m_lock);
    Expect(m_events != nullptr);
    m_events.Reset();
    return S_OK;
}

IFACEMETHODIMP RemindMePresenter::GetItems(ITextSequence **items)
{
    ScopedLock lock(m_lock);
    // The sequence makes its own copy. A second copy that silently drops a
    // row would put the remaining page indices out of step with Select.
    return CreateTextSequence(&m_times, items);
}

IFACEMETHODIMP RemindMePresenter::Select(UINT index)
{
    ScopedLock lock(m_lock);
    if (!m_isVisible || m_selecting)
    {
        return E_FAIL;
    }

    if (index >= m_times.Count())
    {
        return E_INVALIDARG;
    }
    const TextList::Node *node = m_times.First();
    while (index != 0)
    {
        node = node->Next;
        index--;
    }
    // Both the contents and the visible list can change during OnSelected.
    Text selected;
    if (!selected.Assign(node->Value))
    {
        return E_OUTOFMEMORY;
    }
    const auto generation = m_generation;
    m_selecting = true;
    NotifySelected(selected.Get());
    m_selecting = false;
    if (generation != m_generation)
    {
        return S_OK;
    }

    HRESULT hr = Hide();
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP RemindMePresenter::AddEvents(IPickerPageEvents *events)
{
    ScopedLock lock(m_lock);
    Expect(m_pageEvents == nullptr);
    m_pageEvents = events;
    return S_OK;
}

IFACEMETHODIMP RemindMePresenter::RemoveEvents(IPickerPageEvents *)
{
    ScopedLock lock(m_lock);
    Expect(m_pageEvents != nullptr);
    m_pageEvents.Reset();
    return S_OK;
}

IFACEMETHODIMP RemindMePresenter::Shutdown()
{
    ScopedLock lock(m_lock);
    ++m_generation;
    m_isShutDown = TRUE;
    return Hide();
}

HRESULT RemindMePresenter::NotifySelected(PCWSTR text)
{
    ScopedLock lock(m_lock);
    if (auto events = m_events)
    {
        events->OnSelected(text);
    }
    return S_OK;
}

HRESULT RemindMePresenter::NotifyHidden()
{
    ScopedLock lock(m_lock);
    if (auto events = m_events)
    {
        events->OnHidden();
    }
    return S_OK;
}

HRESULT RemindMePresenter::NotifyPage(PickerProperty property)
{
    ScopedLock lock(m_lock);
    if (auto events = m_pageEvents)
    {
        events->OnPropertyChanged(property);
    }
    return S_OK;
}
}

HRESULT CreateRemindMePresenter(IRemindMePresenter **presenter)
{
    *presenter = nullptr;
    ComPtr<RemindMePresenter> made = Make<RemindMePresenter>();
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = made->RuntimeClassInitialize();
    if (FAILED(hr))
    {
        return hr;
    }
    *presenter = made.Detach();
    return S_OK;
}
