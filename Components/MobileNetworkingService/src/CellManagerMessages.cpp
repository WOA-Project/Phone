/*++

Module Name:

    CellManagerMessages.cpp

Abstract:

    When the user has to know or decide something about the network. The conditions are those of
    CCellularModemContainer and CCanContainer in WwanSvc of 18362. Some depend on settings that the
    maker of the phone or the operator makes, and are off without them.

Environment:

    User mode, ARM64

--*/

#include "CellManagerData.h"
#include <memory>
#include "Wwapi.h"

using namespace CellStates;

namespace
{
const WCHAR DeviceSettings[] = L"SOFTWARE\\Microsoft\\Cellular\\MVSettings\\DeviceSpecific";
const WCHAR DeviceCellUx[] = L"SOFTWARE\\Microsoft\\Cellular\\MVSettings\\DeviceSpecific\\CellUX";
const WCHAR OperatorSettings[] =
    L"SOFTWARE\\Microsoft\\Cellular\\MVSettings\\IMSISpecific\\Default\\General";

const DWORD DefaultWait = 60; // seconds
const DWORD LongestWait = 600;

const DWORD RoamingNever = 0;
const DWORD RoamingEverywhere = 2;

//
// The connection to the internet, and all of them
//
const GUID InternetProfiles = {
    0x3e5545d2, 0x1137, 0x4dc8, {0xa1, 0x98, 0x33, 0xf1, 0xc6, 0x57, 0x51, 0x5f}};
const GUID AllProfiles = {
    0x31a32d76, 0xe07f, 0x499d, {0x8f, 0xa3, 0xdd, 0xa7, 0x3b, 0xa7, 0x70, 0x57}};

DWORD
ReadNumber(const WCHAR *key,
           const WCHAR *name,
           DWORD missing)
{
    DWORD value;
    DWORD size = sizeof(value);

    return RegGetValueW(HKEY_LOCAL_MACHINE, key, name, RRF_RT_REG_DWORD, nullptr, &value, &size) ==
                   ERROR_SUCCESS
               ? value
               : missing;
}

std::chrono::seconds
WaitTime(const WCHAR *key,
         const WCHAR *name)
{
    const DWORD seconds = ReadNumber(key, name, DefaultWait);

    return std::chrono::seconds(seconds >= 1 && seconds < LongestWait ? seconds : DefaultWait);
}

/*++

Routine Description:

    Some messages are about a change, so the first time says nothing. TRUE from the second time on.

--*/

BOOL
SeenBefore(const WCHAR *name)
{
    if (ReadNumber(SettingsKey, name, FALSE))
    {
        return TRUE;
    }

    const DWORD seen = TRUE;
    SaveSetting(name, REG_DWORD, &seen, sizeof(seen));
    return FALSE;
}

//
// The mobile data settings of WwanSvc for one SIM card
//
class WwanSettings
{
  public:
    explicit WwanSettings(DWORD executor)
    {
        DWORD version;
        WWAN_INTERFACE_INFO_LIST *list = nullptr;

        if (WwanOpenHandle(1, nullptr, &version, &m_client) != ERROR_SUCCESS)
        {
            m_client = NULL;
            return;
        }

        if (WwanEnumerateInterfaces(m_client, nullptr, &list) == ERROR_SUCCESS && list != nullptr)
        {
            for (DWORD i = 0; i < list->dwNumberOfItems && !m_found; i++)
            {
                if (list->InterfaceInfo[i].dwIndex == executor)
                {
                    m_interface = list->InterfaceInfo[i].InterfaceGuid;
                    m_found = TRUE;
                }
            }

            WwanFreeMemory(list);
        }
    }

    ~WwanSettings()
    {
        if (m_client != NULL)
        {
            WwanCloseHandle(m_client, nullptr);
        }
    }

    WwanSettings(const WwanSettings &) = delete;
    WwanSettings &
    operator=(const WwanSettings &) = delete;

    //
    // FALSE when it is not known
    //
    BOOL
    Read(WWAN_INTF_OPCODE setting,
         DWORD *value) const
    {
        struct
        {
            GUID profiles;
            DWORD value;
        } entry;
        DWORD size = 0;
        void *data = nullptr;
        BOOL result = FALSE;

        if (!m_found || WwanQueryInterface(m_client, &m_interface, setting, nullptr, &size, &data,
                                           nullptr, nullptr) != ERROR_SUCCESS)
        {
            return FALSE;
        }

        if (data != nullptr && size >= sizeof(DWORD))
        {
            const BYTE *bytes = static_cast<const BYTE *>(data);
            const DWORD count = min(*static_cast<const DWORD *>(data),
                                    (size - sizeof(DWORD)) / sizeof(entry));

            for (DWORD i = 0; i < count; i++)
            {
                memcpy(&entry, bytes + sizeof(DWORD) + i * sizeof(entry), sizeof(entry));

                if (entry.profiles == InternetProfiles ||
                    (entry.profiles == AllProfiles && !result))
                {
                    *value = entry.value;
                    result = TRUE;
                }
            }
        }

        WwanFreeMemory(data);
        return result;
    }

