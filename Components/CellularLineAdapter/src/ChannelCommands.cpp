/*++

Module Name:

    ChannelCommands.cpp

Abstract:

    Carries out the commands that belong to a line or a call.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"
#include "ChannelInternal.h"
#include <sddl.h>
#include <wtsapi32.h>

namespace
{
bool
IsNumber(const WCHAR *text,
         bool service)
{
    if (!*text)
    {
        return false;
    }
    if (service)
    {
        return true; // USSD answers can be any text
    }
    for (; *text; text++)
    {
        if (!wcschr(L"0123456789*#+,pPwW", *text))
        {
            return false;
        }
    }
    return true;
}

/*++

Routine Description:

    id is the one of the call or of its conference, and decides whose names the recording gets.
    As StartRecording and _StartRecordingConference of the old service.

--*/

HRESULT
StartRecording(OldCellularLine *cellular,
               LineState *state,
               const CallRecord &call,
               DWORD id,
               OPERATION op)
{
    std::vector<LPCWSTR> numbers, names;
    const bool single = call.Id == id;
    const std::vector<CallRecord> calls =
        single ? std::vector<CallRecord>{call} : ConferenceOf(state, call);
    FILETIME started = {};
    for (const CallRecord &c : calls)
    {
        numbers.push_back(c.Number.empty() ? L"-" : c.Number.c_str());
        names.push_back(c.Name.empty() ? L"-" : c.Name.c_str());
        if (CompareFileTime(&c.Started, &started) > 0)
        {
            started = c.Started;
        }
    }
    const RecordingNames list = {static_cast<DWORD>(calls.size()), 0, numbers.data(), names.data()};
    if (!started.dwLowDateTime && !started.dwHighDateTime)
    {
        GetSystemTimeAsFileTime(&started);
    }
    InterlockedExchange(&g_recording, TRUE);
    return cellular->StartRecording(&id, single ? call.Direction : 2, &started, &list, op);
}

/*++

Routine Description:

    The commands that need the voicemail or video part of a line.

--*/

HRESULT
RunVoicemail(const ChannelRequest &request,
             ChannelReply &reply,
             OldVoicemailLine *voicemail)
{
    switch (request.Command)
    {
    case ChannelActivateVoicemail:
        return request.A ? voicemail->ActivateVisualVoicemail()
                         : voicemail->DeactivateVisualVoicemail();
    case ChannelSyncVoicemail:
        return voicemail->StartVoicemailSync(request.A);
    case ChannelSetVoicemailPassword:
        return *request.Text && wcslen(request.Text) < 64 ? voicemail->SaveVvmPassword(request.Text)
                                                          : E_INVALIDARG;
    case ChannelGetVoicemailSetup:
    {
        int complete = 0, supported = 0;
        HRESULT hr = voicemail->IsVvmSetupComplete(&complete);
        if (SUCCEEDED(hr))
        {
            hr = voicemail->GetSupportsLocalVvmConfig(&supported);
        }
        reply.A = complete;
        reply.B = supported;
        return hr;
    }
    case ChannelSetVoicemailSetup:
        return voicemail->MarkVvmSetupComplete(request.A != 0);
    case ChannelGetVoicemailBranding:
        return voicemail->GetVisualVoicemailBranding(reply.Text, 256);
    case ChannelGetVoicemailAccessor:
    {
        GUID id = {};
        HRESULT hr = voicemail->GetVoicemailAccessorCreationParams(&id, reply.Text, 260);
        StringFromGUID2(id, reply.Text2, ARRAYSIZE(reply.Text2));
        return hr;
    }
    case ChannelMarkDataAffinitySeen:
        return voicemail->MarkDataAffinityNotificationSeen();
    }
    return E_INVALIDARG;
}

HRESULT
RunVideo(const ChannelRequest &request,
         OldVideoLine *video,
         OPERATION op)
{
    switch (request.B)
    {
    case ChannelVideoLocalOff:
        return video->DisableLocalVideo(&request.A, op);
    case ChannelVideoLocalOn:
        return video->EnableLocalVideo(&request.A, op);
    case ChannelVideoAdd:
        return video->AddVideo(&request.A, op);
    case ChannelVideoDrop:
        return video->DropVideo(&request.A, op);
    case ChannelVideoAccept:
        return video->AcceptVideo(&request.A, op);
    case ChannelVideoReject:
        return video->RejectVideo(&request.A, op);
    case ChannelVideoPause:
        return video->SetVideoPaused(&request.A, request.C != 0, op);
    }
    return E_INVALIDARG;
}

