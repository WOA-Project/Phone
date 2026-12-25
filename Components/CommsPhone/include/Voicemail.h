/*++

Module Name:

    Voicemail.h

Abstract:

    Visual voicemail through the PhoneOm.dll of this package.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
//
// Visual voicemail through the PhoneOm.dll of the package: the provider keeps state and password,
// an object it names keeps the messages. No Windows Runtime here, so that a test can use it alone
// without the app.
//
#include <Windows.h>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include <vector>

struct VoicemailMessage
{
    std::wstring id; // the bytes of the id as digits
    std::wstring number;
    ULONGLONG time = 0; // FILETIME
    unsigned seconds = 0;
    bool heard = false;
};

struct VoicemailState
{
    DWORD provisioning = 0; // 3, 4 the messages are here. 6, 7 a password is needed
    DWORD connection = 4;   // 1 fetching, 2 connected, 3 not connected, 4 none
    bool wizard = false;    // not set up yet, and the phone can do it
    HRESULT result = S_OK;  // of the last look at the messages
    std::vector<VoicemailMessage> messages;

    bool
    HasMessages() const
    {
        return provisioning == 3 || provisioning == 4;
    }

    bool
    NeedsPassword() const
    {
        return provisioning == 6 || provisioning == 7;
    }

    bool
    operator==(VoicemailState const &other) const;
};

//
// Not std::mutex: the one of new compilers does not work with the older VCLibs package.
//
struct VoicemailLock
{
    SRWLOCK &lock;

    VoicemailLock(SRWLOCK &of) : lock(of)
    {
        AcquireSRWLockExclusive(&lock);
    }

    ~VoicemailLock()
    {
        ReleaseSRWLockExclusive(&lock);
    }
};

struct IVoicemailAccessor;
struct IVoicemailList;

//
// All calls into PhoneOm.dll are made by one thread. changed runs on that thread.
//
class VoicemailStore
{
  public:
    VoicemailStore(HMODULE phoneOm,
                   std::function<void()> changed);
    ~VoicemailStore();
    void
    Refresh(std::vector<GUID> const &lines);
    VoicemailState
    StateOf(GUID const &line);
    void
    Sync(GUID const &line);
    void
    Delete(GUID const &line,
           std::wstring const &id);
    void
    SetHeard(GUID const &line,
             std::wstring const &id);
    void
    SavePassword(GUID const &line,
                 std::wstring const &password);
    void
    Fetch(GUID const &line,
          std::wstring const &id,
          std::function<void(HRESULT,
                             std::wstring)> ready); // the caller deletes the file

  private:
    struct Less
    {
        bool
        operator()(GUID const &a,
                   GUID const &b) const
        {
            return memcmp(&a, &b, sizeof(a)) < 0;
        }
    };

    struct Source
    {
        IVoicemailAccessor *accessor = nullptr;
        IVoicemailList *list = nullptr;
        IUnknown *sink = nullptr;
    };
    class Sink;

    HMODULE m_phoneOm;
    std::function<void()> m_changed;
    SRWLOCK m_lock = SRWLOCK_INIT;
    CONDITION_VARIABLE m_wake = CONDITION_VARIABLE_INIT;
    std::deque<std::function<void()>> m_work;
    std::map<GUID, VoicemailState, Less> m_states;
    std::map<GUID, Source, Less> m_sources; // only for the thread
    bool m_ended = false;
    std::thread m_thread;

    void
    Run();
    void
    Queue(std::function<void()> work);
    void
    Read(GUID const &line);
    HRESULT
    Open(GUID const &line,
         Source &source);
    void
    Close(Source &source);
    HRESULT
    ReadMessages(IVoicemailList *list,
                 std::vector<VoicemailMessage> &messages);
    IVoicemailList *
    ListOf(GUID const &line);
    template <typename... A>
    HRESULT
    Call(char const *name,
         A... arguments);
};
