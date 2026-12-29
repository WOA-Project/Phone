/*++

Module Name:

    QuietHoursRules.cpp

Abstract:

    Which calls and messages get through: TelephonyQuietHoursSettingsImpl and QuietHoursCallHistory of
    QuietHours.dll 28020. Since 29617 the class of Windows answers E_NOTIMPL.

    The original ran in the notification service of the user, next to the settings. Here the
    settings are asked from the phone service.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "QuietHours.h"
#include <new>
#include <vector>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace
{
const size_t MaxCallers = 10;
const UINT64 RepeatTime = 180 * 10000000ull; // three minutes

UINT64 Now()
{
    FILETIME time;
    GetSystemTimeAsFileTime(&time);
    return (static_cast<UINT64>(time.dwHighDateTime) << 32) | time.dwLowDateTime;
}

struct Text
{
    PWSTR Value = nullptr;

    Text() = default;
    Text(const Text&) = delete;
    Text& operator=(const Text&) = delete;
    ~Text()
    {
        CoTaskMemFree(Value);
    }
};

struct TextList
{
    UINT Count = 0;
    PWSTR *Values = nullptr;

    TextList() = default;
    TextList(const TextList&) = delete;
    TextList& operator=(const TextList&) = delete;
    ~TextList()
    {
        for (UINT i = 0; (Values != nullptr) && (i < Count); i++)
        {
            CoTaskMemFree(Values[i]);
        }
        CoTaskMemFree(Values);
    }

    bool Has(PCWSTR text) const
    {
        for (UINT i = 0; (Values != nullptr) && (i < Count); i++)
        {
            if ((Values[i] != nullptr) && (wcscmp(Values[i], text) == 0))
            {
                return true;
            }
        }
        return false;
    }
};

//
// QuietHoursCallHistory: the last callers, the newest first.
//
class RecentCallers
{
    struct Caller
    {
        std::wstring Number;
        UINT64 Time;
    };

    SRWLOCK m_lock = SRWLOCK_INIT;
    std::vector<Caller> m_callers;

    bool Add(PCWSTR number, UINT64 now)
    {
        if (m_callers.size() >= MaxCallers)
        {
            m_callers.pop_back();
        }
        m_callers.insert(m_callers.begin(), {number, now});

        for (auto caller = m_callers.begin() + 1; caller != m_callers.end(); ++caller)
        {
            if ((caller->Time == now) || (static_cast<INT64>(now - caller->Time) >= static_cast<INT64>(RepeatTime)))
            {
                m_callers.erase(caller, m_callers.end());
                break;
            }
            if (IsSameCaller(caller->Number.c_str(), number))
            {
                m_callers.erase(caller);
                return true;
            }
        }
        return false;
    }

public:
    bool HandleRepeatedCall(PCWSTR number)
    {
        AcquireSRWLockExclusive(&m_lock);
        bool repeated = false;
        try
        {
            repeated = Add((number != nullptr) ? number : L"", Now());
        }
        catch (const std::exception&)
        {
        }
        ReleaseSRWLockExclusive(&m_lock);
        return repeated;
    }
};

RecentCallers g_callers;

class QuietHoursRules : public Object<TelephonyQuietHours>
{
    const ComPtr<QuietHoursSettings> m_settings;

    //
    // With the profile that is active while quiet hours are off everything gets through.
    //
    HRESULT IsSettingEnabled(int setting, BOOL& enabled)
    {
        Text active;
        Text off;
        enabled = FALSE;
        HRESULT hr = m_settings->get_ActiveProfile(&active.Value);
        if (SUCCEEDED(hr))
        {
            hr = m_settings->get_OffProfileId(&off.Value);
        }
        if (FAILED(hr))
        {
            return hr;
        }
        if ((active.Value == nullptr) || (off.Value == nullptr))
        {
            return E_UNEXPECTED;
        }
        if (wcscmp(off.Value, active.Value) == 0)
        {
            enabled = TRUE;
            return S_OK;
        }

        ComPtr<QuietHoursProfile> profile;
        hr = m_settings->GetProfile(active.Value, profile.GetAddressOf());
        return SUCCEEDED(hr) ? profile->GetSetting(setting, &enabled) : hr;
    }

    HRESULT ShouldContactBreakthrough(PCWSTR contact, BOOL& allowed)
    {
        HRESULT hr;
        allowed = FALSE;
        if (contact != nullptr)
        {
            Text active;
            ComPtr<QuietHoursProfile> profile;
            TextList contacts;
            hr = m_settings->get_ActiveProfile(&active.Value);
            if (SUCCEEDED(hr))
            {
                hr = m_settings->GetProfile(active.Value, profile.GetAddressOf());
            }
            if (SUCCEEDED(hr))
            {
                hr = profile->GetAllowedContacts(&contacts.Count, &contacts.Values);
            }
            if (FAILED(hr))
            {
                return hr;
            }
            if (contacts.Has(contact))
            {
                allowed = TRUE;
                return S_OK;
            }
        }

        BOOL withoutPinned;
        hr = IsSettingEnabled(QuietHoursNoPinnedContacts, withoutPinned);
        if (FAILED(hr) || withoutPinned)
        {
            return hr;
        }
        ComPtr<QuietHoursPinnedContacts> list;
        TextList pinned;
        hr = m_settings->get_PinnedContacts(list.GetAddressOf());
        if (SUCCEEDED(hr))
        {
            hr = list->GetPinnedContactList(&pinned.Count, &pinned.Values);
        }
        if (SUCCEEDED(hr))
        {
            allowed = (contact != nullptr) && pinned.Has(contact);
        }
        return hr;
    }

public:
    explicit QuietHoursRules(QuietHoursSettings *settings) : m_settings(settings)
    {
    }

    STDMETHODIMP ShouldAllowAllCalls(BOOL *allowed) override
    {
        return IsSettingEnabled(QuietHoursAllCalls, *allowed);
    }

    STDMETHODIMP ShouldAllowCall(PCWSTR contact, PCWSTR number, BOOL *allowed) override
    {
        BOOL yes = FALSE;
        HRESULT hr = S_OK;
        if (g_callers.HandleRepeatedCall(number))
        {
            hr = IsSettingEnabled(QuietHoursRepeatedCalls, yes);
        }
        if (SUCCEEDED(hr) && !yes)
        {
            hr = ShouldAllowAllCalls(&yes);
        }
        if (SUCCEEDED(hr) && !yes)
        {
            hr = ShouldContactBreakthrough(contact, yes);
        }
        if (SUCCEEDED(hr))
        {
            *allowed = yes;
        }
        return hr;
    }

    STDMETHODIMP EnterEmergencyMode() override
    {
        ComPtr<QuietMomentsManager> manager;
        ComPtr<QuietMoment> moment;
        HRESULT hr = m_settings->get_QuietMomentsManager(manager.GetAddressOf());
        if (SUCCEEDED(hr))
        {
            hr = manager->GetQuietMoment(QuietMomentEmergency, moment.GetAddressOf());
        }
        if (SUCCEEDED(hr))
        {
            moment->put_IsApplicable(TRUE);
        }
        return hr;
    }

    STDMETHODIMP ShouldAllowAllMessages(BOOL *allowed) override
    {
        return IsSettingEnabled(QuietHoursAllMessages, *allowed);
    }

    //
    // Nobody asks these two any more.
    //
    STDMETHODIMP ShouldAllowMessage(PCWSTR, PCWSTR, BOOL *) override
    {
        return E_NOTIMPL;
    }
    STDMETHODIMP ShouldAllowVoipCall(PCWSTR, BOOL *) override
    {
        return E_NOTIMPL;
    }
};
}

HRESULT CreateQuietHoursRules(QuietHoursSettings *settings, TelephonyQuietHours **rules)
{
    *rules = new (std::nothrow) QuietHoursRules(settings);
    return (*rules != nullptr) ? S_OK : E_OUTOFMEMORY;
}
