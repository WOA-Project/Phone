/*++

Module Name:

    SpecialNumberList.cpp

Abstract:

    Which numbers are emergency numbers. The phone service had this until 23595, where the
    code here comes from; since 25300 it does not know emergency calls on a line of a SIM.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "LineShim.h"

SpecialNumberList::~SpecialNumberList()
{
    delete[] m_numbers;
}

HRESULT SpecialNumberList::Initialize(IUnknown *cellularFactory)
{
    CellularFactory *factory = nullptr;
    CellularApiHelper *helper = nullptr;

    HRESULT hr = cellularFactory->QueryInterface(IID_CellularFactory, reinterpret_cast<void **>(&factory));
    if (SUCCEEDED(hr))
    {
        hr = factory->GetCellularApiHelper(&helper);
    }
    if (SUCCEEDED(hr))
    {
        hr = (helper != nullptr) ? helper->GetCellularApiRoot(&m_root) : E_UNEXPECTED;
    }
    if (SUCCEEDED(hr))
    {
        hr = (m_root != nullptr) ? m_root->RegisterEmergencyModeChanges(this) : E_UNEXPECTED;
        if (FAILED(hr))
        {
            SafeRelease(m_root);
        }
    }
    SafeRelease(helper);
    SafeRelease(factory);
    return hr;
}

void SpecialNumberList::Shutdown()
{
    if (m_root != nullptr)
    {
        m_root->UnregisterEmergencyModeChanges(this);
        SafeRelease(m_root);
    }
}

bool SpecialNumberList::IsEmergencyNumber(PCWSTR number)
{
    bool found = false;

    AcquireSRWLockShared(&m_lock);
    if ((number != nullptr) && (*number != 0))
    {
        for (ULONG i = 0; (i < m_count) && !found; i++)
        {
            found = wcscmp(m_numbers[i], number) == 0;
        }
    }
    ReleaseSRWLockShared(&m_lock);
    return found;
}

bool SpecialNumberList::HasNumbers()
{
    AcquireSRWLockShared(&m_lock);
    const bool result = m_count != 0;
    ReleaseSRWLockShared(&m_lock);
    return result;
}

HRESULT SpecialNumberList::OnEmergencyModeChanged()
{
    return S_OK;
}

//
// An empty list never takes the place of a known one.
//
HRESULT SpecialNumberList::OnEmergencyNumberListChanged(const EmergencyNumberList *list)
{
    const DWORD hasNumber = 0x8;

    if ((list == nullptr) || (list->Count == 0))
    {
        return S_OK;
    }

    auto numbers = new (std::nothrow) WCHAR[list->Count][ARRAYSIZE(EmergencyNumber::Number) + 1]();
    if (numbers == nullptr)
    {
        return E_OUTOFMEMORY;
    }

    ULONG count = 0;
    for (ULONG i = 0; i < list->Count; i++)
    {
        const EmergencyNumber& entry = list->Entries[i];
        if ((entry.Flags & hasNumber) != 0)
        {
            wcsncpy_s(numbers[count++], entry.Number, ARRAYSIZE(entry.Number));
        }
    }

    AcquireSRWLockExclusive(&m_lock);
    auto old = m_numbers;
    m_numbers = numbers;
    m_count = count;
    ReleaseSRWLockExclusive(&m_lock);
    delete[] old;
    return S_OK;
}
