/*++

Module Name:

    CallProgress.h

Abstract:

    What the phone service until 23595 let the user hear and see of a call: the tones of the
    network, the sound at the end of a call, and why a call failed. The class CallProgress was
    gone in 25346.

    Since then the service still finds the errors and tells its listeners, but none of them
    shows anything. Tones of a line have no place in the service any more, so they stop here.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include "DialCodes.h"
#include "Tones.h"
#include <functional>

//
// What PhoneOm.dll tells a listener
//
struct PhoneNotifyData
{
    DWORD Event;
    GUID Line;
    DWORD Value;
};
static_assert(sizeof(PhoneNotifyData) == 24, "PhoneNotifyData");

using PhoneListenerCallback = int(CALLBACK *)(void *listener, ULONG_PTR context, const PhoneNotifyData *data);

// PhoneEvents.cpp
HRESULT AddPhoneListener(PhoneListenerCallback callback, const int *events, UINT count, ULONG_PTR context,
                         void **listener);
HRESULT RemovePhoneListener(void *listener);
HRESULT TurnOffAirplaneMode();
HRESULT DialPhoneNumber(const GUID& line, PCWSTR number, PCWSTR name);

// SimPinPrompt.cpp. Tests put their own in its place
extern HRESULT (*g_requestSimPinPrompt)();

//
// Listens until the event is set. Returns false if the listener could not be removed and may
// still be called.
//
bool ListenForPhoneEvents(HANDLE stop, PhoneListenerCallback callback, const int *events, UINT count,
                          ULONG_PTR context);

//
// One for the lines of a factory, as the service had one for all lines
//
class CallProgress : public Object<IUnknown>
{
    struct Line
    {
        GUID Id;
        bool ServiceOn;
        DWORD Country;
        std::wstring SimId;
    };

    struct Call
    {
        DWORD Id;
        GUID Line;
        DWORD State;
        DWORD Reason;       // why it ended
        bool EndedHere;     // the user ended it
        ULONGLONG ClearAt;
    };

    CRITICAL_SECTION m_lock;
    const HANDLE m_stop;
    TonePlayer *const m_events;  // PhoneTonesPlayer for the sounds of calls
    TonePlayer *const m_tones;   // and the one for the tones of the network
    DigitSequence m_digits;
    PTP_TIMER const m_clearTimer;
    std::vector<Line> m_lines;
    std::vector<Call> m_calls;
    std::vector<Notice *> m_notices;
    bool m_endTone = false;
    bool m_prompt = false;       // only one question at a time
    Notice *m_emergencyMode = nullptr;
    bool m_stopped = false;

    ~CallProgress();

    Line& FindLine(const GUID& id);
    Call *FindCall(DWORD id);
    std::wstring CountryToneFor(const GUID& line, CountryTone tone);
    std::wstring EndToneFor(const Call& call);
    void CheckEndTone();
    void ProcessError(const GUID& line, DWORD error);
    HRESULT Ask(const NoticeText& text, NoticeAnswer& answer, Notice **place = nullptr);
    void ShowMessage(DWORD message);
    void AskAirplaneMode();
    void ShowRoaming();
    void Listen();

    bool StartPrompt();
    void EndPrompt();
    void AskCharges(const std::function<void(bool)>& agreed);
    void AskVoicemail(const std::function<HRESULT(PCWSTR)>& save, const std::function<void(PCWSTR, PCWSTR)>& dial);
    void AskEmergency(const std::function<void()>& exit, const std::function<void()>& dial);

    static int CALLBACK OnPhoneEvent(void *listener, ULONG_PTR context, const PhoneNotifyData *data);
    static DWORD WINAPI ListenThread(void *context);
    static void CALLBACK ClearTimer(PTP_CALLBACK_INSTANCE instance, void *context, PTP_TIMER timer);

public:
    CallProgress();
    HRESULT Start(); // listens for errors, which are those of all lines
    void Shutdown();

    //
    // From the lines. None of these waits.
    //
    void OnLineState(const GUID& line, bool serviceOn);
    void OnLineCountry(const GUID& line, OldCellularLine *cellular, DWORD country);
    void OnLineGone(const GUID& line);
    void OnCallsChanged(const GUID& line, const OldCallUpdate *updates, UINT count);
    void OnEnd(DWORD callId);
    void OnServiceCodeResult(); // the caller has checked that it is to be shown

    //
    // For the commands the service does not have any more, see CallQuestions.cpp. The answers
    // come later, and none if the user does not want it.
    //
    void OnRequestFailed(const GUID& line, DWORD error);
    void AskVideoCharges(std::function<void(bool dontAskAgain)> agreed);
    void AskVoicemailNumber(std::function<HRESULT(PCWSTR number)> save,
                            std::function<void(PCWSTR number, PCWSTR name)> dial);
    void AskEmergencyMode(std::function<void()> exit, std::function<void()> dial);
    void OnEmergencyModeEnd();
    HRESULT OnToneNotification(const GUID& line, int type, PCWSTR digits, DWORD on, DWORD off);
};
