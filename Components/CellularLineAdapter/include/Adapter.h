/*++

Module Name:

    Adapter.h

Abstract:

    What the sources of the adapter share: base classes, the state of a line, and the functions
    of each file.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include "Interfaces.h"
#include "Layout.h"
#include "LineAdapterChannel.h"
#include <ks.h>
#include <ksmedia.h>
#include <initializer_list>
#include <inspectable.h>
#include <string>
#include <vector>

extern HMODULE g_module;

void
Log(const char *format,
    ...);

template <class T>
void
SafeRelease(T *&p)
{
    if (p)
    {
        T *t = p;
        p = nullptr;
        t->Release();
    }
}

//
// Reference count and the common part of IUnknown for objects with a single interface.
//
template <class Base> class Object : public Base
{
    LONG m_references = 1;

  public:
    virtual ~Object()
    {
    }

    STDMETHODIMP
    QueryInterface(REFIID iid,
                   void **object) override
    {
        if (!object)
        {
            return E_POINTER;
        }
        if (iid == __uuidof(IUnknown))
        {
            *object = this;
            AddRef();
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }

    STDMETHODIMP_(ULONG) AddRef() override
    {
        return InterlockedIncrement(&m_references);
    }

    STDMETHODIMP_(ULONG) Release() override
    {
        LONG count = InterlockedDecrement(&m_references);
        if (!count)
        {
            delete this;
        }
        return count;
    }
};

class Lock
{
    CRITICAL_SECTION &m_section;

  public:
    explicit Lock(CRITICAL_SECTION &section) : m_section(section)
    {
        EnterCriticalSection(&m_section);
    }

    ~Lock()
    {
        LeaveCriticalSection(&m_section);
    }

    Lock(const Lock &) = delete;
    Lock &
    operator=(const Lock &) = delete;
};

//
// Convert.cpp
//
void
ConvertCallUpdate(const OldCallUpdate &from,
                  MidCallUpdate &to);
void
ConvertCallUpdate(const OldCallUpdate &from,
                  NewCallUpdate &to);
void
ConvertLineConfig(const OldLineConfig &from,
                  MidLineConfig &to);
void
ConvertLineConfig(const OldLineConfig &from,
                  NewLineConfig &to);

//
// Loader.cpp: private copies of the 19564 modules.
//
HRESULT
CreateOldFactory(LineFactory **factory);
FARPROC
PhoneUtilFunction(const char *name);

//
// A call as the provider last described it.
//
enum CallState
{
    CallUnknown,
    CallIncoming,
    CallDialing,
    CallActive,
    CallHeld,
    CallIdle,
    CallTransferring
};

//
// What the caller ID app says about a caller, see ChannelSetCallOrigin
//
struct CallOrigin
{
    DWORD Parts;
    std::wstring Category, Description, Location, Name, Picture;
};

struct CallRecord
{
    DWORD Id, Conference, State, Direction, EndReason;
    FILETIME Started;
    std::wstring Number, Name;
    ChannelCallDetails Details; // Upgrade: 0 or what goes on now
    GUID UpgradeId;
    ULONGLONG UpgradeStarted;
    bool AskedCallerId;
    std::wstring Contact; // the name the phone service found, only read for a caller ID app
    CallOrigin Origin;
};

//
// Shared by a line, the host object it gives to the old provider, and the channel.
//
const LONG NoCountry = 1000;

struct LineState
{
    LONG References = 1;
    volatile LONG ServiceOn = FALSE;
    GUID Id = {};
    //
    // What the provider reports and the service no longer takes; with the section held
    //
    CRITICAL_SECTION Section;
    DWORD Forwarding = 0, VoicemailKnown = 0, VoicemailCount = 0, VoicemailUrgent = 0;
    WCHAR ForwardingNumber[64] = {}, VoicemailNumber[64] = {};
    int Provisioning = 0, Connectivity = 4; // of visual voicemail
    volatile LONG Country = NoCountry;      // of the SIM, for the tones
    int Values[9] =
        {}; // of the last OnLineStateChanged; 2 is emergency callback mode, 8 the capabilities
    bool ValuesKnown = false;
    std::vector<CallRecord> Calls;
    OldLineHost *Host = nullptr; // while the line is initialized

    LineState()
    {
        InitializeCriticalSection(&Section);
    }

    ~LineState()
    {
        DeleteCriticalSection(&Section);
    }

    void
    AddRef()
    {
        InterlockedIncrement(&References);
    }

    void
    Release()
    {
        if (!InterlockedDecrement(&References))
        {
            delete this;
        }
    }

    void
    SetHost(OldLineHost *host);
    OldLineHost *
    GetHost(); // with a reference, or null
    void
    Keep(const OldLineConfig &config);
    void
    KeepVoicemail(int count,
                  int announce,
                  LPCWSTR text);
    void
    KeepProvisioning(int state);
    void
    KeepConnectivity(int state);
    void
    KeepValues(const int (&values)[9]);
    void
    KeepCalls(const OldCallUpdate *updates,
              UINT count);
    bool
    HasCalls();
    HRESULT
    ChangeCapabilities(DWORD capabilities,
                       bool add);
    HRESULT
    LookupCaller(DWORD callId);
    HRESULT
    SetOrigin(DWORD callId,
              LPCWSTR text,
              DWORD parts);
    void
    KeepSupplementary(DWORD code,
                      IUnknown *result); // forwarded, held by the other side, in a conference
    DWORD
    UpgradeStateOf(const CallRecord &call); // with the section held

    //
    // Why a call that this service dialled did not get through. One call has one dialog.
    //
    void
    KeepDial(DWORD callId,
             OPERATION op);
    void
    KeepDialResult(HRESULT result,
                   OPERATION op);

    DWORD m_dialled = 0, m_failed = 0; // calls
    OPERATION m_dialling = 0;
    ULONGLONG m_forwardedAt = 0; // a number that belongs to the next incoming call
    std::wstring m_forwarded;
};

//
// Channel.cpp: the calls that later services no longer offer
//
void
StartChannel();
void
StopChannel();
void
AddChannelLine(const GUID &id,
               IUnknown *line,
               LineState *state);
void
RemoveChannelLine(const GUID &id);
bool
CompleteChannelOperation(HRESULT result,
                         OPERATION operation);
void
ReportChange(DWORD event,
             const GUID &line,
             DWORD value = 0);
void
ReportServiceResult(HRESULT result,
                    const std::wstring &text,
                    bool answer);
void
ReportNetworkAlert(LPCWSTR text);
void
EndUpgrade(const GUID &id,
           bool end); // the app line took the call, or did not
void
StopOtherVoicemail(const GUID &line); // later, on another thread
void
FollowRecordings(bool changed); // the same. changed: the state of a recording, not of a call
void
ShowEmergencyMode();

//
// Numbers of the 19564 service, which PhoneOm.dll gives to the programs, and one of our own.
//
enum ChangeEvent
{
    ChangeCall = 2,
    ChangeLine = 8,
    ChangeVoicemailConnectivity = 10,
    ChangeError = 11,
    ChangeVoicemailNumberSet = 13,
    ChangeForwardingSet = 15,
    ChangeVideoSet = 23,
    ChangeServiceResult = 0x100
};

const DWORD changeFailed = 19; // value of the "set" changes; 0 is success
//
// Values of ChangeError: the network refused to say, or to change, where calls are forwarded.
//
const DWORD errorForwardingQuery = 28, errorForwardingSet = 29;

//
// DialPrompts.cpp
//
struct OldCellularLine;
struct OldLine;
bool
ParseSimShortcut(LPCWSTR number,
                 DWORD &place);
HRESULT
AskSimShortcut(OldCellularLine *cellular,
               const GUID &line,
               LPCWSTR number,
               DWORD place);
bool
AskVideoCall(OldLine *line,
             const GUID &id,
             LPCWSTR number); // false: nothing to ask
bool
AskAddVideo(IUnknown *line,
            const GUID &id,
            DWORD call);

//
// ServiceCodes.cpp
//
enum ServiceOperation
{
    ServiceActivate = 1,
    ServiceDeactivate,
    ServiceInterrogate,
    ServiceRegister,
    ServiceErase
};

struct ServiceCode
{
    DialAction Action; // points into the two texts
    WCHAR Original[256], Buffer[256];
};

bool
ParseServiceCode(LPCWSTR number,
                 ServiceCode &code);
bool
ParseInCallCode(LPCWSTR number,
                int &command,
                int &party);
bool
ShowsServiceResult(IUnknown *result,
                   int show);
std::wstring
ServiceErrorText(HRESULT error);
HRESULT
ServiceResultText(IUnknown *result,
                  std::wstring &text,
                  bool &answer);

//
// Tones.cpp
//
bool
LoadEventSound(LPCWSTR name,
               std::vector<short> &samples,
               bool &repeat);
std::wstring
ToneSoundName(int tone,
              DWORD country);
std::wstring
EndSoundName(DWORD reason,
             DWORD country);
bool
MakeTone(int tone,
         LPCWSTR digits,
         int on,
         int off,
         std::vector<short> &samples,
         bool &repeat);
void
PlayTone(int tone,
         LPCWSTR digits,
         int on,
         int off,
         DWORD country);
void
PlayEndSound(DWORD reason,
             DWORD country);
void
StopEndSound();
void
PlayTransferSound();

//
// Settings.cpp
//
DWORD
ReadPhoneSetting(LPCWSTR name,
                 DWORD fallback);
std::wstring
ReadPhoneText(LPCWSTR name);
HRESULT
WritePhoneSetting(LPCWSTR name,
                  DWORD value);
HRESULT
WritePhoneText(LPCWSTR name,
               LPCWSTR value);
bool
VideoFeature();
bool
DeviceVideoCalling();

enum NumberMap
{
    NumberAssisted,
    NumberIddToPlus,
    NumberPlusToPrefix
};

HRESULT
MapNumber(NumberMap kind,
          bool international,
          LPCWSTR text,
          LPWSTR result,
          UINT size);
HRESULT
GetBranding(LPCWSTR text,
            LPWSTR result,
            UINT size);

//
// Events.cpp: what the phone service tells background tasks
//
void
PublishVoicemail(const GUID &line,
                 DWORD count,
                 LPCWSTR text);
void
PublishAirplaneModeEnded();

//
// CallerId.cpp: the app that looks up callers
//
enum DismissedReason
{
    DismissedUnknown,
    DismissedRejected,
    DismissedTextReply,
    DismissedConnectionLost
};

bool
WantsCallerId(const CallRecord &call);
DWORD
DismissReason(DWORD endReason);
void
AskCallerIdApp(const CallRecord &call);
void
ReportDismissed(const GUID &line,
                const CallRecord &call,
                DWORD reason);
bool
ReadCallOrigin(LPCWSTR text,
               DWORD parts,
               CallOrigin &origin);
std::wstring
WriteCallOrigin(const CallOrigin &origin);

//
// Dialogs.cpp: texts, messages and the answers to them
//
enum PhoneTextId
{
    TextPhoneService = 10000,
    TextSimShortcutName = 10062,
    TextSimShortcut = 10063,
    TextPhone = 10065,
    TextCall = 10067,
    TextCancel = 10092,
    TextNoVoicemail = 10070,
    TextEmergencyTitle = 10094,
    TextEmergency = 10095,
    TextEmergencyCancel = 10096,
    TextUpgradeTitle = 10128,
    TextCallerIdSet = 10140,
    TextCallerIdCancel = 10141,
    TextCallerIdTitle = 10142,
    TextCallerIdQuestion = 10143,
    TextUpgrade = 10129,
    TextUpgradeContinue = 10130,
    TextUpgradeCancel = 10131,
    TextVideoFailed = 10132,
    TextWifiTitle = 50039,
    TextWifi = 50040,
    TextWlanTitle = 50044,
    TextWlan = 50045,
    TextRecording = 50100,
    TextRecordingConference = 50101,
    TextUnknown = 50102
};

std::wstring
PhoneText(UINT id,
          std::initializer_list<const WCHAR *> inserts = {});

struct PhoneDialog
{
    std::wstring Title, Text;
    std::vector<std::wstring> Buttons; // the first is the one that does something
    std::wstring Checkbox;
    bool Emergency = false;
    void (*Chosen)(const GUID &line) = nullptr; // of the first button
    void (*Checked)(const GUID &line) = nullptr; // before it, with the checkbox set
    std::wstring Link;                          // the address the first opens. tel: is dialled
    bool Video = false;                         // with a video call
    GUID Line = {};
};

std::wstring
DialogXml(const PhoneDialog &dialog,
          LPCWSTR id);

//
// Returns the id of the dialog, which the answer has.
//
std::wstring
ShowPhoneDialog(const PhoneDialog &dialog);

//
// Questions of MobileNetworkingService
//
HRESULT
Ask(const struct ChannelRequest &request,
    struct ChannelReply &reply);

//
// Closes the dialogs with this action, or the one with this id.
//
void
WithdrawDialogs(void (*chosen)(const GUID &line));
void
WithdrawDialog(LPCWSTR id);

//
// The next message that no program asked for yet, and whether one still waits for its answer.
// S_FALSE: no. The text of the checkbox, if there is one, is the last part of the content; without
// the parameter it is left out.
//
HRESULT
NextDialog(std::wstring &id,
           std::wstring &content,
           bool *checkbox = nullptr);
HRESULT
DialogState(LPCWSTR id);
std::wstring
AskUpgrade();
void
ShowPhoneMessage(LPCWSTR text,
                 LPCWSTR title = nullptr);
HRESULT
StoreNotification(LPCWSTR text,
                  std::wstring *link = nullptr);
HRESULT
TakeNotification(LPCWSTR id,
                 std::wstring &arguments,
                 std::wstring &inputs,
                 DWORD &count);

//
// Whether the user wants notifications like on a desktop, and whether InCallHost runs
//
bool
DesktopNotifications();
bool
CallWindowRuns();

//
// CallNotification.cpp: the call window shows an incoming call, instead of Windows
//
bool
CallWindowShows(DWORD call);
void
LeaveCallsToCallWindow();

//
// CallErrors.cpp: why a call did not get through. The numbers are those of the original.
//
enum CallError
{
    CallErrorNone = 0,
    CallErrorFailed = 13,
    CallErrorUnreachable = 14,
    CallErrorSimLocked = 15,
    CallErrorNoNetwork = 16,
    CallErrorEmergencyOnly = 17,
    CallErrorServiceOff = 18,
    CallErrorRejected = 19,
    CallErrorTooManyCalls = 20,
    CallErrorTransfer = 21,
    CallErrorFixedDialing = 23,
    CallErrorSimBlocked = 27,
    CallErrorRoaming = 30,
    CallErrorVideoOff = 38,
    CallErrorWifiOff = 43,
    CallErrorPriorityCall = 44
};

CallError
ErrorOfEndReason(DWORD reason,
                 bool serviceOn);
CallError
ErrorOfDialResult(HRESULT result,
                  bool serviceOn);
bool
CallErrorDialog(CallError error,
                const GUID &line,
                PhoneDialog &dialog);
void
ShowCallError(CallError error,
              const GUID &line);
extern const GUID CLSID_NotificationActivator;
IUnknown *
CreateNotificationActivator();

//
// Presence.cpp: which contacts can take video calls (IR.94), and telling the network that this
// device can
//
extern HRESULT (*g_activatePresence)(LPCWSTR name,
                                     IInspectable **object);
HRESULT
GetVideoCapabilities(LPCWSTR uri,
                     DWORD &capabilities); // 1 with video, 0 without. Waits
VideoCapabilityPublisher *
CreateVideoPublisher();

//
// Recording.cpp
//
struct RecordingInfo
{
    std::wstring Folder;
    int Direction = 0;
    FILETIME Started = {};
    std::vector<std::wstring> Numbers, Names;
};

struct RecorderDevice
{
    virtual ~RecorderDevice()
    {
    }

    virtual bool
    Supports(UINT executor) = 0;
    virtual HRESULT
    FindFolder(std::wstring &path) = 0;
    //
    // On the worker of the recorder only
    //
    virtual HRESULT
    Start(UINT executor,
          const RecordingInfo &info) = 0;
    virtual HRESULT
    Pause(UINT executor,
          bool pause) = 0;
    virtual HRESULT
    Finish(UINT executor,
           const RecordingInfo &info) = 0;
    virtual void
    Drop(UINT executor) = 0; // gives up what still runs
};

RecorderDevice *
CreateSystemRecorder();
HRESULT
RecordingFileName(LPCWSTR folder,
                  const RecordingInfo &info,
                  std::wstring &name);
HRESULT
WriteRecordingProperties(LPCWSTR path,
                         const RecordingInfo &info);

class CallRecorder
{
    enum Step
    {
        StepStart,
        StepPause,
        StepResume,
        StepFinish,
        StepDrop
    };

    struct Executor
    {
        UINT Id;
        RecordingState State;
        RecordingInfo Info;
    };

    struct Work
    {
        UINT Id;
        Step What;
    };

    LONG m_references = 1;
    CRITICAL_SECTION m_lock;
    RecorderDevice *m_device; // worker only, but for Supports and FindFolder
    RecordingStateListener *m_listener = nullptr;
    std::vector<Executor> m_executors;
    std::vector<Work> m_work;
    bool m_running = false;

    ~CallRecorder();
    Executor *
    Find(UINT executor);
    HRESULT
    Change(UINT executor,
           RecordingState state);
    HRESULT
    Queue(UINT executor,
          Step step);
    HRESULT
    Begin(UINT executor,
          RecordingState state,
          RecordingState back,
          Step step);
    static void CALLBACK
    Run(PTP_CALLBACK_INSTANCE instance,
        void *parameter);

  public:
    explicit CallRecorder(RecorderDevice *device); // takes the device

    void
    AddRef()
    {
        InterlockedIncrement(&m_references);
    }

    void
    Release();
    void
    AddExecutor(UINT executor);
    void
    CheckExecutor(UINT executor);
    void
    RemoveExecutor(UINT executor);
    HRESULT
    Start(UINT executor,
          int direction,
          const FILETIME *started,
          const RecordingNames *names);
    HRESULT
    Pause(UINT executor);
    HRESULT
    Finish(UINT executor);
    HRESULT
    GetState(UINT executor,
             RecordingState *state);
    bool
    HasEndpoint(UINT executor);
    bool
    Supported();
    void
    SetListener(RecordingStateListener *listener);
};

//
// What a client sees. Entries and Preferred are only there while calls can be recorded.
//
struct RecordingApplications
{
    bool Supported = false, Chosen = false;
    std::wstring Preferred;

    struct Entry
    {
        std::wstring Family, Name;
    };

    std::vector<Entry> Entries;
};

//
// Audio.cpp
//
OldAudioFactory *
CreateAudioFactory(IUnknown *serviceAudio); // the factory of a later service, or null
RecordingApplications
GetRecordingApplications();
HRESULT
SetRecordingApplication(LPCWSTR family); // null for none

//
// The numbers of PhoneCallAudioActiveEndpointType in the old service
//
enum CallEndpoint
{
    CallEndpointEarpiece = 0,
    CallEndpointSpeaker = 1,
    CallEndpointBluetooth = 5,
    CallEndpointAutomatic = 7
};

HRESULT
SetCallEndpoint(CallEndpoint endpoint); // for the running call
CallEndpoint
GetCallEndpoint();

//
// The decisions, apart from the driver access so that they can be tested
//
enum EndpointKind
{
    EndpointOther,
    EndpointHandset,
    EndpointSpeaker,
    EndpointHeadset,
    EndpointMicrophone,
    EndpointBluetooth
};

struct Endpoint
{
    EndpointKind Kind;
    bool Connected;
};

struct EndpointPair
{
    Endpoint Render, Capture;
};

int
FindEndpointPair(const KSTOPOLOGY_ENDPOINTIDPAIR *pairs,
                 int count,
                 const KSTOPOLOGY_ENDPOINTIDPAIR &wanted);
int
ChooseEndpointPair(const EndpointPair *pairs,
                   int count,
                   CallEndpoint endpoint);
LONG
VolumeValue(float level,
            ULONG delta,
            LONG minimum,
            LONG maximum);

//
// _DynamicRoutingRule of the audio service
//
struct DynamicRoutingRule
{
    DWORD Role; // 0 to 8, or 0x7fff for all
    DWORD Flow; // EDataFlow
    DWORD Type; // 1 avoid the device, 2 remap, 3 communications remap
    DWORD TargetRole;
    DWORD Flags;
    WCHAR DeviceId[128];
};

static_assert(sizeof(DynamicRoutingRule) == 276,
              "size of _DynamicRoutingRule");
DynamicRoutingRule
CallSoundRule();
HRESULT
CheckRoutingRules();

//
// Everything the call audio does to the system. The test puts a stand-in here.
//
struct AudioSystem
{
    std::vector<std::wstring> (*ListFilters)();
    HANDLE (*OpenFilter)(const std::wstring &path);
    DWORD (*Property)(HANDLE filter,
                      void *property,
                      DWORD propertySize,
                      void *value,
                      DWORD valueSize,
                      DWORD *returned);
    HRESULT (*AddRule)(DynamicRoutingRule *rule,
                       INT64 *cookie);
    HRESULT (*RemoveRule)(INT64 cookie);
};

extern AudioSystem g_audioSystem;
void
PrintAudioFilters();
