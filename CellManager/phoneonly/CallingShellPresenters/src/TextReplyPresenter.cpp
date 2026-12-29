/*++

Module Name:

    TextReplyPresenter.cpp

Abstract:

    The list of short answers to an incoming call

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
#include "TextReplyPresenter.h"

using namespace Microsoft::WRL;

namespace
{
class TextReplyPresenter : public RuntimeClass<RuntimeClassFlags<ClassicCom>, ITextReplyPresenter, IPickerPage>
{
public:
    ~TextReplyPresenter();

    HRESULT RuntimeClassInitialize();

    //
    // ITextReplyPresenter
    //
    IFACEMETHODIMP Show(const TextList *texts) override;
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
    HRESULT BuildItems(TextList *items);
    HRESULT NotifySelected(PCWSTR text);
    HRESULT NotifyCustom();
    HRESULT NotifyHidden();
    HRESULT NotifyPage(PickerProperty property);

    CriticalSection m_lock;
    BOOL m_isShutDown = TRUE;
    BOOL m_isVisible = FALSE;
    ULONGLONG m_generation = 0;
    bool m_selecting = false;
    TextList m_texts;
    EventSinks<IPickerEvents> m_events;
    EventSinks<IPickerPageEvents> m_pageEvents;
};

//
// nullptr if there is no such text
//
const Text *GetTextAt(const TextList &list, UINT index)
{
    const TextList::Node *node = list.First();
    while (node != nullptr && index != 0)
    {
        node = node->Next;
        index--;
    }
    return node != nullptr ? &node->Value : nullptr;
}

TextReplyPresenter::~TextReplyPresenter()
{
    ScopedLock lock(m_lock);
    Expect(m_events.IsEmpty());
    Expect(m_pageEvents.IsEmpty());
    Expect(m_isShutDown);
}

HRESULT TextReplyPresenter::RuntimeClassInitialize()
{
    m_isShutDown = FALSE;
    return S_OK;
}

IFACEMETHODIMP TextReplyPresenter::Show(const TextList *texts)
{
    ScopedLock lock(m_lock);
    if (m_isShutDown)
    {
        return RO_E_CLOSED;
    }

    // An empty list immediately starts a custom reply. Reject a second
    // command before replacing the list whose callback is still running.
    auto node = texts ? texts->First() : nullptr;
    while (node && node->Value.IsEmpty())
    {
        node = node->Next;
    }
    if (!node && m_selecting)
    {
        return E_FAIL;
    }
    const auto generation = ++m_generation;
    m_texts.Clear();
    for (; node != nullptr; node = node->Next)
    {
        if (!node->Value.IsEmpty() && !m_texts.Append(node->Value))
        {
            Hide();
            return E_OUTOFMEMORY;
        }
    }

    BOOL wasVisible = m_isVisible;
    BOOL hasTexts = m_texts.Count() != 0;
    m_isVisible = hasTexts;
    if (wasVisible != hasTexts)
    {
        HRESULT hr = NotifyPage(PickerProperty::Visible);
        if (FAILED(hr) || generation != m_generation)
        {
            return hr;
        }
    }
    if (IsShown())
    {
        HRESULT hr = NotifyPage(PickerProperty::Items);
        if (FAILED(hr))
        {
            return hr;
        }
    }

    //
    // Nothing to choose from: go on as if the user wanted to write a text
    //
    if (!hasTexts)
    {
        m_selecting = true;
        HRESULT hr = NotifyCustom();
        m_selecting = false;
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

IFACEMETHODIMP TextReplyPresenter::Hide()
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

IFACEMETHODIMP_(BOOL) TextReplyPresenter::IsShown()
{
    return IsVisible();
}

IFACEMETHODIMP_(BOOL) TextReplyPresenter::IsVisible()
{
    ScopedLock lock(m_lock);
    return m_isVisible;
}

IFACEMETHODIMP TextReplyPresenter::GetItems(ITextSequence **items)
{
    ScopedLock lock(m_lock);
    TextList list;
    HRESULT hr = BuildItems(&list);
    if (FAILED(hr))
    {
        return hr;
    }
    return CreateTextSequence(&list, items);
}

//
// The texts in quotes, and "type a message" at the end
//
HRESULT TextReplyPresenter::BuildItems(TextList *items)
{
    ScopedLock lock(m_lock);
    TextList list;
    Text quotes;
    HRESULT hr = LoadResourceText(L"IDS_TEXTREPLYPICKER_QUOTES", &quotes);
    if (FAILED(hr))
    {
        return hr;
    }
    for (const TextList::Node *node = m_texts.First(); node != nullptr; node = node->Next)
    {
        Text item;
        hr = item.Format(quotes.Get(), node->Value.Get());
        if (FAILED(hr))
        {
            return hr;
        }
        if (!list.Append(item))
        {
            return E_OUTOFMEMORY;
        }
    }

    Text custom;
    hr = LoadResourceText(L"IDS_CUSTOMREPLY", &custom);
    if (FAILED(hr))
    {
        return hr;
    }
    if (!list.Append(custom) || !items->Assign(list))
    {
        return E_OUTOFMEMORY;
    }
    return S_OK;
}

//
// Only the extra row at the end stands for a text of one's own.
//
IFACEMETHODIMP TextReplyPresenter::Select(UINT index)
{
    ScopedLock lock(m_lock);
    if (!m_isVisible || m_selecting)
    {
        return E_FAIL;
    }
    if (index > m_texts.Count())
    {
        return E_INVALIDARG;
    }

    // A listener can replace the list while handling the choice. Keep its
    // text alive through that callback and never dismiss the new list.
    const auto generation = m_generation;
    const Text *text = GetTextAt(m_texts, index);
    Text selected;
    if (text && !selected.Assign(*text))
    {
        return E_OUTOFMEMORY;
    }
    m_selecting = true;
    HRESULT hr = text != nullptr ? NotifySelected(selected.Get()) : NotifyCustom();
    m_selecting = false;
    if (FAILED(hr) || generation != m_generation)
    {
        return hr;
    }
    hr = Hide();
    return FAILED(hr) ? hr : S_OK;
}

IFACEMETHODIMP TextReplyPresenter::AddEvents(IPickerEvents *events)
{
    ScopedLock lock(m_lock);
    return m_events.Add(events);
}

IFACEMETHODIMP TextReplyPresenter::RemoveEvents(IPickerEvents *events)
{
    ScopedLock lock(m_lock);
    return m_events.Remove(events);
}

IFACEMETHODIMP TextReplyPresenter::AddEvents(IPickerPageEvents *events)
{
    ScopedLock lock(m_lock);
    return m_pageEvents.Add(events);
}

IFACEMETHODIMP TextReplyPresenter::RemoveEvents(IPickerPageEvents *events)
{
    ScopedLock lock(m_lock);
    return m_pageEvents.Remove(events);
}

IFACEMETHODIMP TextReplyPresenter::Shutdown()
{
    ScopedLock lock(m_lock);
    ++m_generation;
    m_isShutDown = TRUE;
    return Hide();
}

HRESULT TextReplyPresenter::NotifySelected(PCWSTR text)
{
    return SendToAll(m_lock, m_events, [this, text, generation = m_generation](IPickerEvents *events)
    {
        if (generation == m_generation)
        {
            events->OnSelected(text);
        }
    });
}

HRESULT TextReplyPresenter::NotifyCustom()
{
    return SendToAll(m_lock, m_events, [this, generation = m_generation](IPickerEvents *events)
    {
        if (generation == m_generation)
        {
            events->OnCustom();
        }
    });
}

HRESULT TextReplyPresenter::NotifyHidden()
{
    return SendToAll(m_lock, m_events, [this, generation = m_generation](IPickerEvents *events)
    {
        if (generation == m_generation)
        {
            events->OnHidden();
        }
    });
}

HRESULT TextReplyPresenter::NotifyPage(PickerProperty property)
{
    return SendToAll(m_lock, m_pageEvents, [this, property, generation = m_generation](IPickerPageEvents *events)
    {
        if (generation == m_generation)
        {
            events->OnPropertyChanged(property);
        }
    });
}
}

HRESULT CreateTextReplyPresenter(ITextReplyPresenter **presenter)
{
    *presenter = nullptr;
    ComPtr<TextReplyPresenter> made = Make<TextReplyPresenter>();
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