HRESULT
RunRealTimeText(const ChannelRequest &request,
                OldLine *line,
                OPERATION op)
{
    switch (request.B)
    {
    case ChannelTextSend:
        return line->SendRealTimeTextData(&request.A, request.Text, op);
    case ChannelTextAccept:
        return line->AcceptUpgradingRealTimeTextCall(&request.A, op);
    case ChannelTextUpgrade:
        return line->UpgradeToRealTimeTextCall(&request.A, op);
    case ChannelTextDowngrade:
        return line->DowngradeFromRealTimeTextCall(&request.A, op);
    }
    return E_INVALIDARG;
}

void
LeaveEmergencyMode(const GUID &id)
{
    IUnknown *line;
    LineState *state;
    OldCellularLine *cellular = nullptr;
    HRESULT hr = FindLine(id, &line, &state);
    if (FAILED(hr))
    {
        return;
    }
    if (SUCCEEDED(hr =
                      line->QueryInterface(IID_CellularLine, reinterpret_cast<void **>(&cellular))))
    {
        hr = cellular->ExitEmergencyCallbackMode(operationMark | NewOperation(0, id));
    }
    if (FAILED(hr))
    {
        Log("emergency callback mode does not end: %08lx", hr);
    }
    SafeRelease(cellular);
    line->Release();
    state->Release();
}

} // namespace

/*++

Routine Description:

    The line settings of the old service, which the provider still writes.

--*/

HRESULT
ReadVoicemailNumbers(const WCHAR *line,
                     ChannelReply &reply)
{
    WCHAR path[260];
    HKEY key;
    if (!*line || wcspbrk(line, L"\\/"))
    {
        return E_INVALIDARG;
    }
    swprintf_s(path, L"Software\\Microsoft\\Phone\\Service\\CellularProvider\\%s", line);
    LONG error = RegOpenKeyExW(HKEY_LOCAL_MACHINE, path, 0, KEY_QUERY_VALUE, &key);
    if (error == ERROR_FILE_NOT_FOUND)
    {
        return S_OK; // nothing stored yet
    }
    if (error)
    {
        return HRESULT_FROM_WIN32(error);
    }
    DWORD size = sizeof(reply.Text);
    if (RegGetValueW(key, nullptr, L"DefaultVoicemailNumber", RRF_RT_REG_SZ, nullptr, reply.Text,
                     &size))
    {
        reply.Text[0] = 0;
    }
    size = sizeof(reply.Text2);
    if (RegGetValueW(key, nullptr, L"OverrideVoicemailNumber", RRF_RT_REG_SZ, nullptr, reply.Text2,
                     &size))
    {
        reply.Text2[0] = 0;
    }
    size = sizeof(reply.A);
    if (RegGetValueW(key, nullptr, L"OverrideVoicemailNumberEnabled", RRF_RT_REG_DWORD, nullptr,
                     &reply.A, &size))
    {
        reply.A = 0;
    }
    RegCloseKey(key);
    return S_OK;
}

void
Copy(WCHAR (&target)[channelText],
     const std::wstring &text)
{
    wcsncpy_s(target, text.c_str(), _TRUNCATE);
}

void
SetUpgrade(LineState *state,
           DWORD call,
           DWORD upgrade,
           const GUID &id)
{
    {
        Lock lock(state->Section);
        for (CallRecord &c : state->Calls)
        {
            if (c.Id == call)
            {
                c.Details.Upgrade = upgrade;
                c.UpgradeId = id;
                c.UpgradeStarted = GetTickCount64();
            }
        }
    }
    ReportChange(ChangeCall, state->Id);
}

HRESULT
EndCall(IUnknown *line,
        LineState *state,
        DWORD call)
{
    OldLine *phone = nullptr;
    HRESULT hr = line->QueryInterface(IID_PhoneLine, reinterpret_cast<void **>(&phone));
    if (SUCCEEDED(hr))
    {
        hr = phone->End(&call, 0, operationMark | NewOperation(0, state->Id));
    }
    SafeRelease(phone);
    return hr;
}

/*++

Routine Description:

    Moving a call to the line of an app, as PhoneController of the old service did. An app that
    can take over the running call gets an id for it, and the cellular call ends when the app
    has its own. For any other app the user has to agree first, because the calls end before the
    app starts.

--*/

