/*++

Module Name:

    CellManager.h

Abstract:

    The class that publishes the state of the SIM and the network.

Environment:

    User mode service

--*/

#pragma once

#include <Windows.h>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "rilapitypes.h"
#include "rilapi.h"
#include "CellMessages.h"
#include "CellStates.h"

//
// The part of the CellManager of WwanSvc that tells the rest of the system about the SIM and the
// network.
//
// Up to build 18911 WwanSvc published these states itself. Newer builds still have the names of the
// states, and CellularAPI, PhoneProviders and the settings pages still wait for them, but nothing
// publishes them anymore: phone lines stay without registration, signal and network name. This does
// it again, with the same contents as WwanSvc of 18362.
//
// Not here, compared to the original: the roaming and network name tables of the operators, 1x next
// to LTE (SVLTE), the choice of the SIM card for data, and the voicemail number. WwanSvc still
// reads the power state of the modem, the data switch and the list of modems, so these are left
// alone. It publishes the network time itself. The questions of the original about networks and SIM
// cards are in CellManagerMessages.cpp.
//
class CellManager
{
  public:
    ~CellManager();

    //
    // Waits for the modem, sets it up and publishes everything once. FALSE when told to stop before
    // that.
    //
    BOOL
    Initialize(HANDLE StopEvent,
               BOOL WithLines);
    void
    DeInitialize();

    //
    // TRUE when the modem had to be set up, WwanSvc does not notice that by itself.
    //
    BOOL
    WasConfigured() const
    {
        return m_configured;
    }

    //
    // Requests of other programs, on any thread. Searching and selecting a network only begins
    // here, the states tell the rest.
    //
    HRESULT
    SetModemPower(DWORD state);
    HRESULT
    SetRadio(DWORD executor,
             BOOL on);
    HRESULT
    ScanOperators(DWORD executor,
                  DWORD systemTypes);
    HRESULT
    SavePreferences(const RILSYSTEMSELECTIONPREFS_V2 &preferences,
                    DWORD flags);
    HRESULT
    AvoidNetwork(DWORD executor,
                 DWORD request);
    HRESULT
    SetCardName(const BYTE *iccId,
                DWORD size,
                const WCHAR *name);
    HRESULT
    SaveMediaPreferences(DWORD executor,
                         const BYTE *preferences,
                         DWORD size,
                         DWORD setter);

  private:
    static const DWORD MaxExecutors = 2;

    typedef std::function<void(DWORD code, const std::vector<BYTE> &data)> Answer;

    struct Card
    {
        BOOL active = FALSE;
        BOOL isVirtual = FALSE;
        BYTE iccId[10] = {};
        std::vector<RILUICCAPPINFO> apps;
        std::wstring operatorName;
        std::wstring name;
    };

    struct Reply
    {
        BOOL done = FALSE;
        DWORD code = 0;
        std::vector<BYTE> data;
        Answer then; // of Send
        std::chrono::steady_clock::time_point end;
    };

    struct Notification
    {
        DWORD code;
        std::vector<BYTE> data;
    };

    static void CALLBACK
    OnResult(HRIL ril,
             DWORD code,
             LPVOID context,
             const void *data,
             DWORD size,
             LPVOID parameter);
    static void CALLBACK
    OnNotify(HRIL ril,
             DWORD code,
             const void *data,
             DWORD size,
             LPVOID parameter);

    template <typename Call>
    BOOL
    Request(const char *name,
            std::vector<BYTE> *data,
            Call call,
            std::chrono::seconds timeout = std::chrono::seconds(10));

    HRESULT
    Run(std::function<HRESULT()> job);
    BOOL
    Send(const char *name,
         std::function<HRESULT(LPVOID)> call,
         std::chrono::seconds timeout,
         Answer then);
    void
    DropLateReplies();
    HRESULT
    BeginChange(DWORD executor,
                DWORD state,
                BOOL radioMustBeOn);
    void
    EndChange(DWORD executor);
    BOOL
    IsKeptOff(DWORD executor);
    HRESULT
    ChangeRadio(DWORD executor,
                BOOL on);

    BOOL
    Connect();
    void
    Disconnect();
    void
    Work();
    void
    Handle(const Notification &notification);

