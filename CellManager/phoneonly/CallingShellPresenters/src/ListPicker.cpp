/*++

Module Name:

    ListPicker.cpp

Abstract:

    The list the call progress window shows over itself

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#include "EventSinks.h"
#include "ListPicker.h"
#include "PresenterSupport.h"
#include "StoreNeeds.h"

using namespace Microsoft::WRL;

namespace
{
class ListPicker : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IListPicker, IPickerPage>
{
public:
    ~ListPicker();

    HRESULT RuntimeClassInitialize();

    //
    // IListPicker
    //
    IFACEMETHODIMP Show(const TextList *items) override;
    IFACEMETHODIMP Hide() override;
    IFACEMETHODIMP_(BOOL) IsShown() override;
    IFACEMETHODIMP AddEvents(IListPickerEvents *events) override;
    IFACEMETHODIMP RemoveEvents(IListPickerEvents *events) override;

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
    HRESULT NotifySelected(UINT index);
    HRESULT NotifyVisibility();
    HRESULT NotifyPage(PickerProperty property);

    CriticalSection m_lock;
    BOOL m_isShutDown = TRUE;
    BOOL m_isVisible = FALSE;
    TextList m_items;
    EventSinks<IListPickerEvents> m_events;
    EventSinks<IPickerPageEvents> m_pageEvents;
};

ListPicker::~ListPicker()
{
    ScopedLock lock(m_lock);
    Expect(m_events.IsEmpty());
    Expect(m_pageEvents.IsEmpty());
    Expect(m_isShutDown);
}

HRESULT ListPicker::RuntimeClassInitialize()
{
    m_isShutDown = FALSE;
    return S_OK;
}

IFACEMETHODIMP ListPicker::Show(const TextList *items)
{
    ScopedLock lock(m_lock);
    if (items == nullptr || items->Count() == 0)
    {
        return E_INVALIDARG;
    }

    m_items.Clear();
    for (const TextList::Node *node = items->First(); node != nullptr; node = node->Next)
    {
        if (!m_items.Append(node->Value))
        {
            return E_OUTOFMEMORY;
        }
    }

    m_isVisible = TRUE;
    HRESULT hr = NotifyVisibility();
    if (FAILED(hr))
    {
        return hr;
    }
    hr = NotifyPage(PickerProperty::Visible);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = NotifyPage(PickerProperty::Items);
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP ListPicker::Hide()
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
        hr = NotifyPage(PickerProperty::Visible);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

IFACEMETHODIMP_(BOOL) ListPicker::IsShown()
{
    return IsVisible();
}

IFACEMETHODIMP_(BOOL) ListPicker::IsVisible()
{
    ScopedLock lock(m_lock);
    return m_isVisible;
}

IFACEMETHODIMP ListPicker::GetItems(ITextSequence **items)
{
    ScopedLock lock(m_lock);
    return CreateTextSequence(&m_items, items);
}

IFACEMETHODIMP ListPicker::Select(UINT index)
{
    ScopedLock lock(m_lock);
    if (!IsVisible())
    {
        return E_FAIL;
    }
    if (index >= m_items.Count())
    {
        return E_INVALIDARG;
    }

    HRESULT hr = NotifySelected(index);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = Hide();
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP ListPicker::AddEvents(IListPickerEvents *events)
{
    ScopedLock lock(m_lock);
    return m_events.Add(events);
}

IFACEMETHODIMP ListPicker::RemoveEvents(IListPickerEvents *events)
{
    ScopedLock lock(m_lock);
    return m_events.Remove(events);
}

IFACEMETHODIMP ListPicker::AddEvents(IPickerPageEvents *events)
{
    ScopedLock lock(m_lock);
    return m_pageEvents.Add(events);
}

IFACEMETHODIMP ListPicker::RemoveEvents(IPickerPageEvents *events)
{
    ScopedLock lock(m_lock);
    return m_pageEvents.Remove(events);
}

IFACEMETHODIMP ListPicker::Shutdown()
{
    ScopedLock lock(m_lock);
    m_isShutDown = TRUE;
    return Hide();
}

HRESULT ListPicker::NotifySelected(UINT index)
{
    return SendToAll(m_lock, m_events, [index](IListPickerEvents *events)
    {
        events->OnSelected(index);
    });
}

HRESULT ListPicker::NotifyVisibility()
{
    return SendToAll(m_lock, m_events, [](IListPickerEvents *events)
    {
        events->OnVisibilityChanged();
    });
}

HRESULT ListPicker::NotifyPage(PickerProperty property)
{
    return SendToAll(m_lock, m_pageEvents, [property](IPickerPageEvents *events)
    {
        events->OnPropertyChanged(property);
    });
}
}

HRESULT CreateListPicker(IListPicker **picker)
{
    *picker = nullptr;
    ComPtr<ListPicker> made = Make<ListPicker>();
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    HRESULT hr = made->RuntimeClassInitialize();
    if (FAILED(hr))
    {
        return hr;
    }
    *picker = made.Detach();
    return S_OK;
}