HRESULT
Upgrade(const ChannelRequest &request,
        ChannelReply &reply,
        IUnknown *line,
        LineState *state,
        const CallRecord &call)
{
    const DWORD takesOver = 0x10;
    DWORD now;
    GUID id = {};
    HRESULT hr = S_OK;
    {
        Lock lock(state->Section);
        now = state->UpgradeStateOf(call);
    }
    switch (request.B)
    {
    case ChannelUpgradeStart:
    case ChannelUpgradeStartAnyway:
    {
        if (now != UpgradePossible)
        {
            return HRESULT_FROM_WIN32(ERROR_INVALID_OPERATION);
        }
        if (ReadPhoneText(L"PreferredCallUpgradeLineId").empty())
        {
            return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
        }
        //
        // Only asked for an app that takes over the call. The confirmation for the others ends
        // every call anyway.
        //
        std::vector<DWORD> held;
        if (request.C & takesOver)
        {
            Lock lock(state->Section);
            for (const CallRecord &c : state->Calls)
            {
                if (c.Id != call.Id && c.State == CallHeld)
                {
                    held.push_back(c.Id);
                }
            }
        }
        if (!held.empty() && request.B == ChannelUpgradeStart)
        {
            reply.A = now;
            return S_FALSE;
        }
        for (DWORD c : held)
        {
            HRESULT ended = EndCall(line, state, c);
            if (FAILED(ended))
            {
                return ended;
            }
        }
        now = request.C & takesOver ? UpgradeRunning : UpgradeConfirming;
        if (now == UpgradeRunning)
        {
            hr = CoCreateGuid(&id);
            if (FAILED(hr))
            {
                return hr;
            }
            StringFromGUID2(id, reply.Text, ARRAYSIZE(reply.Text));
            if (GetCallEndpoint() == CallEndpointEarpiece)
            {
                SetCallEndpoint(CallEndpointSpeaker);
            }
        }
        break;
    }
    case ChannelUpgradeConfirm:
    {
        if (now != UpgradeConfirming)
        {
            return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        }
        std::vector<DWORD> calls;
        {
            Lock lock(state->Section);
            for (const CallRecord &c : state->Calls)
            {
                if (c.State != CallIdle && c.State != CallTransferring)
                {
                    calls.push_back(c.Id);
                }
            }
        }
        for (DWORD c : calls)
        {
            HRESULT ended = EndCall(line, state, c);
            if (FAILED(ended))
            {
                hr = ended;
            }
        }
        if (FAILED(hr))
        {
            return hr;
        }
        now = UpgradeEnded;
        break;
    }
    case ChannelUpgradeCancel:
        if (now != UpgradeConfirming)
        {
            return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        }
        now = 0;
        break;
    case ChannelUpgradeDone:
        if (now != UpgradeRunning)
        {
            return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        }
        hr = EndCall(line, state, call.Id);
        if (FAILED(hr))
        {
            return hr;
        }
        now = UpgradeEnded;
        break;
    case ChannelUpgradeFailed:
        if (now != UpgradeRunning)
        {
            return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        }
        now = 0;
        ShowPhoneMessage(PhoneText(TextVideoFailed).c_str());
        break;
    default:
        return E_INVALIDARG;
    }
    SetUpgrade(state, call.Id, now, id);
    reply.A = now;
    return S_OK;
}

/*++

Routine Description:

    call: for the commands of a call, else null

--*/