    BOOL
    Refresh(BOOL turnOnRadio);
    BOOL
    ReadCards();
    const RILUICCAPPINFO *
    FindApp(HUICCAPP app,
            DWORD *slot) const;
    BOOL
    Configure(DWORD executor,
              RILEXECUTORCONFIG *config);
    void
    SetUp(DWORD executor);
    BOOL
    HasNetwork(DWORD executor);
    BOOL
    MustStop();

    void
    ReadSystemTypes();
    void
    ReadRegistration(DWORD executor);
    void
    ReadSignal(DWORD executor);
    void
    ReadPreferences(DWORD executor);
    void
    ReadRadio(DWORD executor,
              BOOL turnOn);
    void
    ReadSubscriber(DWORD executor);

    void
    ReadImsStatus(DWORD executor);
    void
    ReadMediaPreferences(DWORD executor);
    void
    ApplyMediaPreferences(DWORD executor);

    void
    ReadCardNames();
    std::wstring
    ReadChosenName(const BYTE *iccId);
    BOOL
    ReadOperatorName(const RILUICCAPPINFO &app,
                     std::wstring *name);
    std::wstring
    ReadOwnNumber(HUICCAPP app);
    void
    PublishCardNames();
    void
    PublishLines(DWORD executor);
    void
    PublishRegistration(const std::vector<BYTE> &data);
    void
    PublishSignal(const std::vector<BYTE> &data);
    void
    PublishPreferences(DWORD executor,
                       const std::vector<BYTE> &data);

    void
    PublishOperators(DWORD executor,
                     DWORD code,
                     const std::vector<BYTE> &data);
    void
    PublishImsStatus(const std::vector<BYTE> &data);

    //
    // CellManagerMessages.cpp: when the user has to know or decide something
    //
    void
    ShowMessage(CellMessage message,
                DWORD executor,
                CellMessages::Answer answer = nullptr);
    void
    CheckRoaming(DWORD executor,
                 const RILREGSTATUSINFO &registration);
    void
    CheckNewCard(DWORD executor);
    void
    CheckNetworkMode(const RILSYSTEMSELECTIONPREFS_V2 &preferences);
    void
    CheckWifiCalling(DWORD executor,
                     DWORD systemType);
    void
    ShowActivation(const std::vector<BYTE> &data);
    void
    WaitForNetwork(DWORD executor);
    void
    StopWaiting(DWORD executor);
    void
    CheckWaiting();

    void
    Publish(DWORD executor,
            const ULONG64 (&names)[MaxExecutors],
            const void *data,
            ULONG size);

    HANDLE m_stop = NULL;
    BOOL m_publishLines = TRUE;
    BOOL m_configured = FALSE;

    HRIL m_ril = NULL;
    std::thread m_thread;

    std::mutex m_lock;
    std::condition_variable m_changed;
    std::map<ULONG_PTR, Reply> m_replies;
    std::deque<Notification> m_notifications;
    std::deque<std::function<void()>> m_jobs;
    ULONG_PTR m_lastRequest = 0;
    BOOL m_exit = FALSE;

    std::vector<Card> m_cards;
    BOOL m_present[MaxExecutors] = {};
    RILEXECUTORCONFIG m_config[MaxExecutors] = {};
    BOOL m_needsSetUp[MaxExecutors] = {};
    HUICCAPP m_refused[MaxExecutors] = {};
    DWORD m_systemTypes[MaxExecutors] = {};
    DWORD m_radioType = 0;
    DWORD m_radio[MaxExecutors] = {}; // CanStateRadioOn or CanStateRadioOff
    BOOL m_changing[MaxExecutors] = {};
    BOOL m_preferencesByUser[MaxExecutors] = {};
    DWORD m_registration[MaxExecutors] = {};
    CellStates::MediaPreferencesData m_media[MaxExecutors] = {};
    std::vector<BYTE> m_appliedMedia[MaxExecutors];
    std::map<ULONG64, std::vector<BYTE>> m_published;

    CellMessages m_messages;
    std::chrono::steady_clock::time_point m_waitingUntil[MaxExecutors] = {}; // zero: it is not
    RILSYSTEMSELECTIONPREFS_V2 m_preferences[MaxExecutors] = {};
    DWORD m_modeTypes = 0;
    DWORD m_imsSystemType[MaxExecutors] = {};
    int m_activation = 0;
};
