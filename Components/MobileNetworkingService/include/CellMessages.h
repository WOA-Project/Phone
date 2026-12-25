/*++

Module Name:

    CellMessages.h

Abstract:

    Messages and questions about the network, such as "Allow data roaming?"

    WwanSvc of 18362 showed them with CellManagerUI.dll. Its toasts can not bring back an answer, so
    they go to CellularLineAdapter.dll instead, and from there to InCallHost.exe. The numbers and
    the texts are still those of CellManagerUI.dll, which is only read for its texts.

Environment:

    User mode, ARM64

--*/

#pragma once

#include <Windows.h>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct ChannelRequest;
struct ChannelReply;

enum class CellMessage
{
    GlobalMode = 1,
    GsmMode = 2,
    CdmaMode = 3,
    NetworkUnavailable = 4,
    ActivationWithoutRadio = 6,
    Activating = 8,
    ActivationFailed = 10,
    Activated = 12,
    DataIsOff = 13,
    SuggestGlobalMode = 15,
    AllowRoaming = 17,
    WifiEmergency = 19
};

class CellMessages
{
  public:
    //
    // Called on another thread, once. The button is an index, or -1 when there was no answer.
    //
    typedef std::function<void(int button)> Answer;
    typedef HRESULT (*Channel)(ChannelRequest &request, ChannelReply &reply);

    CellMessages();
    ~CellMessages();

    //
    // Takes the place of the same message for the same SIM card. With more than one SIM card in the
    // phone, number and name say which one is meant.
    //
    void
    Show(CellMessage message,
         DWORD executor,
         const std::wstring &number,
         const std::wstring &name,
         Answer answer);
    void
    Withdraw(CellMessage message,
             DWORD executor);
    void
    Stop();

    Channel m_channel; // CallChannel, or that of a test

  private:
    struct Entry
    {
        CellMessage message;
        DWORD executor;
        std::wstring content; // title, text and buttons
        std::vector<std::wstring> buttons;
        BOOL opensSettings;
        BOOL withdrawn;
        Answer answer;
        std::wstring id; // empty until it is shown
        std::chrono::steady_clock::time_point end;
    };

    void
    Work();
    BOOL
    Advance(Entry &entry);

    std::mutex m_lock;
    std::condition_variable m_changed;
    std::vector<Entry> m_entries;
    std::thread m_thread;
    BOOL m_exit = FALSE;
};
