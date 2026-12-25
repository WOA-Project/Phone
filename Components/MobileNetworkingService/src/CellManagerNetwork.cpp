/*++

Module Name:

    CellManagerNetwork.cpp

Abstract:

    The network: supported and preferred systems, radio, registration and signal.

Environment:

    User mode service

--*/

#include "CellManagerData.h"

using namespace CellStates;

namespace
{

/*++

Routine Description:

    The networks an application can be used in

--*/

DWORD
SystemTypesOfApp(DWORD type)
{
    switch (type)
    {
    case RIL_UICCAPPTYPE_MF_SIM:
    case RIL_UICCAPPTYPE_USIM:
        return RIL_SYSTEMTYPE_3GPP;
    case RIL_UICCAPPTYPE_MF_RUIM:
    case RIL_UICCAPPTYPE_CSIM:
        return RIL_SYSTEMTYPE_CDMA;
    default:
        return 0;
    }
}
} // namespace

//
// Network
//

void
CellManager::ReadSystemTypes()
{
    std::vector<BYTE> data;
    std::vector<BYTE> list;

    if (!Request("GetRadioConfiguration", &data,
                 [&](LPVOID context) { return RIL_GetRadioConfiguration(m_ril, context); }))
    {
        return;
    }

    if (data.size() >= sizeof(RILRADIOCONFIGURATION))
    {
        const RILRADIOCONFIGURATION *current =
            reinterpret_cast<const RILRADIOCONFIGURATION *>(data.data());
        memcpy(m_systemTypes, current->dwSystemTypes, sizeof(m_systemTypes));
        m_radioType = current->dwRadioType;
        return;
    }

    //
    // Only its number. The list of all of them has the rest.
    //
    if (data.size() < sizeof(DWORD) ||
        !Request("GetDevCaps", &list, [&](LPVOID context)
                 { return RIL_GetDevCaps(m_ril, context, RIL_CAPSTYPE_RADIOCONFIGURATIONS); }) ||
        list.size() < sizeof(RILRADIOCONFIGURATIONS))
    {
        return;
    }

    const DWORD id = *reinterpret_cast<const DWORD *>(data.data());
    const RILRADIOCONFIGURATIONS *all =
        reinterpret_cast<const RILRADIOCONFIGURATIONS *>(list.data());
    const size_t available =
        (list.size() - FIELD_OFFSET(RILRADIOCONFIGURATIONS, stConfigurations)) /
        sizeof(RILRADIOCONFIGURATION);

    for (size_t i = 0; i < min(available, static_cast<size_t>(all->dwNumberOfConfigurations)); i++)
    {
        if (all->stConfigurations[i].dwConfigId == id)
        {
            memcpy(m_systemTypes, all->stConfigurations[i].dwSystemTypes, sizeof(m_systemTypes));
            m_radioType = all->stConfigurations[i].dwRadioType;
            return;
        }
    }
}

void
CellManager::ReadRadio(DWORD executor,
                       BOOL turnOn)
{
    std::vector<BYTE> data;

    if (!Request("GetExecutorRFState", &data, [&](LPVOID context)
                 { return RIL_GetExecutorRFState(m_ril, context, executor); }) ||
        data.size() < sizeof(RILEXECUTORRFSTATE))
    {
        return;
    }

    BOOL on = reinterpret_cast<const RILEXECUTORRFSTATE *>(data.data())->fExecutorRFState;

    if (!on && turnOn && !IsKeptOff(executor) && m_config[executor].dwNumApps != 0 &&
        Request("SetExecutorRFState", nullptr, [&](LPVOID context)
                { return RIL_SetExecutorRFState(m_ril, context, executor, TRUE); }))
    {
        on = TRUE;
        m_configured = TRUE;
    }

    m_radio[executor] = on ? CanStateRadioOn : CanStateRadioOff;

    if (!m_changing[executor])
    {
        Publish(executor, CanState, &m_radio[executor], sizeof(m_radio[executor]));
    }
}

