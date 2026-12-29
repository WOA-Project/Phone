/*++

Module Name:

    Suggestion.h

Abstract:

    The notification that suggests cellular instead of Wi-Fi to someone who uses cellular a lot. DusmSvc and dusmtask.exe of
    Windows had it until 25163.

    Every SIM is looked at once, whatever comes of it. The service notices the connection, a second run of the program as the
    signed-in user counts the usage and shows the notification.

--*/

#pragma once

#include <windows.h>
#include <string>
#include <vector>

//
// A connected cellular network
//
struct CellularConnection
{
    GUID interfaceId;
    std::wstring subscriber; // names the key of the SIM, as in the original
    std::wstring provider;   // of the SIM
};

//
// What the suggestion needs from Windows
//
class ISuggestionSystem
{
public:
    virtual std::vector<CellularConnection> Connections() = 0;

    //
    // Counts and shows as the signed-in user. False when that couldn't be done now
    //
    virtual bool Suggest(const CellularConnection &connection) = 0;
};

class SuggestionSystem : public ISuggestionSystem
{
public:
    explicit SuggestionSystem(HANDLE stop) : m_stop(stop)
    {
    }

    std::vector<CellularConnection> Connections() override;
    bool Suggest(const CellularConnection &connection) override;

private:
    HANDLE m_stop;
};

//
// root: where SubscriptionManager is, the machine's registry outside of tests
//
void LookAtConnections(ISuggestionSystem &system, HKEY root, bool alwaysCellular);

bool IsMuchCellular(ULONGLONG bytes);
std::wstring SuggestionXml(bool wlan);

//
// The run as the user: 0 when the usage was looked at
//
extern const WCHAR SuggestSwitch[];
int SuggestAsUser(PCWSTR interfaceId, PCWSTR provider);
