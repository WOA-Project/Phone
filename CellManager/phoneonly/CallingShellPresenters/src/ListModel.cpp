/*++

Module Name:

    ListModel.cpp

Abstract:

    A list of the call progress window whose entries have a number besides the text.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <new>
#include <vector>
#include "EventSinks.h"
#include "ListModel.h"
#include "PresenterObject.h"
#include "StoreNeeds.h"

using namespace Microsoft::WRL;

namespace
{
class ListModel : public PresenterObject<IListModel, IListModelPage>
{
public:
    ListModel() = default;
    ~ListModel();

    void Initialize();

    //
    // IListModel
    //
    IFACEMETHODIMP Show(const TextList *items, const DWORD *numbers, size_t count) override;
    IFACEMETHODIMP Hide() override;
    IFACEMETHODIMP_(BOOL) IsShown() override;
    IFACEMETHODIMP AddEvents(IListPickerEvents *events) override;
    IFACEMETHODIMP RemoveEvents(IListPickerEvents *events) override;

    //
    // IListModelPage
    //
    IFACEMETHODIMP_(BOOL) IsVisible() override;
    IFACEMETHODIMP GetItems(ITextSequence **items, INumberSequence **numbers) override;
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
    std::vector<DWORD> m_numbers;
    EventSinks<IListPickerEvents> m_events;
    EventSinks<IPickerPageEvents> m_pageEvents;
};

ListModel::~ListModel()
{
    ScopedLock lock(m_lock);
    Expect(m_pageEvents.IsEmpty());
    Expect(m_events.IsEmpty());
    Expect(m_isShutDown);
}

void ListModel::Initialize()
{
    m_isShutDown = FALSE;
}

HRESULT ListModel::Show(const TextList *items, const DWORD *numbers, size_t count)
{
    ScopedLock lock(m_lock);
    if (items->Count() == 0 || count == 0 || items->Count() != count)
    {
        return E_INVALIDARG;
    }

    m_items.Clear();
    for (const TextList::Node *item = items->First(); item != nullptr; item = item->Next)
    {
        if (!m_items.Append(item->Value))
        {
            return E_OUTOFMEMORY;
        }
    }
    try
    {
        m_numbers.assign(numbers, numbers + count);
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }

    m_isVisible = TRUE;
    HRESULT hr;
    if (FAILED(hr = NotifyVisibility()) ||
        FAILED(hr = NotifyPage(PickerProperty::Items)) ||
        FAILED(hr = NotifyPage(PickerProperty::Visible)))
    {
        return hr;
    }
    return S_OK;
}

HRESULT ListModel::Hide()
{
    ScopedLock lock(m_lock);
    if (m_isVisible)
    {
        m_isVisible = FALSE;
        HRESULT hr;
        if (FAILED(hr = NotifyVisibility()) || FAILED(hr = NotifyPage(PickerProperty::Visible)))
        {
            return hr;
        }
    }
    return S_OK;
}

BOOL ListModel::IsShown()
{
    return IsVisible();
}

HRESULT ListModel::AddEvents(IListPickerEvents *events)
{
    ScopedLock lock(m_lock);
    return m_events.Add(events);
}

HRESULT ListModel::RemoveEvents(IListPickerEvents *events)
{
    ScopedLock lock(m_lock);
    return m_events.Remove(events);
}

BOOL ListModel::IsVisible()
{
    ScopedLock lock(m_lock);
    return m_isVisible;
}

HRESULT ListModel::GetItems(ITextSequence **items, INumberSequence **numbers)
{
    ScopedLock lock(m_lock);
    ComPtr<ITextSequence> itemSequence;
    HRESULT hr = CreateTextSequence(&m_items, &itemSequence);
    if (FAILED(hr))
    {
        return hr;
    }

    //
    // The caller has the texts even if the numbers fail
    //
    *items = itemSequence.Detach();

    ComPtr<INumberSequence> numberSequence;
    hr = CreateNumberSequence(m_numbers.data(), m_numbers.size(), &numberSequence);
    if (FAILED(hr))
    {
        return hr;
    }
    *numbers = numberSequence.Detach();
    return S_OK;
}

HRESULT ListModel::Select(UINT index)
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

    HRESULT hr;
    if (FAILED(hr = NotifySelected(index)) || FAILED(hr = Hide()))
    {
        return hr;
    }
    return S_OK;
}

HRESULT ListModel::AddEvents(IPickerPageEvents *events)
{
    ScopedLock lock(m_lock);
    return m_pageEvents.Add(events);
}

HRESULT ListModel::RemoveEvents(IPickerPageEvents *events)
{
    ScopedLock lock(m_lock);
    return m_pageEvents.Remove(events);
}

HRESULT ListModel::Shutdown()
{
    ScopedLock lock(m_lock);
    m_isShutDown = TRUE;
    Hide();
    return S_OK;
}

HRESULT ListModel::NotifySelected(UINT index)
{
    ScopedLock lock(m_lock);
    EventSinks<IListPickerEvents>::List sinks;
    HRESULT hr = m_events.Copy(&sinks);
    if (FAILED(hr))
    {
        return hr;
    }
    for (const ComPtr<IListPickerEvents> &sink : sinks)
    {
        sink->OnSelected(index);
    }
    return S_OK;
}

HRESULT ListModel::NotifyVisibility()
{
    ScopedLock lock(m_lock);
    EventSinks<IListPickerEvents>::List sinks;
    HRESULT hr = m_events.Copy(&sinks);
    if (FAILED(hr))
    {
        return hr;
    }
    for (const ComPtr<IListPickerEvents> &sink : sinks)
    {
        sink->OnVisibilityChanged();
    }
    return S_OK;
}

HRESULT ListModel::NotifyPage(PickerProperty property)
{
    ScopedLock lock(m_lock);
    EventSinks<IPickerPageEvents>::List sinks;
    HRESULT hr = m_pageEvents.Copy(&sinks);
    if (FAILED(hr))
    {
        return hr;
    }
    for (const ComPtr<IPickerPageEvents> &sink : sinks)
    {
        sink->OnPropertyChanged(property);
    }
    return S_OK;
}
}

HRESULT CreateListModel(IListModel **model)
{
    *model = nullptr;
    ComPtr<ListModel> made = MakePresenter<ListModel>();
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    made->Initialize();
    *model = made.Detach();
    return S_OK;
}

IListModelPage *GetListModelPage(IListModel *model)
{
    return static_cast<ListModel*>(model);
}
