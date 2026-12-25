/*++

Module Name:

    AdapterObjects.h

Abstract:

    What Adapter.cpp and Dial.cpp share.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once

#include "Adapter.h"

//
// The 19564 service recognised emergency numbers and dialled them with a separate method. Later
// services send every number to Dial, so the list is kept here, from the same source.
//
class EmergencyNumbers : public Object<EmergencyModeChanges>
{
    CRITICAL_SECTION m_lock;
    WCHAR (*m_numbers)[9] = nullptr;
    DWORD m_count = 0;
    CellularRoot *m_root = nullptr;

  public:
    EmergencyNumbers()
    {
        InitializeCriticalSection(&m_lock);
    }

    ~EmergencyNumbers()
    {
        delete[] m_numbers;
        DeleteCriticalSection(&m_lock);
    }

    void
    Start(IUnknown *factory)
    {
        CellularFactory *source = nullptr;
        CellularApiHelper *helper = nullptr;
        HRESULT hr =
            factory->QueryInterface(IID_CellularFactory, reinterpret_cast<void **>(&source));
        if (SUCCEEDED(hr))
        {
            hr = source->GetCellularApiHelper(&helper);
        }
        if (SUCCEEDED(hr) && !helper)
        {
            hr = E_UNEXPECTED;
        }
        if (SUCCEEDED(hr))
        {
            hr = helper->GetCellularApiRoot(&m_root);
        }
        if (SUCCEEDED(hr) && !m_root)
        {
            hr = E_UNEXPECTED;
        }
        if (SUCCEEDED(hr) && FAILED(hr = m_root->RegisterEmergencyModeChanges(this)))
        {
            SafeRelease(m_root);
        }
        SafeRelease(helper);
        SafeRelease(source);
        if (FAILED(hr))
        {
            Log("no emergency number list: %08lx", hr);
        }
    }

    void
    Stop()
    {
        if (m_root)
        {
            m_root->UnregisterEmergencyModeChanges(this);
        }
        SafeRelease(m_root);
    }

    bool
    IsKnown()
    {
        Lock lock(m_lock);
        return m_count != 0;
    }

    bool
    Contains(LPCWSTR number)
    {
        if (!number || !*number)
        {
            return false;
        }
        Lock lock(m_lock);
        for (DWORD i = 0; i < m_count; i++)
        {
            if (!wcscmp(m_numbers[i], number))
            {
                return true;
            }
        }
        return false;
    }

    STDMETHODIMP
    OnEmergencyModeChanged() override
    {
        return S_OK;
    }

    STDMETHODIMP
    OnEmergencyNumberListChanged(const EmergencyNumberList *list) override
    {
        //
        // An empty list does not replace a good one, as in the original.
        //
        if (!list || !list->Count)
        {
            return S_OK;
        }
        WCHAR(*numbers)[9] = new WCHAR[list->Count][9]();
        DWORD count = 0;
        for (DWORD i = 0; i < list->Count; i++)
        {
            const EmergencyNumber &entry = list->Entries[i];
            if (!(entry.Flags & 8) || !entry.Number[0])
            {
                continue;
            }
            CopyMemory(numbers[count++], entry.Number, sizeof(entry.Number));
        }
        Lock lock(m_lock);
        delete[] m_numbers;
        m_numbers = numbers;
        m_count = count;
        return S_OK;
    }
};

HRESULT
DialNumber(OldLine *line,
           OldCellularLine *cellular,
           EmergencyNumbers *emergency,
           LineState *state,
           const DWORD *callId,
           int options,
           LPCWSTR number,
           int flags,
           LPCWSTR text,
           bool asks, // the service does not ask about video charges itself
           OPERATION op);

HRESULT
CheckOwner(LPCWSTR app,
           LPCWSTR user);

HRESULT
GetOwner(void *app,
         DWORD *type);