    HRESULT
    AllowRoaming(BOOL allow) const
    {
        WWAN_DATA_ROAMING roaming = {InternetProfiles, allow ? RoamingEverywhere : RoamingNever};

        return m_found ? HRESULT_FROM_WIN32(
                             WwanSetInterface(m_client, &m_interface, WwanIntfOpcodeDataRoaming,
                                              sizeof(roaming), &roaming, nullptr, nullptr, nullptr))
                       : E_FAIL;
    }

  private:
    HANDLE m_client = NULL;
    GUID m_interface = {};
    BOOL m_found = FALSE;
};
} // namespace

void
CellManager::ShowMessage(CellMessage message,
                         DWORD executor,
                         CellMessages::Answer answer)
{
    std::wstring name;

    if (m_present[0] && m_present[1] && executor < m_cards.size())
    {
        name = m_cards[executor].name;
    }

    m_messages.Show(message, executor, std::to_wstring(executor + 1), name, std::move(answer));
}

/*++

Routine Description:

    Asks once for each foreign network whether it may be used for data. Only on phones whose maker
    wants that, and not when data is off or roaming is allowed already.

--*/

void
CellManager::CheckRoaming(DWORD executor,
                          const RILREGSTATUSINFO &registration)
{
    const DWORD code = RIL_PARAM_NETWORKCODE_MCC | RIL_PARAM_NETWORKCODE_MNC;
    DWORD value;

    if (m_registration[executor] != RIL_REGSTAT_ROAMING)
    {
        m_messages.Withdraw(CellMessage::AllowRoaming, executor);
        return;
    }

    if (!ReadNumber(DeviceSettings, L"SuggestDataRoamingARD", FALSE) ||
        !(registration.dwParams & RIL_PARAM_REGSI_NETWORKCODE) ||
        (registration.rncNetworkCode.dwParams & code) != code)
    {
        return;
    }

    const std::wstring last = ExecutorValue(L"LastRoamingPlmnCan", executor + 1);
    const DWORD network =
        registration.rncNetworkCode.dwMNC | (registration.rncNetworkCode.dwMCC << 16);

    if (ReadNumber(SettingsKey, last.c_str(), 0) == network)
    {
        return;
    }

    SaveSetting(last, REG_DWORD, &network, sizeof(network));

    const WwanSettings settings(executor);

    if ((settings.Read(WwanIntfOpcodeDataEnablement, &value) && !value) ||
        (settings.Read(WwanIntfOpcodeDataRoaming, &value) && value == RoamingEverywhere))
    {
        return;
    }

    ShowMessage(CellMessage::AllowRoaming, executor,
                [executor](int button)
                {
                    if (button >= 0)
                    {
                        const HRESULT hr = WwanSettings(executor).AllowRoaming(button == 0);

                        if (FAILED(hr))
                        {
                            std::cout << "CellManager: data roaming was not set, " << std::hex << hr
                                      << std::dec << std::endl;
                        }
                    }
                });
}

/*++

Routine Description:

    Another SIM card, while mobile data is off

--*/

void
CellManager::CheckNewCard(DWORD executor)
{
    DWORD on;

    if (executor >= m_cards.size() || !m_cards[executor].active)
    {
        return;
    }

    const BYTE(&current)[10] = m_cards[executor].iccId;
    const std::wstring name = ExecutorValue(L"Card", executor);
    BYTE last[sizeof(current)] = {};
    DWORD size = sizeof(last);
    const BOOL known = RegGetValueW(HKEY_LOCAL_MACHINE, SettingsKey, name.c_str(),
                                    RRF_RT_REG_BINARY, nullptr, last, &size) == ERROR_SUCCESS &&
                       size == sizeof(last);

    if (known && !memcmp(last, current, sizeof(last)))
    {
        return;
    }

    if (WwanSettings(executor).Read(WwanIntfOpcodeDataEnablement, &on))
    {
        SaveSetting(name, REG_BINARY, current, sizeof(current));

        if (known && !on)
        {
            ShowMessage(CellMessage::DataIsOff, executor);
        }
    }
}

/*++

Routine Description:

    A phone for both kinds of networks says when it only uses one of them, or both again

--*/

void
CellManager::CheckNetworkMode(const RILSYSTEMSELECTIONPREFS_V2 &preferences)
{
    const DWORD types = preferences.dwSystemTypes;
    const DWORD last = m_modeTypes;

    m_modeTypes = types;

    if (m_radioType != RIL_RADIOTYPE_MULTIMODE || m_present[1] || types == 0 || last == 0 ||
        types == last || !SeenBefore(L"ShowWorldModeARDs"))
    {
        return;
    }

    m_messages.Withdraw(CellMessage::GlobalMode, 0);
    m_messages.Withdraw(CellMessage::GsmMode, 0);
    m_messages.Withdraw(CellMessage::CdmaMode, 0);

    const BOOL gsm = (types & RIL_SYSTEMTYPE_3GPP) != 0;
    const BOOL cdma = (types & RIL_SYSTEMTYPE_CDMA) != 0;

    if (gsm || cdma)
    {
        ShowMessage(gsm && cdma ? CellMessage::GlobalMode
                                : (gsm ? CellMessage::GsmMode : CellMessage::CdmaMode),
                    0);
    }
}