void
CellManager::ReadPreferences(DWORD executor)
{
    std::vector<BYTE> data;

    if (!Request("GetSystemSelectionPrefs", &data, [&](LPVOID context)
                 { return RIL_GetSystemSelectionPrefs(m_ril, context, executor); }))
    {
        data.clear();
    }

    PublishPreferences(executor, data);
}

void
CellManager::PublishPreferences(DWORD executor,
                                const std::vector<BYTE> &data)
{
    RegistrationPreferencesData result = {};
    RILSYSTEMSELECTIONPREFS_V2 &preferences = result.preferences;
    DWORD slot;

    for (DWORD i = 0; i < m_config[executor].dwNumApps; i++)
    {
        const RILUICCAPPINFO *app = FindApp(m_config[executor].lphUiccApps[i], &slot);

        if (app != nullptr)
        {
            result.possibleSystemTypes |= SystemTypesOfApp(app->dwUiccAppType);
        }
    }

    result.possibleSystemTypes &= m_systemTypes[executor];
    result.size = sizeof(result);

    if (data.size() >= sizeof(RILSYSTEMSELECTIONPREFS_V1))
    {
        //
        // The second version only has more at the end
        //
        memcpy(&preferences, data.data(), min(data.size(), sizeof(preferences)));
    }
    else
    {
        preferences.dwParams = RIL_PARAM_SSP_EXECUTOR | RIL_PARAM_SSP_SYSTEMTYPES |
                               RIL_PARAM_SSP_MODE | RIL_PARAM_SSP_ROAMINGMODE;
        preferences.dwExecutor = executor;
        preferences.dwSystemTypes = result.possibleSystemTypes;
        preferences.dwMode = RIL_OPSELMODE_AUTOMATIC;
        preferences.dwRoamingMode = RIL_ROAMMODE_AUTOMATIC;
    }

    preferences.cbSize = sizeof(preferences);
    result.setByUser =
        m_preferencesByUser[executor] || preferences.dwMode == RIL_OPSELMODE_MANUAL;

    Publish(executor, RegistrationPreferences, &result, sizeof(result));

    m_preferences[executor] = preferences;

    if (executor == 0)
    {
        CheckNetworkMode(preferences);
    }
}

void
CellManager::ReadRegistration(DWORD executor)
{
    std::vector<BYTE> data;

    if (Request("GetCurrentRegStatus", &data,
                [&](LPVOID context) { return RIL_GetCurrentRegStatus(m_ril, context, executor); }))
    {
        PublishRegistration(data);
    }
}

