/*++

Module Name:

    DialCodes.h

Abstract:

    Service codes such as *#06# and **21*number#, commands during a call, and pauses in a
    number. The phone service until 25227 took them out of what was dialled. Since 25300 it
    gives them to the line like any number, so the line does it.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include "LineShim.h"
#include <notificationactivationcallback.h>
#include <memory>
#include <string>
#include <vector>

enum DialActionFlags : DWORD
{
    ActionImmediate = 1, // run without waiting for the call button
    ActionNotImmediate = 2,
    ActionHasRest = 4 // there is something behind the last #
};

enum ServiceOperation : DWORD
{
    ServiceActivate = 1,
    ServiceDeactivate = 2,
    ServiceInterrogate = 3,
    ServiceRegister = 4,
    ServiceErase = 5
};

//
// Codes as the phone service and the line name them: the digits as a hexadecimal number, and
// what kind of code it is.
//
const DWORD CodeDialString = 0x1000A;
const DWORD CodeSilent = 0x20000;
const DWORD CodeInCall = 0x40000;
const DWORD CodeService = 0x80000;
const DWORD CodeNetworkText = 0x100000; // USSD
const DWORD CodeSimPhoneBook = 0x8001B;
const DWORD CodeCallerId = 0x80031;
const DWORD CodeImei = 0x800F6;
const DWORD CodeUssd = 0x10001C;
const DWORD CodeOther = 0x10001D;
const DWORD CodePartner = 0x80F83;
const DWORD CodePersoUnlock = 0x80F86;
const DWORD CodeNotRoaming = 0x80F87;

//
// What the parser has to know about the line.
//
struct DialContext
{
    bool Cdma = false;
    bool Roaming = false;
    bool PinCodes = false;      // whether PIN and PUK may be changed
    std::wstring SimId;         // for settings of the SIM, can be empty
};

//
// DialParse_GSM and DialParse_CDMA. The parameters of an action are in the parser.
//
class DialParser
{
    static const size_t TextSize = 194;

    const DialContext& m_context;
    WCHAR m_text[TextSize];
    WCHAR m_pause[TextSize];
    WCHAR *m_next;
    LPCWSTR m_parameters[4];
    DWORD m_count;
    DWORD m_operation;
    DWORD m_code;
    bool m_hasRest;
    bool m_complete;
    bool m_inCall;

    void Reset();
    bool ParseSpecificCode(DialAction& action);
    bool SplitPause();
    void ParseDialString();
    void ParseNormalCase();
    HRESULT ParseCode(std::wstring& digits);
    HRESULT ParseParameters();
    bool ParseCdmaCode();
    void BuildAction(DialAction& action) const;
    HRESULT ParseGsm(DialAction& action);
    HRESULT ParseCdma(DialAction& action);

public:
    explicit DialParser(const DialContext& context) : m_context(context)
    {
    }

    HRESULT Parse(PCWSTR text, DialAction& action);
};

// PhoneSettings.cpp
DWORD ReadPhoneNumber(PCWSTR key, PCWSTR name, DWORD fallback);
bool HasPhoneNumber(PCWSTR key, PCWSTR name, DWORD& value);
std::wstring ReadPhoneText(PCWSTR key, PCWSTR name);
std::vector<std::wstring> ReadPhoneTexts(PCWSTR key, PCWSTR name);
std::wstring PhoneText(UINT id, std::initializer_list<PCWSTR> inserts = {});
extern const WCHAR SettingsKey[];
extern const WCHAR SimSettingsKey[]; // the id of the SIM follows

// ServiceCodeText.cpp
struct ServiceCodeResult
{
    HRESULT Error;
    DWORD Code;
    bool Answer; // the network waits for one
    std::wstring Text;
};

HRESULT ReadServiceCodeResult(IUnknown *object, ServiceCodeResult& result);
std::wstring ServiceCodeErrorText(HRESULT error);

//
// The notices of the phone service: a toast of the kind "systemDialog", which stays until it is
// answered. The answer comes from the session of the user, see Notice.cpp.
//
struct NoticeText
{
    std::wstring Title;
    std::wstring Text;
    std::wstring Buttons[2]; // the second can be empty
    PCWSTR Sound = nullptr;  // null: the usual one of notices
    PCWSTR Link = nullptr;   // a page of the settings, opened by the first button
    bool Input = false;
    std::wstring CheckBox;   // its text, can be empty
};

struct NoticeAnswer
{
    int Button = -1;
    std::wstring Input;
    bool Checked = false;
};

class Notice : public Object<IUnknown>
{
    const NoticeText m_text;
    const HANDLE m_dismissed;

    ~Notice();
    HRESULT WaitForAnswer(HANDLE pipe, const std::wstring& id, NoticeAnswer& answer);

public:
    explicit Notice(const NoticeText& text);
    HRESULT ShowAndWait(NoticeAnswer& answer);
    void Dismiss(); // ShowAndWait returns E_ABORT
};

std::wstring NoticeXml(const NoticeText& text, const std::wstring& id);
bool ReadNoticeAnswer(const NoticeText& text, const std::wstring& id, const std::wstring& message,
                      NoticeAnswer& answer);
HRESULT SendNoticeAnswer(PCWSTR arguments, PCWSTR input, bool checked = false);
extern const CLSID CLSID_NoticeActivator;
HRESULT CreateNoticeActivator(REFIID iid, void **object);
bool IsNoticeId(const std::wstring& id);

//
// The answer to a notice that is not from the phone service
//
HRESULT ForwardNoticeAnswer(const std::wstring& id, const std::wstring& arguments, const NOTIFICATION_USER_INPUT_DATA *data,
                            ULONG count);

// NoticeToast.cpp
struct NoticeToast
{
    virtual ~NoticeToast() = default; // takes it away
};
HRESULT ShowNoticeToast(const std::wstring& xml, std::unique_ptr<NoticeToast>& toast);

//
// How the line dials, for lines with a SIM. The answers of the line go through it as well.
//
class CallProgress;

class CodeDialer : public Object<IUnknown>
{
    struct Call
    {
        DWORD Id;
        DWORD State;
    };

    //
    // What the service asked for
    //
    struct Request
    {
        DWORD CallId;
        int Options;
        std::wstring Number;
        int CallerId;
        std::wstring Text;
        bool HasText;
        OPERATION Operation;
    };

    OldLine *const m_line;
    OldCellularLine *const m_cellular;
    SpecialNumberList *const m_numbers;
    CallProgress *const m_progress; // can be null
    CallHistory *const m_history;   // as well
    SystemEventTriggers *const m_triggers; // as well
    const GUID m_lineId;
    CRITICAL_SECTION m_lock;
    OldLineHost *m_host = nullptr;
    bool m_serviceOn = false;
    DWORD m_technology = 0;
    int m_registration = 0;
    bool m_ignoreUssdExclusions = true;
    WCHAR m_ussdExclusions[512] = {};
    std::wstring m_operator;
    std::vector<Call> m_calls;
    DWORD m_emergencyCall = 0;

    //
    // The rest of a number behind a pause, sent when the call is connected
    //
    std::vector<std::wstring> m_tones;
    DWORD m_tonesCall = 0;
    DWORD m_tonesStarted = 0;
    OPERATION m_tonesOperation = 0;

    Notice *m_result = nullptr; // of a code
    Notice *m_ussd = nullptr;
    bool m_ussdWaiting = false; // m_ussd only says that the answer is awaited
    bool m_ussdEnded = false;
    Notice *m_question = nullptr; // whether to dial an entry of the SIM
    DWORD m_questionCall = 0;

    ~CodeDialer();

    OldLineHost *GetHost();
    DWORD GetCallState(DWORD callId);
    bool HasCall();
    bool IsUssdExclusion(PCWSTR number);
    DialContext GetContext(PCWSTR number);
    std::wstring GetTitle();
    void EndCall(const Request& request);
    HRESULT EndCallLater(const Request& request);
    HRESULT DialNumber(const Request& request);
    HRESULT StartCall(const Request& request);
    HRESULT DialString(Request& request, PCWSTR number, PCWSTR pauses);
    HRESULT ExecuteInCallCode(const DialAction& action);
    void ExecuteServiceCode(const DialAction& action);
    void DialFromSim(const Request& request, PCWSTR place);
    HRESULT AskToDial(const Request& request, PCWSTR place, const std::wstring& name);
    void ShowResult(bool waiting, const std::wstring& text);
    void ShowUssd(bool waiting, bool answer, const std::wstring& text);
    bool AskUssd(Notice *notice);
    void Replace(Notice *& place, Notice *notice);
    void StartTonesTimer();
    void SendTones();
    static void CALLBACK TonesTimer(PTP_CALLBACK_INSTANCE instance, void *context, PTP_TIMER timer);

public:
    CodeDialer(OldLine *line, OldCellularLine *cellular, const LineContext& context);

    void SetHost(OldLineHost *host); // null when the line ends
    OldCellularLine *GetCellularLine() const
    {
        return m_cellular;
    }
    HRESULT Dial(const DWORD *callId, int options, LPCWSTR number, int callerId, LPCWSTR text, OPERATION op);
    bool End(DWORD callId, OPERATION op); // false: not one of ours

    //
    // What the line reports. The first one returns whether the operation was one of ours.
    //
    bool OnOperationComplete(OPERATION op);
    void OnCallsChanged(const OldCallUpdate *updates, UINT count);
    void OnLineStateChanged(bool serviceOn, DWORD technology);
    void OnRegistrationInfoChanged(LPCWSTR operatorName, int registration);
    void OnConfigurationChanged(const OldLineConfig& config);
    void OnServiceCodeExecutionComplete(IUnknown *object, int show);
};