/*++

Routine Description:

    Some operators want it known that emergency calls may fail over Wi-Fi

--*/

void
CellManager::CheckWifiCalling(DWORD executor,
                              DWORD systemType)
{
    if (systemType != RIL_IMSSYSTEMTYPE_WIFI ||
        !ReadNumber(DeviceCellUx, L"ShowWifiCallingEmergencyCallWarning", FALSE) ||
        !ReadNumber(SettingsKey, L"ShowWifiCallingEmergencyCallWarningARD", TRUE))
    {
        return;
    }

    ShowMessage(CellMessage::WifiEmergency, executor,
                [](int button)
                {
                    if (button == 0)
                    {
                        const DWORD show = FALSE;
                        SaveSetting(L"ShowWifiCallingEmergencyCallWarningARD", REG_DWORD, &show,
                                    sizeof(show));
                    }
                });
}

/*++

Routine Description:

    A CDMA phone that the network sets up. Every message comes once, and none goes back.

--*/

void
CellManager::ShowActivation(const std::vector<BYTE> &data)
{
    RILPROVISIONSTATUS status = {};
    CellMessage message;

    if (data.size() < sizeof(status))
    {
        return;
    }

    memcpy(&status, data.data(), sizeof(status));

    switch (status.dwProvisionStatus)
    {
    case RIL_PROVISIONSTAT_NEEDED:
        if (m_radio[0] == CanStateRadioOn || m_radio[1] == CanStateRadioOn)
        {
            return;
        }

        message = CellMessage::ActivationWithoutRadio;
        break;

    case RIL_PROVISIONSTAT_STARTED:
    case RIL_PROVISIONSTAT_BIP_STARTED:
        message = CellMessage::Activating;
        break;

    case RIL_PROVISIONSTAT_FAILURE_END:
    case RIL_PROVISIONSTAT_FAILURE_RETRY:
        message = CellMessage::ActivationFailed;
        break;

    case RIL_PROVISIONSTAT_BIP_SUCCESS:
        message = CellMessage::Activated;
        break;

    default:
        return;
    }

    if (static_cast<int>(message) <= m_activation)
    {
        return;
    }

    if (m_activation != 0)
    {
        m_messages.Withdraw(static_cast<CellMessage>(m_activation), 0);
    }

    m_activation = static_cast<int>(message);
    ShowMessage(message, 0);
}

/*++

Routine Description:

    Gives the SIM card some time to find the network that the user chose. Also for phones that are
    limited to one kind of network, if their maker wants that.

--*/

void
CellManager::WaitForNetwork(DWORD executor)
{
    const RILSYSTEMSELECTIONPREFS_V2 &preferences = m_preferences[executor];
    const BOOL manual = preferences.dwMode == RIL_OPSELMODE_MANUAL;
    const auto both = [](DWORD types)
    { return (types & RIL_SYSTEMTYPE_3GPP) != 0 && (types & RIL_SYSTEMTYPE_CDMA) != 0; };

    if (m_needsSetUp[executor] || IsRegistered(m_registration[executor]) ||
        m_radio[executor] != CanStateRadioOn ||
        (!manual &&
         (!both(m_systemTypes[executor]) || both(preferences.dwSystemTypes) ||
          !ReadNumber(DeviceSettings, L"SuggestGlobalModeARD", FALSE))))
    {
        StopWaiting(executor);
        return;
    }

    if (m_waitingUntil[executor].time_since_epoch().count() == 0)
    {
        m_waitingUntil[executor] =
            std::chrono::steady_clock::now() +
            (manual ? WaitTime(OperatorSettings, L"ManualNetworkSelectionTimeout")
                    : WaitTime(DeviceSettings, L"SuggestGlobalModeTimeout"));
    }
}

void
CellManager::StopWaiting(DWORD executor)
{
    m_waitingUntil[executor] = {};
    m_messages.Withdraw(CellMessage::NetworkUnavailable, executor);
    m_messages.Withdraw(CellMessage::SuggestGlobalMode, executor);
}

void
CellManager::CheckWaiting()
{
    const auto now = std::chrono::steady_clock::now();

    for (DWORD executor = 0; executor < MaxExecutors; executor++)
    {
        if (m_waitingUntil[executor].time_since_epoch().count() == 0 ||
            m_waitingUntil[executor] > now)
        {
            continue;
        }

        m_waitingUntil[executor] = {};

        if (m_radio[executor] == CanStateRadioOn && !IsRegistered(m_registration[executor]))
        {
            ShowMessage(m_preferences[executor].dwMode == RIL_OPSELMODE_MANUAL
                            ? CellMessage::NetworkUnavailable
                            : CellMessage::SuggestGlobalMode,
                        executor);
        }
    }
}
