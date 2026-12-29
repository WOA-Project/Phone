/*++

Module Name:

    EventSinks.h

Abstract:

    Small holders the presenters share: a check that ends the process, a lock that is left at the end
    of the scope, and the list of those that called Advise.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <list>
#include <new>
#include <wrl/client.h>

//
// The original ends the process where its programmers saw no way to go on
//
inline void FailFastUnless(bool condition)
{
    if (!condition)
    {
        __fastfail(FAST_FAIL_FATAL_APP_EXIT);
    }
}

//
// What the programmers took for granted. The original reports it when it is not so, at most once a
// minute for each place, and goes on. The report is left out, the places are kept.
//
inline void Expect(bool)
{
}

class CriticalSection
{
public:
    CriticalSection()
    {
        InitializeCriticalSectionEx(&m_section, 0, 0);
    }

    ~CriticalSection()
    {
        DeleteCriticalSection(&m_section);
    }

    CriticalSection(const CriticalSection&) = delete;
    CriticalSection& operator=(const CriticalSection&) = delete;

    CRITICAL_SECTION *Get()
    {
        return &m_section;
    }

private:
    CRITICAL_SECTION m_section;
};

class ScopedLock
{
public:
    explicit ScopedLock(CriticalSection &section) : m_section(section.Get())
    {
        EnterCriticalSection(m_section);
    }

    ~ScopedLock()
    {
        Leave();
    }

    ScopedLock(const ScopedLock&) = delete;
    ScopedLock& operator=(const ScopedLock&) = delete;

    void Leave()
    {
        if (m_section != nullptr)
        {
            LeaveCriticalSection(m_section);
            m_section = nullptr;
        }
    }

private:
    CRITICAL_SECTION *m_section;
};

//
// The caller holds its lock
//
template <typename Events>
class EventSinks
{
public:
    typedef std::list<Microsoft::WRL::ComPtr<Events>> List;

    HRESULT Add(Events *events)
    {
        try
        {
            m_list.emplace_back(events);
        }
        catch (const std::bad_alloc&)
        {
            return E_OUTOFMEMORY;
        }
        return S_OK;
    }

    HRESULT Remove(Events *events)
    {
        for (auto entry = m_list.begin(); entry != m_list.end(); ++entry)
        {
            if (entry->Get() == events)
            {
                m_list.erase(entry);
                return S_OK;
            }
        }
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }

    bool IsEmpty() const
    {
        return m_list.empty();
    }

    //
    // Events are sent from a copy, so a listener may leave the list meanwhile
    //
    HRESULT Copy(List *copy) const
    {
        try
        {
            *copy = m_list;
        }
        catch (const std::bad_alloc&)
        {
            return E_OUTOFMEMORY;
        }
        return S_OK;
    }

private:
    List m_list;
};