HRESULT
RunOnLine(const ChannelRequest &request,
          ChannelReply &reply,
          IUnknown *line,
          LineState *state,
          const CallRecord *call)
{
    OldLineSettings *settings = nullptr;
    OldCellularLine *cellular = nullptr;
    OldMultiCall *multi = nullptr;
    HRESULT hr = E_NOINTERFACE;
    bool async = false;
    DWORD id = 0;
    auto operation = [&](DWORD event = 0)
    {
        async = true;
        id = NewOperation(event, state->Id);
        return operationMark | id;
    };
    line->QueryInterface(IID_LineSettings, reinterpret_cast<void **>(&settings));
    line->QueryInterface(IID_CellularLine, reinterpret_cast<void **>(&cellular));
    line->QueryInterface(IID_MultiCall, reinterpret_cast<void **>(&multi));
    switch (request.Command)
    {
    case ChannelSetCallForwarding:
        if (request.A > 1 || request.B > 2 ||
            (request.A ? !IsNumber(request.Text, false)
                       : *request.Text && !IsNumber(request.Text, false)))
        {
            hr = E_INVALIDARG;
        }
        else if (settings)
        {
            hr = settings->SetCallForwarding(request.A, request.Text, request.B,
                                             operation(ChangeForwardingSet));
        }
        break;
    case ChannelRefreshCallForwarding:
        if (cellular)
        {
            hr = cellular->RefreshCallForwardingState();
        }
        break;
    case ChannelQueryCallerIdSupport:
        if (cellular)
        {
            hr = cellular->InitiateRetrievalOfCIDRestrictionSupport();
        }
        break;
    case ChannelSetVoicemailNumber:
        if (request.A > 1 || (request.A || *request.Text ? !IsNumber(request.Text, false) : false))
        {
            hr = E_INVALIDARG;
        }
        else if (settings)
        {
            hr = settings->SetVoicemailAddress(request.A, request.Text,
                                               operation(ChangeVoicemailNumberSet));
        }
        break;
    case ChannelGetLineState:
    {
        Lock lock(state->Section);
        reply.A = state->Forwarding;
        wcscpy_s(reply.Text, state->ForwardingNumber);
        reply.B = state->VoicemailCount;
        reply.C = state->VoicemailUrgent;
        wcscpy_s(reply.Text2, state->VoicemailNumber);
        reply.D = (state->VoicemailKnown != 0) | (state->Values[2] ? 2 : 0) |
                  (state->Provisioning & 0xFF) << 8 | (state->Connectivity & 0xFF) << 16;
        hr = S_OK;
        break;
    }
    case ChannelSendServiceText:
        if (!IsNumber(request.Text, true))
        {
            hr = E_INVALIDARG;
        }
        else if (cellular)
        {
            hr = cellular->SendUssd2Data(request.Text);
        }
        break;
    case ChannelCancelServiceText:
        if (cellular)
        {
            hr = cellular->CancelUssd2Session();
        }
        break;
    case ChannelExitEmergencyMode:
        if (cellular)
        {
            hr = cellular->ExitEmergencyCallbackMode(operation());
        }
        break;
    case ChannelConference:
        if (multi)
        {
            hr = multi->Conference(&request.A, &request.B, operation());
        }
        break;
    case ChannelPrivate:
        if (multi)
        {
            hr = multi->Private(&request.A, operation());
        }
        break;
    case ChannelActivateVoicemail:
    case ChannelSyncVoicemail:
    case ChannelSetVoicemailPassword:
    case ChannelGetVoicemailSetup:
    case ChannelSetVoicemailSetup:
    case ChannelGetVoicemailBranding:
    case ChannelGetVoicemailAccessor:
    case ChannelMarkDataAffinitySeen:
    {
        OldVoicemailLine *voicemail = nullptr;
        hr = line->QueryInterface(IID_VoicemailLine, reinterpret_cast<void **>(&voicemail));
        if (SUCCEEDED(hr))
        {
            hr = RunVoicemail(request, reply, voicemail);
        }
        SafeRelease(voicemail);
        break;
    }
    case ChannelClearVoicemailCount:
        if (cellular)
        {
            hr = cellular->ClearNewVoicemailCount();
        }
        break;
    case ChannelRefreshVideoSetting:
        if (cellular)
        {
            hr = cellular->RefreshVideoCallingSetting();
        }
        break;
    case ChannelSetVideoSetting:
        if (cellular)
        {
            hr = cellular->SetVideoCallingSetting(request.A != 0, TRUE, operation(ChangeVideoSet));
        }
        break;
    case ChannelGetVideoState:
    {
        //
        // The caller adds what the line information says about the feature.
        //
        int roaming = 0;
        BOOL(STDAPICALLTYPE * textPhone)() =
            reinterpret_cast<BOOL(STDAPICALLTYPE *)()>(PhoneUtilFunction("IsTTYEnabled"));
        if (cellular)
        {
            hr = cellular->IsVoiceRoamingRestrictionActive(&roaming);
        }
        reply.A = VideoFeature() && SUCCEEDED(hr) && !roaming && !state->HasCalls() &&
                  !(textPhone && textPhone());
        hr = S_OK;
        break;
    }
    case ChannelGetVoiceRoaming:
    {
        int roaming = 0;
        if (cellular)
        {
            hr = cellular->IsVoiceRoamingRestrictionActive(&roaming);
        }
        reply.A = roaming != 0;
        break;
    }
    case ChannelGetVideoSharing:
    {
        int on = 0;
        UINT second = 0;
        hr = !VideoFeature() ? S_OK
             : cellular      ? cellular->GetVideoCapabilitySharingSettings(&on, &second)
                             : hr;
        reply.A = on;
        reply.B = second;
        break;
    }
    case ChannelSetVideoSharing:
        if (cellular)
        {
            hr = cellular->SetVideoCapabilitySharingSettings(request.A != 0);
        }
        break;
    case ChannelVideoCall:
    {
        if (request.B == ChannelVideoAdd && AskAddVideo(line, state->Id, request.A))
        {
            hr = S_OK;
            break;
        }
        OldVideoLine *video = nullptr;
        hr = line->QueryInterface(IID_VideoLine, reinterpret_cast<void **>(&video));
        if (SUCCEEDED(hr))
        {
            hr = RunVideo(request, video, operation());
        }
        SafeRelease(video);
        break;
    }
    case ChannelRealTimeText:
    {
        OldLine *phone = nullptr;
        hr = line->QueryInterface(IID_PhoneLine, reinterpret_cast<void **>(&phone));
        if (SUCCEEDED(hr))
        {
            hr = RunRealTimeText(request, phone, operation());
        }
        SafeRelease(phone);
        break;
    }
    case ChannelTransfer:
        if (cellular)
        {
            hr = cellular->ExplicitCallTransfer(operation());
        }
        break;
    case ChannelGetCall:
    {
        RecordingState recording = RecordingIdle;
        UINT recorded = 0;
        reply.A = call->Conference;
        reply.B = call->State;
        reply.C = call->Direction;
        Copy(reply.Text, call->Number);
        if (cellular && SUCCEEDED(cellular->GetRecordingState(&recording, &recorded)) &&
            (recorded == call->Id || (call->Conference && recorded == call->Conference) ||
             recording <= RecordingReady))
        {
            reply.D = recording;
        }
        hr = S_OK;
        break;
    }
    case ChannelLookupCaller:
        hr = state->LookupCaller(call->Id);
        break;
    case ChannelRecord:
        if (!cellular)
        {
            break;
        }
        if (request.B == ChannelRecordingStart)
        {
            hr = StartRecording(cellular, state, *call, request.A, operation());
        }
        else if (request.B == ChannelRecordingPause)
        {
            hr = cellular->PauseRecording(&request.A, operation());
        }
        else
        {
            hr = request.B == ChannelRecordingFinish
                     ? cellular->FinishRecording(&request.A, operation())
                     : E_INVALIDARG;
        }
        break;
    case ChannelGetCallDetails:
    {
        static_assert(sizeof(ChannelCallDetails) <= sizeof(reply.Text2),
                      "the details fit into the text");
        ChannelCallDetails details = call->Details;
        details.Conference = call->Conference;
        {
            Lock lock(state->Section);
            details.Upgrade = state->UpgradeStateOf(*call);
        }
        CopyMemory(reply.Text2, &details, sizeof(details));
        reply.A = call->Origin.Parts;
        Copy(reply.Text, WriteCallOrigin(call->Origin));
        hr = S_OK;
        break;
    }
    case ChannelGetComponentInfo:
        //
        // The reduced service refuses this for every line. A failed provider can have written a
        // part.
        //
        static_assert(channelComponentInfo <= sizeof(reply.Text2),
                      "the information fits into the text");
        if (cellular)
        {
            hr = cellular->GetCellularApiComponentInfo(reply.Text2);
        }
        if (FAILED(hr))
        {
            SecureZeroMemory(reply.Text2, sizeof(reply.Text2));
        }
        break;
    case ChannelShowNoVoicemail:
        ShowPhoneMessage(PhoneText(TextNoVoicemail).c_str());
        hr = S_OK;
        break;
    case ChannelUpgradeCall:
        hr = Upgrade(request, reply, line, state, *call);
        break;
    case ChannelSetLineCapabilities:
        hr = state->ChangeCapabilities(request.A, request.B != 0);
        break;
    default:
        hr = E_NOTIMPL;
    }
    if (async && SUCCEEDED(hr))
    {
        reply.A = id;
    }
    SafeRelease(multi);
    SafeRelease(cellular);
    SafeRelease(settings);
    return hr;
}

