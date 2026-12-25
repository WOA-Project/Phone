/*++

Module Name:

    CellManagerRequests.cpp

Abstract:

    What CellularAPI.dll asks for through CellManagerServer.cpp, and the states that go with it:
    networks nearby, IMS and the choice between Wi-Fi and cellular calls.

Environment:

    User mode service

--*/

#include "CellManagerData.h"
#include <future>
#include <memory>

using namespace CellStates;

namespace
{
const auto AnswerTime = std::chrono::seconds(30);
const auto ScanTime = std::chrono::minutes(5);
const auto SelectTime = std::chrono::minutes(3);

//
// CellularAPI has more than these, but only asks for them
//
const DWORD ModemPowerOff = 1;
const DWORD ModemPowerOn = 3;

const DWORD IccIdSize = 10;
const DWORD MaxNameSize = ARRAYSIZE(CardNameData::name) - 1;

std::wstring
NameValue(const BYTE *iccId)
{
    std::wstring name = L"Name";

    for (DWORD i = 0; i < IccIdSize; i++)
    {
        WCHAR digits[3];
        swprintf_s(digits, L"%02X", iccId[i]);
        name += digits;
    }

    return name;
}

DWORD
MediaMaskOf(DWORD status)
{
    switch (status)
    {
    case RIL_REGSTAT_ROAMING:
        return MediaRoaming;
    case RIL_REGSTAT_ROAMING_DOMESTIC:
        return MediaRoamingDomestic;
    default:
        return MediaHome;
    }
}
} // namespace

//
// Requests
//

/*++

Routine Description:

    Does something on the thread of CellManager, as nothing else may touch its data

--*/

HRESULT
CellManager::Run(std::function<HRESULT()> job)
{
    auto promise = std::make_shared<std::promise<HRESULT>>();
    std::future<HRESULT> result = promise->get_future();

    {
        std::lock_guard<std::mutex> lock(m_lock);

        if (m_exit)
        {
            return E_ABORT;
        }

        m_jobs.push_back([promise, job] { promise->set_value(job()); });
    }

    m_changed.notify_all();

    if (result.wait_for(AnswerTime) != std::future_status::ready)
    {
        return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    }

    try
    {
        return result.get();
    }
    catch (const std::future_error &)
    {
        return E_ABORT; // stopped before its turn
    }
}

/*++

Routine Description:

    A request that takes long. The answer, also a missing one, comes to Then on the thread of
    CellManager.

--*/

BOOL
CellManager::Send(const char *name,
                  std::function<HRESULT(LPVOID)> call,
                  std::chrono::seconds timeout,
                  Answer then)
{
    if (m_ril == NULL)
    {
        return FALSE;
    }

    ULONG_PTR id;

    {
        std::lock_guard<std::mutex> lock(m_lock);
        id = ++m_lastRequest;
        Reply &reply = m_replies[id];
        reply.then = std::move(then);
        reply.end = std::chrono::steady_clock::now() + timeout;
    }

    const HRESULT hr = call(reinterpret_cast<LPVOID>(id));

    if (FAILED(hr))
    {
        std::cout << "CellManager: " << name << " was not sent, " << std::hex << hr << std::dec
                  << std::endl;

        std::lock_guard<std::mutex> lock(m_lock);
        m_replies.erase(id);
        return FALSE;
    }

    return TRUE;
}

/*++

Routine Description:

    Gives up on the answers of Send that did not come. m_lock is held.

--*/

