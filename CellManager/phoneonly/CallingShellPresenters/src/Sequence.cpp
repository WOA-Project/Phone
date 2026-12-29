/*++

Module Name:

    Sequence.cpp

Abstract:

    Hand a copy of a list to the page, one entry after the other: texts and numbers

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <vector>
#include <wrl/client.h>
#include <wrl/implements.h>
#include "Launcher.h"
#include "ListModel.h"
#include "ListPicker.h"

using namespace Microsoft::WRL;

namespace
{
class TextSequence : public RuntimeClass<RuntimeClassFlags<ClassicCom>, ITextSequence>
{
public:
    HRESULT RuntimeClassInitialize(const TextList *texts);

    IFACEMETHODIMP GetNext(HSTRING *text) override;

private:
    TextList m_texts;
    const TextList::Node *m_next = nullptr;
};

class NumberSequence : public RuntimeClass<RuntimeClassFlags<ClassicCom>, INumberSequence>
{
public:
    HRESULT RuntimeClassInitialize(const DWORD *numbers, size_t count);

    IFACEMETHODIMP GetNext(DWORD *number) override;

private:
    std::vector<DWORD> m_numbers;
    size_t m_next = 0;
};

HRESULT TextSequence::RuntimeClassInitialize(const TextList *texts)
{
    if (!m_texts.Assign(*texts))
    {
        return E_OUTOFMEMORY;
    }
    m_next = m_texts.First();
    return S_OK;
}

//
// If the string cannot be made the next call tries the same text again
//
HRESULT TextSequence::GetNext(HSTRING *text)
{
    *text = nullptr;
    if (m_next != nullptr)
    {
        HRESULT hr = m_next->Value.CopyTo(text);
        if (FAILED(hr))
        {
            return hr;
        }
        m_next = m_next->Next;
    }
    return S_OK;
}

HRESULT NumberSequence::RuntimeClassInitialize(const DWORD *numbers, size_t count)
{
    try
    {
        m_numbers.assign(numbers, numbers + count);
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }
    return S_OK;
}

HRESULT NumberSequence::GetNext(DWORD *number)
{
    *number = m_next < m_numbers.size() ? m_numbers[m_next++] : 0;
    return S_OK;
}
}

HRESULT CreateTextSequence(const TextList *texts, ITextSequence **sequence)
{
    *sequence = nullptr;
    ComPtr<TextSequence> made;
    HRESULT hr = MakeAndInitialize<TextSequence>(&made, texts);
    if (FAILED(hr))
    {
        return hr;
    }
    *sequence = made.Detach();
    return S_OK;
}

HRESULT CreateNumberSequence(const DWORD *numbers, size_t count, INumberSequence **sequence)
{
    *sequence = nullptr;
    ComPtr<NumberSequence> made;
    HRESULT hr = MakeAndInitialize<NumberSequence>(&made, numbers, count);
    if (FAILED(hr))
    {
        return hr;
    }
    *sequence = made.Detach();
    return S_OK;
}