/*++

Routine Description:

    Whether the client may use a command. Everybody who can open the pipe may read and change
    settings, as in the old service. What acts on calls or shows their content is for the person
    at the device: another person can be signed in at the same time in a session that is not
    shown.

--*/

HRESULT
CheckAccess(HANDLE pipe,
            DWORD command)
{
    bool person = false, administrator = false;
    switch (command)
    {
    case ChannelSendServiceText:
    case ChannelCancelServiceText:
    case ChannelExitEmergencyMode:
    case ChannelConference:
    case ChannelPrivate:
    case ChannelSetCallEndpoint:
    case ChannelSetVoicemailPassword:
    case ChannelVideoCall:
    case ChannelRealTimeText:
    case ChannelTransfer:
    case ChannelGetCall:
    case ChannelGetConference:
    case ChannelLookupCaller:
    case ChannelRecord:
    case ChannelSetPreferredRecorder:
    case ChannelGetServiceResult:
    case ChannelGetVoicemailAccessor:
    case ChannelGetCallDetails:
    case ChannelUpgradeCall:
    case ChannelSetForegroundLine:
    case ChannelStoreNotification:
    case ChannelTakeNotification:
    case ChannelShowNoVoicemail:
    case ChannelNextDialog:
    case ChannelDialogState:
    case ChannelAskUpgrade:
    case ChannelShowCallError:
    case ChannelSetCallOrigin:
    case ChannelCallerIdApp:
    case ChannelTextReplied:
        person = true;
        break;
    case ChannelSetLineCapabilities:
    case ChannelAsk:
        administrator = true;
        break;
    default:
        return S_OK;
    }
    if (person)
    {
        ULONG session;
        WTS_CONNECTSTATE_CLASS *state = nullptr;
        DWORD size;
        if (GetNamedPipeClientSessionId(pipe, &session))
        {
            bool active = session == WTSGetActiveConsoleSessionId();
            if (!active &&
                WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, session, WTSConnectState,
                                            reinterpret_cast<LPWSTR *>(&state), &size))
            {
                active = session && *state == WTSActive;
                WTSFreeMemory(state);
            }
            if (active)
            {
                return S_OK;
            }
        }
    }
    //
    // Administrators, the system and the service account
    //
    static const WELL_KNOWN_SID_TYPE accounts[] = {WinBuiltinAdministratorsSid, WinLocalSystemSid,
                                                   WinLocalServiceSid};
    BOOL member = FALSE;
    if (!ImpersonateNamedPipeClient(pipe))
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    for (WELL_KNOWN_SID_TYPE account : accounts)
    {
        BYTE sid[SECURITY_MAX_SID_SIZE];
        DWORD size = sizeof(sid);
        if (member || (administrator && account == WinLocalServiceSid))
        {
            continue;
        }
        if (!CreateWellKnownSid(account, nullptr, sid, &size) ||
            !CheckTokenMembership(nullptr, sid, &member))
        {
            member = FALSE;
        }
    }
    if (!RevertToSelf())
    {
        TerminateProcess(GetCurrentProcess(),
                         ERROR_CANNOT_IMPERSONATE); // never go on as somebody else
    }
    return member ? S_OK : E_ACCESSDENIED;
}

/*++

Routine Description:

    The old service said it in a dialog, and again when a program asked for it while there was
    no call.

--*/

void
ShowEmergencyMode()
{
    bool active = false, calls = false;
    PhoneDialog dialog;
    {
        Guard guard;
        for (LineEntry &e : g_lines)
        {
            if (!e.Line)
            {
                continue;
            }
            Lock lock(e.State->Section);
            if (e.State->Values[2])
            {
                active = true;
                dialog.Line = e.Id;
            }
            calls = calls || !e.State->Calls.empty();
        }
    }
    if (!active || calls)
    {
        WithdrawDialogs(LeaveEmergencyMode);
        return;
    }
    dialog.Title = PhoneText(TextEmergencyTitle);
    dialog.Text = PhoneText(TextEmergency);
    dialog.Buttons = {PhoneText(TextEmergencyCancel), PhoneText(50007)};
    dialog.Emergency = true;
    dialog.Chosen = LeaveEmergencyMode;
    ShowPhoneDialog(dialog);
}