void
CellManager::PublishRegistration(const std::vector<BYTE> &data)
{
    const DWORD count = static_cast<DWORD>(data.size() / sizeof(RILREGSTATUSINFO));
    RegistrationDetailsData details = {};

    if (count == 0 || count > ARRAYSIZE(details.info) ||
        data.size() % sizeof(RILREGSTATUSINFO) != 0)
    {
        return;
    }

    details.count = count;
    memcpy(details.info, data.data(), data.size());

    const DWORD executor = details.info[0].dwExecutor;

    if (executor >= MaxExecutors)
    {
        return;
    }

    //
    // Without its SIM a registration belongs to no line. A modem that did not get a configuration
    // leaves it out.
    //
    for (DWORD i = 0; i < count; i++)
    {
        if (!(details.info[i].dwParams & RIL_PARAM_REGSI_HUICCAPP) &&
            m_config[executor].dwNumApps != 0)
        {
            details.info[i].dwParams |= RIL_PARAM_REGSI_HUICCAPP;
            details.info[i].hUiccApp = m_config[executor].lphUiccApps[0];
        }
    }

    DWORD systemType = 0;
    DWORD status = 0;
    const RILOPERATORNAMES *names = nullptr;

    for (DWORD i = 0; i < count; i++)
    {
        if (details.info[i].dwParams & RIL_PARAM_REGSI_ACCESSTECHNOLOGY)
        {
            systemType |= details.info[i].ratAccessTechnology.dwSystemType;
        }
    }

    //
    // The last network counts, unless only the first one is registered
    //
    for (DWORD i = count; i-- > 0 && !IsRegistered(status);)
    {
        if (details.info[i].dwParams & RIL_PARAM_REGSI_REGSTATUS)
        {
            status = details.info[i].dwRegStatus;
        }
    }

    const DWORD anyName = RIL_PARAM_ON_LONGNAME | RIL_PARAM_ON_SHORTNAME | RIL_PARAM_ON_NUMNAME;

    for (DWORD i = count; i-- > 0 && names == nullptr;)
    {
        if ((details.info[i].dwParams & RIL_PARAM_REGSI_CURRENTOPERATOR) &&
            (details.info[i].ronCurrentOperator.dwParams & anyName))
        {
            names = &details.info[i].ronCurrentOperator;
        }
    }

    Publish(executor, SystemType, &systemType, sizeof(systemType));
    Publish(executor, RegistrationStatus, &status, sizeof(status));

    m_registration[executor] = status;
    ApplyMediaPreferences(executor);

    WCHAR name[32] = {};

    if (IsRegistered(status) && names != nullptr)
    {
        if (names->dwParams & RIL_PARAM_ON_LONGNAME)
        {
            wcsncpy_s(name, names->wszLongName, _countof(names->wszLongName) - 1);
        }
        else if (names->dwParams & RIL_PARAM_ON_SHORTNAME)
        {
            wcsncpy_s(name, names->wszShortName, _countof(names->wszShortName));
        }
        else
        {
            wcsncpy_s(name, names->wszNumName, _countof(names->wszNumName));
        }
    }

    if (!IsRegistered(status) || names != nullptr)
    {
        Publish(executor, OperatorName, name, sizeof(name));
    }

    Publish(executor, RegistrationDetails, &details, sizeof(details));

    CheckRoaming(executor, details.info[0]);
    WaitForNetwork(executor);

    if (IsRegistered(status))
    {
        CheckNewCard(executor);
    }
}

void
CellManager::ReadSignal(DWORD executor)
{
    std::vector<BYTE> data;

    if (Request("GetSignalQuality", &data,
                [&](LPVOID context) { return RIL_GetSignalQuality(m_ril, context, executor); }))
    {
        PublishSignal(data);
    }
}

void
CellManager::PublishSignal(const std::vector<BYTE> &data)
{
    const DWORD count = static_cast<DWORD>(data.size() / sizeof(RILSIGNALQUALITY));
    const DWORD needed =
        RIL_PARAM_SQ_EXECUTOR | RIL_PARAM_SQ_SYSTEMTYPE | RIL_PARAM_SQ_NUMSIGNALBARS;
    SignalDetailsData details = {};

    if (count == 0 || count > ARRAYSIZE(details.quality) ||
        data.size() % sizeof(RILSIGNALQUALITY) != 0)
    {
        return;
    }

    details.count = count;
    memcpy(details.quality, data.data(), data.size());

    const DWORD executor = details.quality[0].dwExecutor;

    for (DWORD i = 0; i < count; i++)
    {
        if ((details.quality[i].dwParams & needed) != needed ||
            details.quality[i].dwExecutor != executor)
        {
            return;
        }
    }

    if (executor >= MaxExecutors)
    {
        return;
    }

    DWORD bars = 0;

    if (details.quality[count - 1].dwSystemType != 0)
    {
        bars = details.quality[count - 1].nNumSignalBars;
    }
    else if (count > 1 && details.quality[0].dwSystemType != 0)
    {
        bars = details.quality[0].nNumSignalBars;
    }

    Publish(executor, SignalStrengthBars, &bars, sizeof(bars));
    Publish(executor, SignalStrengthDetails, &details, sizeof(details));
}