void
CellManager::DropLateReplies()
{
    const auto now = std::chrono::steady_clock::now();

    for (auto it = m_replies.begin(); it != m_replies.end();)
    {
        if (it->second.then && it->second.end < now)
        {
            m_jobs.push_back(std::bind(std::move(it->second.then), RIL_RESULT_ERROR,
                                       std::vector<BYTE>()));
            it = m_replies.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

/*++

Routine Description:

    While something changes, the state of the radio says so. EndChange goes back to on or off.

--*/

HRESULT
CellManager::BeginChange(DWORD executor,
                         DWORD state,
                         BOOL radioMustBeOn)
{
    if (executor >= MaxExecutors || !m_present[executor])
    {
        return E_INVALIDARG;
    }

    if (m_changing[executor] || (radioMustBeOn && m_radio[executor] != CanStateRadioOn))
    {
        return E_ILLEGAL_METHOD_CALL;
    }

    m_changing[executor] = TRUE;
    Publish(executor, CanState, &state, sizeof(state));
    return S_OK;
}

void
CellManager::EndChange(DWORD executor)
{
    m_changing[executor] = FALSE;
    Publish(executor, CanState, &m_radio[executor], sizeof(m_radio[executor]));
}

//
// Network search and selection
//

HRESULT
CellManager::ScanOperators(DWORD executor,
                           DWORD systemTypes)
{
    return Run(
        [=]
        {
            HRESULT hr = BeginChange(executor, CanStateScanning, TRUE);

            if (SUCCEEDED(hr) &&
                !Send(
                    "GetOperatorList", [=](LPVOID context)
                    { return RIL_GetOperatorList(m_ril, context, executor, systemTypes); },
                    ScanTime,
                    [=](DWORD code, const std::vector<BYTE> &data)
                    {
                        PublishOperators(executor, code, data);
                        EndChange(executor);
                    }))
            {
                EndChange(executor);
                hr = E_FAIL;
            }

            return hr;
        });
}

void
CellManager::PublishOperators(DWORD executor,
                              DWORD code,
                              const std::vector<BYTE> &data)
{
    AvailableOperatorsData result = {};

    result.time = GetTickCount64(); // the reader sees that a second search is a new one
    result.result = code == RIL_RESULT_OK ? S_OK : E_FAIL;

    if (SUCCEEDED(result.result))
    {
        result.count = static_cast<DWORD>(
            min(data.size() / sizeof(RILOPERATORINFO), ARRAYSIZE(result.operators)));
        memcpy(result.operators, data.data(), result.count * sizeof(RILOPERATORINFO));
    }

    Publish(executor, AvailableOperators, &result, sizeof(result));
}

HRESULT
CellManager::SavePreferences(const RILSYSTEMSELECTIONPREFS_V2 &preferences,
                             DWORD flags)
{
    if (preferences.cbSize != sizeof(preferences))
    {
        return E_INVALIDARG;
    }

    return Run(
        [=]
        {
            const DWORD executor = preferences.dwExecutor;
            HRESULT hr = BeginChange(executor, CanStateSelecting, TRUE);

            if (FAILED(hr))
            {
                return hr;
            }

            RILSYSTEMSELECTIONPREFS_V2 allowed = preferences;

            if (m_systemTypes[executor] != 0)
            {
                allowed.dwSystemTypes &= m_systemTypes[executor];
            }

            if (!Send(
                    "SetSystemSelectionPrefs",
                    [=](LPVOID context)
                    {
                        return RIL_SetSystemSelectionPrefs(
                            m_ril, context, static_cast<RILSETSYSTEMSELECTIONPREFSFLAG>(flags),
                            &allowed);
                    },
                    SelectTime,
                    [=](DWORD code, const std::vector<BYTE> &)
                    {
                        if (code == RIL_RESULT_OK)
                        {
                            m_preferencesByUser[executor] = TRUE;
                        }

                        ReadPreferences(executor);
                        EndChange(executor);
                        ReadRegistration(executor);
                        StopWaiting(executor);
                        WaitForNetwork(executor);
                    }))
            {
                EndChange(executor);
                hr = E_FAIL;
            }

            return hr;
        });
}

HRESULT
CellManager::AvoidNetwork(DWORD executor,
                          DWORD request)
{
    return Run(
        [=]
        {
            return Request("AvoidCDMASystem", nullptr,
                           [=](LPVOID context)
                           {
                               return RIL_AvoidCDMASystem(
                                   m_ril, context, executor,
                                   static_cast<RILCDMAAVOIDANCEREQUESTYPE>(request));
                           })
                       ? S_OK
                       : E_FAIL;
        });
}

//
// Radio
//

/*++

Routine Description:

    Whether the user switched this SIM off. It stays off after a restart.

--*/

BOOL
CellManager::IsKeptOff(DWORD executor)
{
    DWORD off = FALSE;
    DWORD size = sizeof(off);

    return RegGetValueW(HKEY_LOCAL_MACHINE, SettingsKey, ExecutorValue(L"Off", executor).c_str(),
                        RRF_RT_REG_DWORD, nullptr, &off, &size) == ERROR_SUCCESS &&
           off != FALSE;
}

HRESULT
CellManager::ChangeRadio(DWORD executor,
                         BOOL on)
{
    if (executor < MaxExecutors && m_present[executor] && !m_changing[executor] &&
        (m_radio[executor] == CanStateRadioOn) == (on != FALSE))
    {
        return S_FALSE;
    }

    HRESULT hr =
        BeginChange(executor, on ? CanStateTurningOn : CanStateTurningOff, FALSE);

    if (FAILED(hr))
    {
        return hr;
    }

    const DWORD off = !on;
    SaveSetting(ExecutorValue(L"Off", executor), REG_DWORD, &off, sizeof(off));

    if (!Send(
            "SetExecutorRFState", [=](LPVOID context)
            { return RIL_SetExecutorRFState(m_ril, context, executor, on); },
            AnswerTime,
            [=](DWORD, const std::vector<BYTE> &)
            {
                ReadRadio(executor, FALSE);
                EndChange(executor);
            }))
    {
        EndChange(executor);
        hr = E_FAIL;
    }

    return hr;
}

HRESULT
CellManager::SetRadio(DWORD executor,
                      BOOL on)
{
    return Run([=] { return ChangeRadio(executor, on); });
}

HRESULT
CellManager::SetModemPower(DWORD state)
{
    if (state != ModemPowerOff && state != ModemPowerOn)
    {
        return E_INVALIDARG;
    }

    return Run(
        [=]
        {
            HRESULT hr = S_OK;

            for (DWORD executor = 0; executor < MaxExecutors; executor++)
            {
                if (m_present[executor])
                {
                    const HRESULT result = ChangeRadio(executor, state == ModemPowerOn);
                    hr = FAILED(result) ? result : hr;
                }
            }

            return hr;
        });
}

//
// SIM names
//

std::wstring
CellManager::ReadChosenName(const BYTE *iccId)
{
    WCHAR name[MaxNameSize + 1] = {};
    DWORD size = sizeof(name);

    if (RegGetValueW(HKEY_LOCAL_MACHINE, SettingsKey, NameValue(iccId).c_str(), RRF_RT_REG_SZ,
                     nullptr, name, &size) != ERROR_SUCCESS)
    {
        return std::wstring();
    }

    return name;
}

/*++

Routine Description:

    Remembers a name for a SIM card. An empty one brings back that of the operator.

--*/

HRESULT
CellManager::SetCardName(const BYTE *iccId,
                         DWORD size,
                         const WCHAR *name)
{
    if (size != IccIdSize || wcsnlen(name, MaxNameSize + 1) > MaxNameSize)
    {
        return E_INVALIDARG;
    }

    const std::vector<BYTE> id(iccId, iccId + size);
    const std::wstring text = name;

    return Run(
        [=]
        {
            const std::wstring value = NameValue(id.data());

            if (text.empty())
            {
                RegDeleteKeyValueW(HKEY_LOCAL_MACHINE, SettingsKey, value.c_str());
            }
            else
            {
                const HRESULT hr =
                    SaveSetting(value, REG_SZ, text.c_str(),
                                static_cast<DWORD>((text.size() + 1) * sizeof(WCHAR)));

                if (FAILED(hr))
                {
                    return hr;
                }
            }

            PublishCardNames();
            return S_OK;
        });
}

//
// IMS and the choice between Wi-Fi and cellular
//

void
CellManager::ReadImsStatus(DWORD executor)
{
    std::vector<BYTE> data;

    if (Request("GetIMSStatus", &data,
                [&](LPVOID context) { return RIL_GetIMSStatus(m_ril, context, executor); }))
    {
        PublishImsStatus(data);
    }
}

void
CellManager::PublishImsStatus(const std::vector<BYTE> &data)
{
    RILIMSSTATUS_V4 status = {};
    ImsStatusData result = {};

    //
    // Older versions are shorter
    //
    if (data.size() < sizeof(RILIMSSTATUS_V1))
    {
        return;
    }

    memcpy(&status, data.data(), min(data.size(), sizeof(status)));

    const DWORD executor = status.dwParams & RIL_PARAM_IMSSTATUS_EXECUTOR ? status.dwExecutor : 0;

    if (executor >= MaxExecutors)
    {
        return;
    }

    if (status.dwParams & RIL_PARAM_IMSSTATUS_AVAILABLESERVICES)
    {
        result.valid |= RIL_PARAM_IMSSTATUS_AVAILABLESERVICES;
        result.services = status.dwAvailableServices;
    }

    if ((status.dwParams & RIL_PARAM_IMSSTATUS_SYSTEMTYPE) && data.size() >= sizeof(RILIMSSTATUS_V3))
    {
        result.valid |= RIL_PARAM_IMSSTATUS_SYSTEMTYPE;
        result.systemType = status.dwIMSSystemType;
    }

    Publish(executor, ImsStatus, &result, sizeof(result));

    if (result.valid & RIL_PARAM_IMSSTATUS_SYSTEMTYPE)
    {
        if (result.systemType != m_imsSystemType[executor])
        {
            m_imsSystemType[executor] = result.systemType;
            CheckWifiCalling(executor, result.systemType);
        }
    }
}

/*++

Routine Description:

    What the user chose for each kind of network, or what the modem has

--*/

void
CellManager::ReadMediaPreferences(DWORD executor)
{
    MediaPreferencesData &media = m_media[executor];
    std::vector<BYTE> data;
    DWORD size = sizeof(media);

    if (RegGetValueW(HKEY_LOCAL_MACHINE, SettingsKey, ExecutorValue(L"Media", executor).c_str(),
                     RRF_RT_REG_BINARY, nullptr, &media, &size) == ERROR_SUCCESS &&
        size == sizeof(media) && media.count <= ARRAYSIZE(media.preferences))
    {
        Publish(executor, MediaPreferences, &media, sizeof(media));
        return;
    }

    media = {};

    if (!Request("GetPSMediaConfiguration", &data, [&](LPVOID context)
                 { return RIL_GetPSMediaConfiguration(m_ril, context, executor); }) ||
        data.size() < FIELD_OFFSET(RILPSMEDIACONFIGURATIONSET, stMediaConfiguration))
    {
        return;
    }

    const RILPSMEDIACONFIGURATIONSET *set =
        reinterpret_cast<const RILPSMEDIACONFIGURATIONSET *>(data.data());
    const size_t available =
        (data.size() - FIELD_OFFSET(RILPSMEDIACONFIGURATIONSET, stMediaConfiguration)) /
        sizeof(RILPSMEDIACONFIGURATION);

    if (set->dwNumMediaConfiguration > min(available, ARRAYSIZE(media.preferences)))
    {
        return;
    }

    media.setter = MediaSetByModem;
    media.count = set->dwNumMediaConfiguration;

    for (DWORD i = 0; i < media.count; i++)
    {
        media.preferences[i] = {MediaHome | MediaRoaming | MediaRoamingDomestic,
                                set->stMediaConfiguration[i]};
    }

    Publish(executor, MediaPreferences, &media, sizeof(media));
}

/*++

Routine Description:

    Tells the modem the preferences for the network that it is on

--*/

void
CellManager::ApplyMediaPreferences(DWORD executor)
{
    const MediaPreferencesData &media = m_media[executor];
    const DWORD header = FIELD_OFFSET(RILPSMEDIACONFIGURATIONSET, stMediaConfiguration);

    if (media.setter == MediaSetByModem || media.count == 0)
    {
        return;
    }

    std::vector<RILPSMEDIACONFIGURATION> chosen;

    for (DWORD i = 0; i < media.count; i++)
    {
        if (media.preferences[i].networks & MediaMaskOf(m_registration[executor]))
        {
            chosen.push_back(media.preferences[i].configuration);
        }
    }

    std::vector<BYTE> data(header + chosen.size() * sizeof(RILPSMEDIACONFIGURATION));
    RILPSMEDIACONFIGURATIONSET *set = reinterpret_cast<RILPSMEDIACONFIGURATIONSET *>(data.data());

    set->cbSize = static_cast<DWORD>(data.size());
    set->dwExecutor = executor;
    set->dwNumMediaConfiguration = static_cast<DWORD>(chosen.size());

    if (chosen.empty())
    {
        return;
    }

    memcpy(data.data() + header, chosen.data(), data.size() - header);

    if (data == m_appliedMedia[executor])
    {
        return;
    }

    if (Request("SetPSMediaConfiguration", nullptr, [&](LPVOID context)
                { return RIL_SetPSMediaConfiguration(m_ril, context, set); }))
    {
        m_appliedMedia[executor] = data;
    }
}

HRESULT
CellManager::SaveMediaPreferences(DWORD executor,
                                  const BYTE *preferences,
                                  DWORD size,
                                  DWORD setter)
{
    MediaPreferencesData media = {};

    if (size % sizeof(MediaPreference) != 0 || size > sizeof(media.preferences))
    {
        return E_INVALIDARG;
    }

    media.setter = setter;
    media.count = size / sizeof(MediaPreference);
    memcpy(media.preferences, preferences, size);

    return Run(
        [=]
        {
            if (executor >= MaxExecutors || !m_present[executor])
            {
                return E_INVALIDARG;
            }

            const HRESULT hr = SaveSetting(ExecutorValue(L"Media", executor), REG_BINARY, &media,
                                           sizeof(media));

            if (SUCCEEDED(hr))
            {
                m_media[executor] = media;
                Publish(executor, MediaPreferences, &media, sizeof(media));
                ApplyMediaPreferences(executor);
            }

            return hr;
        });
}
