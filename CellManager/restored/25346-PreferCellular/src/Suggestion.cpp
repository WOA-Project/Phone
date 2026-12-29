/*++

Module Name:

    Suggestion.cpp

Abstract:

    When to suggest cellular, and what the notification says. From DusmConnection::EvaluateConnection of dusmsvc.dll and
    dusmtask.exe, 25163.

Environment:

    User mode, ARM64

--*/

#include "Suggestion.h"

const WCHAR SuggestSwitch[] = L"/suggest";

namespace
{
const WCHAR SubscriptionsKey[] = L"SOFTWARE\\Microsoft\\WcmSvc\\SubscriptionManager\\";
const WCHAR EnableName[] = L"EnableSetPreferCellularToast";

bool IsEnabled(HKEY root, const std::wstring &key)
{
    DWORD value = 1;
    DWORD size = sizeof(value);
    return (RegGetValueW(root, key.c_str(), EnableName, RRF_RT_DWORD, nullptr, &value, &size) != ERROR_SUCCESS) ||
           (value != 0);
}

void Disable(HKEY root, const std::wstring &key)
{
    const DWORD value = 0;
    RegSetKeyValueW(root, key.c_str(), EnableName, REG_DWORD, &value, sizeof(value));
}
}

void LookAtConnections(ISuggestionSystem &system, HKEY root, bool alwaysCellular)
{
    for (const CellularConnection &connection : system.Connections())
    {
        const std::wstring key = SubscriptionsKey + connection.subscriber;
        if (connection.subscriber.empty() || !IsEnabled(root, key))
        {
            continue;
        }

        //
        // The original let go of the suggestion when nobody was signed in. This one waits for a user
        //
        if (alwaysCellular || system.Suggest(connection))
        {
            Disable(root, key);
        }
    }
}

bool IsMuchCellular(ULONGLONG bytes)
{
    //
    // Whole gigabytes, more than one
    //
    return (bytes & ~0x3FFFFFFFULL) > 0x40000000ULL;
}

std::wstring SuggestionXml(bool wlan)
{
    //
    // Texts 115 to 117 of dusmsvc.dll.mui. The original opened ms-settings:network-cellular, where Windows no longer has the
    // choice. It is in the Phone settings app now.
    //
    std::wstring xml = L"<toast launch=\"duowoa-phonesettings:network-cellular\" activationType=\"protocol\" >"
                       L"  <visual>    <binding template=\"ToastText02\">      <text id=\"1\">";
    xml += wlan ? L"Always use cellular data instead of WLAN?" : L"Always use cellular data instead of Wi-Fi?";
    xml += L"</text>      <text id=\"2\">It looks like you use cellular a lot. Select here to open Cellular settings, then "
           L"change the setting there.</text>    </binding>  </visual></toast>";
    return xml;
}
