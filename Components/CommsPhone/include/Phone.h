/*++

Module Name:

    Phone.h

Abstract:

    What the app needs of a phone. WindowsPhone.cpp gets it from Windows.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Pch.h"

//
// What the app needs from the phone.
//
namespace CallsApp
{
struct GuidLess
{
    bool
    operator()(GUID const &a,
               GUID const &b) const
    {
        return memcmp(&a, &b, sizeof(GUID)) < 0;
    }
};

inline Platform::Guid
ToGuid(GUID const &id)
{
    return Platform::Guid(id);
}

inline bool
IsEmpty(GUID const &id)
{
    return IsEqualGUID(id, GUID_NULL);
}

struct Line
{
    GUID id{};
    std::wstring name;    // what the user called the SIM
    std::wstring network; // branding text: the operator, or the state of the network
    int slot = -1;
    bool cellular = false;
    bool canDial = false;
    bool video = false;
    bool rtt = false; // real time text
    bool rttAutomatic = false;
    bool muteKeys = false;
    Windows::UI::Color color{};
    std::wstring voicemailNumber;
    int voicemailCount = 0; // -1: there is some, but nobody knows how much
    std::wstring recordingApp;
};

enum class CallKind
{
    Answered = 1,
    Outgoing = 2,
    Missed = 3,
    Suppressed = 4
};

struct Call
{
    std::wstring id;
    std::wstring number;
    std::wstring name; // as the call history or the contacts know it
    std::wstring contactId;
    std::wstring numberKind; // "Mobile", in the language of the user
    std::wstring location;
    GUID line{};
    CallKind kind = CallKind::Answered;
    long long start = 0;    // FILETIME
    long long duration = 0; // 100 ns
    long long ringing = 0;
    bool video = false;
    bool rtt = false;
    bool withheld = false;
    bool emergency = false;
    bool voicemail = false;
    bool seen = true;
    bool application = false;
    std::wstring app; // name of the app the call was made with, empty for the phone
    std::vector<std::wstring> sent, received; // real time text
};

struct Number
{
    std::wstring number;
    std::wstring kind;
};

struct Person
{
    std::wstring id;
    std::wstring name;
    std::vector<Number> numbers;
    Windows::ApplicationModel::Contacts::Contact ^contact;
};

struct Voicemail
{
    std::wstring id;
    std::wstring number;
    std::wstring name;
    std::wstring contactId;
    std::wstring numberKind;
    long long time = 0;
    long long duration = 0;
    bool heard = false;
};

struct SpeedDial
{
    std::wstring name;
    std::wstring number;
    std::wstring kind;
    std::wstring contactId;
    bool video = false;
};

struct IPhone
{
    virtual ~IPhone()
    {
    }

    //
    // Reads everything once. changed runs on the thread of the window whenever something is
    // different.
    //
    virtual concurrency::task<void>
    Start(std::function<void()> changed) = 0;

    virtual std::vector<Line>
    Lines() = 0;
    virtual bool
    HasStableLineSnapshot() const = 0;
    virtual std::vector<Call>
    Calls() = 0; // the newest first
    virtual std::vector<Person>
    People() = 0;
    virtual Windows::ApplicationModel::Contacts::ContactStore ^
    PickerContactStore() = 0;
    virtual std::vector<Voicemail>
    Voicemails(GUID const &line) = 0;
    virtual bool
    HasVisualVoicemail(GUID const &line) = 0; // the messages, or a way to get them
    virtual int
    VoicemailConnection(GUID const &line) = 0; // 1 fetching, 2 connected, 3 not connected, 4 none

    virtual bool
    Dial(GUID const &line,
         std::wstring const &number,
         std::wstring const &name,
         bool video,
         bool rtt) = 0;
    virtual void
    DeleteCalls(std::vector<std::wstring> ids) = 0;
    virtual void
    DeleteAllCalls(GUID const &line) = 0;
    virtual void
    MarkSeen(std::vector<std::wstring> const &ids) = 0;

    virtual bool
    CanBlock() = 0;
    // Called on the window thread only if Windows returned a definite answer.
    virtual void
    ReadBlocked(std::wstring const &number,
                std::function<void(bool)> answer) = 0;
    virtual void
    SetBlocked(std::wstring const &number,
               bool blocked) = 0; // Windows asks the user
    virtual void
    ShowBlockedCalls() = 0;

    virtual void
    DeleteVoicemail(GUID const &line,
                    std::wstring const &id) = 0;
    virtual void
    SetHeard(GUID const &line,
             std::wstring const &id) = 0;
    virtual bool
    SaveVoicemailPassword(GUID const &line,
                          std::wstring const &password) = 0;
    virtual bool
    NeedsVoicemailPassword(GUID const &line) = 0;
    virtual bool
    NeedsVoicemailWizard(GUID const &line) = 0;
    virtual bool
    VoicemailNeedsDataSim(GUID const &line) = 0; // data uses the other SIM
    virtual void
    SyncVoicemail(GUID const &line) = 0;
    //
    // The file is empty if there is no audio. Whoever asked deletes it.
    //
    virtual void
    FetchVoicemail(GUID const &line,
                   std::wstring const &id,
                   std::function<void(std::wstring file)> ready) = 0;
};

std::unique_ptr<IPhone>
CreatePhone();
} // namespace CallsApp
