/*++

Module Name:

    Channel.cpp

Abstract:

    The server side of the channel: the pipe, who may use it, and the commands that need no
    line.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"
#include "ChannelInternal.h"
#include <sddl.h>
#include <wtsapi32.h>

namespace
{
HRESULT
GetChange(DWORD seen,
          ChannelReply &reply)
{
    Guard guard;
    reply.A = reply.B = g_lastChange;
    if (seen >= g_lastChange)
    {
        return S_FALSE; // nothing new, or a number from before the service started again
    }
    DWORD id = seen + 1;
    if (g_lastChange - seen > ARRAYSIZE(g_changes))
    {
        id = g_lastChange - ARRAYSIZE(g_changes) + 1;
    }
    const Change &change = g_changes[id % ARRAYSIZE(g_changes)];
    reply.A = id;
    reply.C = change.Event;
    reply.D = change.Value;
    StringFromGUID2(change.Line, reply.Text, ARRAYSIZE(reply.Text));
    return S_OK;
}

HRESULT
GetConference(const ChannelRequest &request,
              ChannelReply &reply)
{
    std::vector<DWORD> calls;
    {
        Guard guard;
        for (LineEntry &e : g_lines)
        {
            if (!e.Line)
            {
                continue;
            }
            Lock lock(e.State->Section);
            for (const CallRecord &c : e.State->Calls)
            {
                if (c.Conference == request.A)
                {
                    calls.push_back(c.Id);
                }
            }
        }
    }
    reply.B = static_cast<DWORD>(calls.size());
    if (request.B >= calls.size())
    {
        return S_FALSE;
    }
    reply.A = calls[request.B];
    return S_OK;
}

/*++

Routine Description:

    Below medium integrity only app containers. The access list has already asked them for one of
    the capabilities; with phoneCall alone they can only be a caller ID app.

--*/

bool
HasCapability(HANDLE token,
              LPCWSTR capability)
{
    DWORD size = 0;
    PSID sid = nullptr;
    bool found = false;
    GetTokenInformation(token, TokenCapabilities, nullptr, 0, &size);
    std::vector<BYTE> buffer(size);
    if (!size || !GetTokenInformation(token, TokenCapabilities, buffer.data(), size, &size) ||
        !ConvertStringSidToSidW(capability, &sid))
    {
        return false;
    }
    const TOKEN_GROUPS *groups = reinterpret_cast<const TOKEN_GROUPS *>(buffer.data());
    for (DWORD i = 0; i < groups->GroupCount; i++)
    {
        found = found || ((groups->Groups[i].Attributes & SE_GROUP_ENABLED) &&
                          EqualSid(groups->Groups[i].Sid, sid));
    }
    LocalFree(sid);
    return found;
}

HRESULT
CheckContainer(HANDLE pipe,
               DWORD command)
{
    if (!ImpersonateNamedPipeClient(pipe))
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    HANDLE token = nullptr;
    BOOL read = OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, TRUE, &token);
    HRESULT hr = read ? S_OK : HRESULT_FROM_WIN32(GetLastError());
    if (!RevertToSelf())
    {
        TerminateProcess(GetCurrentProcess(),
                         ERROR_CANNOT_IMPERSONATE); // never go on as somebody else
    }
    if (!read)
    {
        return hr;
    }
    BYTE label[sizeof(TOKEN_MANDATORY_LABEL) + SECURITY_MAX_SID_SIZE];
    DWORD container = 0, size;
    if (!GetTokenInformation(token, TokenIsAppContainer, &container, sizeof(container), &size) ||
        (!container &&
         !GetTokenInformation(token, TokenIntegrityLevel, label, sizeof(label), &size)))
    {
        hr = HRESULT_FROM_WIN32(GetLastError());
    }
    else if (!container)
    {
        PSID sid = reinterpret_cast<TOKEN_MANDATORY_LABEL *>(label)->Label.Sid;
        if (*GetSidSubAuthority(sid, *GetSidSubAuthorityCount(sid) - 1u) <
            SECURITY_MANDATORY_MEDIUM_RID)
        {
            hr = E_ACCESSDENIED;
        }
    }
    else if (command != ChannelSetCallOrigin && command != ChannelCallerIdApp &&
             !HasCapability(token, PHONE_CALL_SYSTEM))
    {
        hr = E_ACCESSDENIED;
    }
    CloseHandle(token);
    return hr;
}

HRESULT
Run(HANDLE pipe,
    ChannelRequest &request,
    ChannelReply &reply)
{
    if (request.Version != channelVersion)
    {
        return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    }
    if (wcsnlen(request.Text, ARRAYSIZE(request.Text)) == ARRAYSIZE(request.Text))
    {
        return E_INVALIDARG;
    }
    HRESULT access = CheckContainer(pipe, request.Command);
    if (SUCCEEDED(access))
    {
        access = CheckAccess(pipe, request.Command);
    }
    if (FAILED(access))
    {
        return access;
    }
    switch (request.Command)
    {
    case ChannelGetVoicemailNumbers:
        return ReadVoicemailNumbers(request.Text, reply);
    case ChannelGetOperation:
        return OperationResult(request.A, reply.A);
    case ChannelGetCallEndpoint:
        reply.A = GetCallEndpoint();
        return S_OK;
    case ChannelSetCallEndpoint:
        if (request.A != CallEndpointEarpiece && request.A != CallEndpointSpeaker &&
            request.A != CallEndpointBluetooth && request.A != CallEndpointAutomatic)
        {
            return E_INVALIDARG;
        }
        return SetCallEndpoint(static_cast<CallEndpoint>(request.A));
    case ChannelGetVideoCapabilities:
        return QueryCapabilities(request.Text, reply);
    case ChannelSetForegroundLine:
    {
        {
            Guard guard;
            g_foreground = request.Line;
            g_foregroundKnown = true;
        }
        ReportChange(ChangeLine, request.Line);
        return S_OK;
    }
    case ChannelGetForegroundLine:
    {
        Guard guard;
        GUID line = g_foreground;
        if (g_foregroundKnown)
        {
            reply.A = 1;
        }
        else
        {
            for (LineEntry &e : g_lines)
            {
                if (e.Line && !reply.A && e.State->HasCalls())
                {
                    reply.A = 2;
                    line = e.Id;
                }
            }
        }
        if (reply.A)
        {
            StringFromGUID2(line, reply.Text, ARRAYSIZE(reply.Text));
        }
        return S_OK;
    }
    case ChannelStoreNotification:
    {
        std::wstring link;
        HRESULT hr = StoreNotification(request.Text, &link);
        Copy(reply.Text, link);
        return hr;
    }
    case ChannelTakeNotification:
    {
        std::wstring arguments, inputs;
        if (request.A)
        {
            WithdrawDialog(request.Text);
        }
        HRESULT hr = TakeNotification(request.Text, arguments, inputs, reply.A);
        Copy(reply.Text, arguments);
        Copy(reply.Text2, inputs);
        return hr;
    }
    case ChannelNextDialog:
    {
        std::wstring id, content;
        bool checkbox = false;
        HRESULT hr = NextDialog(id, content, &checkbox);
        reply.A = checkbox;
        Copy(reply.Text, id);
        Copy(reply.Text2, content);
        return hr;
    }
    case ChannelDialogState:
        return DialogState(request.Text);
    case ChannelShowCallError:
        //
        // The others come from a line, so they are known here already.
        //
        if (request.A != CallErrorTooManyCalls && request.A != CallErrorTransfer)
        {
            return E_INVALIDARG;
        }
        ShowCallError(static_cast<CallError>(request.A), request.Line);
        return S_OK;
    case ChannelAskUpgrade:
    {
        const std::wstring id = AskUpgrade();
        Copy(reply.Text, id);
        Copy(reply.Text2, PhoneText(TextUpgradeContinue));
        return id.empty() ? E_FAIL : S_OK;
    }
    case ChannelSetCallOrigin:
        return SetCallOrigin(pipe, request);
    case ChannelCallerIdApp:
        return CallerIdApp(pipe, request, reply);
    case ChannelTextReplied:
        return TextReplied(request.Text);
    case ChannelAsk:
        return Ask(request, reply);
    case ChannelGetConference:
        return GetConference(request, reply);
    case ChannelGetRecordingApplication:
    {
        const RecordingApplications info = GetRecordingApplications();
        reply.A = info.Supported;
        reply.B = info.Chosen;
        reply.C = static_cast<DWORD>(info.Entries.size());
        if (request.A >= info.Entries.size())
        {
            return S_FALSE;
        }
        Copy(reply.Text, info.Entries[request.A].Family);
        Copy(reply.Text2, info.Entries[request.A].Name);
        return S_OK;
    }
    case ChannelGetPreferredRecorder:
        Copy(reply.Text, GetRecordingApplications().Preferred);
        return S_OK;
    case ChannelSetPreferredRecorder:
        return SetRecordingApplication(request.A ? request.Text : nullptr);
    case ChannelGetNetworkAlert:
    {
        Guard guard;
        Copy(reply.Text, g_alert);
        return S_OK;
    }
    case ChannelRefreshEmergencyMode:
        ShowEmergencyMode();
        return S_OK;
    case ChannelGetSetting:
        switch (request.A)
        {
        case ChannelAssistedDial:
            reply.A = ReadPhoneSetting(L"AssistedDialSetting", 0);
            return S_OK;
        case ChannelContinuousDtmf:
            reply.A = ReadPhoneSetting(L"ContinuousDTMFEnabled", 1);
            return S_OK;
        case ChannelRealTimeTextFeature:
            reply.A = ReadPhoneSetting(L"RTTCallFeature", 0);
            return S_OK;
        case ChannelVideoFeature:
            reply.A = VideoFeature();
            return S_OK;
        case ChannelVideoCalling:
            reply.A = DeviceVideoCalling();
            return S_OK;
        }
        return E_INVALIDARG;
    case ChannelGetUpgradeLine:
        Copy(reply.Text, ReadPhoneText(L"PreferredCallUpgradeLineId"));
        return S_OK;
    case ChannelSetUpgradeLine:
    {
        //
        // The line belongs to an app, so it is not known here; the caller checks that it can take
        // over calls.
        //
        WCHAR text[40];
        StringFromGUID2(request.Line, text, ARRAYSIZE(text));
        return WritePhoneText(L"PreferredCallUpgradeLineId", text);
    }
    case ChannelMapNumber:
        return request.A > NumberPlusToPrefix
                   ? E_INVALIDARG
                   : MapNumber(static_cast<NumberMap>(request.A), request.B != 0, request.Text,
                               reply.Text, 260);
    case ChannelGetBranding:
        return GetBranding(request.Text, reply.Text, 260);
    case ChannelGetServiceResult:
    {
        Guard guard;
        Copy(reply.Text, g_serviceText);
        reply.A = g_serviceResult;
        reply.B = g_serviceHr;
        reply.C = g_serviceAnswer;
        return S_OK;
    }
    case ChannelGetChange:
        return GetChange(request.A, reply);
    }
    CallRecord call;
    bool byCall = false;
    switch (request.Command)
    {
    case ChannelVideoCall:
    case ChannelRealTimeText:
    case ChannelGetCall:
    case ChannelLookupCaller:
    case ChannelRecord:
    case ChannelGetCallDetails:
    case ChannelUpgradeCall:
        byCall = true;
    }
    const bool byEither =
        (request.Command == ChannelConference || request.Command == ChannelPrivate) &&
        request.Line == GUID_NULL; // the line can be left out
    IUnknown *line;
    LineState *state;
    HRESULT hr = byCall || byEither ? FindCall(request.A, &line, &state, call)
                                    : FindLine(request.Line, &line, &state);
    if (FAILED(hr) && (request.Command == ChannelRecord || byEither) && request.A)
    {
        hr = FindCall(request.A, &line, &state, call, true);
    }
    if (FAILED(hr))
    {
        return hr;
    }
    hr = RunOnLine(request, reply, line, state, byCall ? &call : nullptr);
    line->Release();
    state->Release();
    return hr;
}

/*++

Routine Description:

    Waits for the pipe or the end of the service. A client that does nothing is dropped after
    the time.

--*/

bool
Finish(HANDLE pipe,
       BOOL started,
       OVERLAPPED &overlapped,
       DWORD wait,
       DWORD &size)
{
    HANDLE events[] = {g_stop, overlapped.hEvent};
    size = 0;
    if (!started)
    {
        DWORD error = GetLastError();
        if (error == ERROR_PIPE_CONNECTED)
        {
            return true;
        }
        if (error != ERROR_IO_PENDING)
        {
            return false;
        }
        if (WaitForMultipleObjects(2, events, FALSE, wait) != WAIT_OBJECT_0 + 1)
        {
            CancelIoEx(pipe, &overlapped);
        }
    }
    return !!GetOverlappedResult(pipe, &overlapped, &size, TRUE);
}

DWORD WINAPI
Serve(void *parameter)
{
    HANDLE pipe = parameter;
    OVERLAPPED overlapped = {};
    overlapped.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    while (overlapped.hEvent && WaitForSingleObject(g_stop, 0))
    {
        ChannelRequest request;
        ChannelReply reply = {};
        DWORD size;
        if (!Finish(pipe, ConnectNamedPipe(pipe, &overlapped), overlapped, INFINITE, size))
        {
            DisconnectNamedPipe(pipe);
            WaitForSingleObject(g_stop, 50);
            continue;
        }
        if (Finish(pipe, ReadFile(pipe, &request, sizeof(request), nullptr, &overlapped),
                   overlapped, timeout, size) &&
            size == sizeof(request))
        {
            reply.Result = Run(pipe, request, reply);
            //
            // A password does not stay in memory longer than needed.
            //
            if (request.Command == ChannelSetVoicemailPassword)
            {
                SecureZeroMemory(request.Text, sizeof(request.Text));
            }
            //
            // Then wait until the client has read it and closes its end.
            //
            if (Finish(pipe, WriteFile(pipe, &reply, sizeof(reply), nullptr, &overlapped),
                       overlapped, timeout, size))
            {
                Finish(pipe, ReadFile(pipe, &request, sizeof(request), nullptr, &overlapped),
                       overlapped, timeout, size);
            }
        }
        DisconnectNamedPipe(pipe);
    }
    CoUninitialize();
    if (overlapped.hEvent)
    {
        CloseHandle(overlapped.hEvent);
    }
    CloseHandle(pipe);
    return 0;
}

void
CreateChangeEvents()
{
    SECURITY_ATTRIBUTES security = {sizeof(security)};
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            eventAccess, SDDL_REVISION_1, &security.lpSecurityDescriptor, nullptr))
    {
        return;
    }
    for (DWORD i = 0; i < 2; i++)
    {
        WCHAR name[64];
        swprintf_s(name, CHANNEL_EVENT, i);
        g_changeEvents[i] = CreateEventW(&security, TRUE, FALSE, name);
        //
        // Somebody else's event is not used. The programs then ask from time to time.
        //
        if (g_changeEvents[i] && GetLastError() == ERROR_ALREADY_EXISTS)
        {
            CloseHandle(g_changeEvents[i]);
            g_changeEvents[i] = nullptr;
        }
        if (!g_changeEvents[i])
        {
            Log("change event %lu is not available", i);
        }
    }
    LocalFree(security.lpSecurityDescriptor);
}

} // namespace

void CALLBACK
StopOthers(PTP_CALLBACK_INSTANCE,
           void *parameter)
{
    GUID *active = static_cast<GUID *>(parameter);
    std::vector<IUnknown *> lines;
    {
        Guard guard;
        for (LineEntry &e : g_lines)
        {
            if (e.Line && e.Id != *active)
            {
                e.Line->AddRef();
                lines.push_back(e.Line);
            }
        }
    }
    for (IUnknown *line : lines)
    {
        OldVoicemailLine *voicemail = nullptr;
        HRESULT hr = line->QueryInterface(IID_VoicemailLine, reinterpret_cast<void **>(&voicemail));
        if (SUCCEEDED(hr))
        {
            hr = voicemail->StopVisualVoicemail(1);
        }
        if (FAILED(hr))
        {
            Log("visual voicemail of the other line: %08lx", hr);
        }
        SafeRelease(voicemail);
        line->Release();
    }
    delete active;
}

/*++

Routine Description:

    As _UpdateRecordingStateIfNeeded of the old service: a recording ends with its call, or when
    a call of the line that is not recorded is active, and pauses when its call is held. Only
    the user continues it.

--*/

void CALLBACK
Follow(PTP_CALLBACK_INSTANCE,
       void *changed)
{
    struct Item
    {
        IUnknown *Line;
        LineState *State;
    };

    std::vector<Item> items;
    {
        Guard guard;
        for (LineEntry &e : g_lines)
        {
            if (e.Line)
            {
                e.Line->AddRef();
                e.State->AddRef();
                items.push_back({e.Line, e.State});
            }
        }
    }
    for (Item &item : items)
    {
        OldCellularLine *cellular = nullptr;
        RecordingState recording = RecordingIdle;
        UINT id = 0;
        if (SUCCEEDED(item.Line->QueryInterface(IID_CellularLine,
                                                reinterpret_cast<void **>(&cellular))) &&
            SUCCEEDED(cellular->GetRecordingState(&recording, &id)) &&
            (recording == RecordingActive || recording == RecordingPaused))
        {
            bool found = false, end = false, held = false;
            {
                Lock lock(item.State->Section);
                for (const CallRecord &c : item.State->Calls)
                {
                    const bool recorded = c.Id == id || (c.Conference && c.Conference == id);
                    found = found || recorded;
                    end = end || c.State == static_cast<DWORD>(recorded ? CallIdle : CallActive);
                    held = held || (recorded && c.State == CallHeld);
                }
            }
            const DWORD call = id, any = 0;
            HRESULT hr = S_OK;
            auto operation = [&] { return operationMark | NewOperation(0, item.State->Id); };
            if (!found || end)
            {
                hr = cellular->FinishRecording(found ? &call : &any, operation());
            }
            else if (recording == RecordingActive && held)
            {
                hr = cellular->PauseRecording(&call, operation());
            }
            if (FAILED(hr))
            {
                Log("the recording does not follow the call: %08lx", hr);
            }
        }
        SafeRelease(cellular);
        item.Line->Release();
        item.State->Release();
    }
    if (changed)
    {
        ReportChange(ChangeCall, GUID());
    }
}

void
StartChannel()
{
    if (g_thread)
    {
        return;
    }
    SECURITY_ATTRIBUTES security = {sizeof(security)};
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            pipeAccess, SDDL_REVISION_1, &security.lpSecurityDescriptor, nullptr))
    {
        Log("channel access list: %lu", GetLastError());
        return;
    }
    HANDLE pipe = CreateNamedPipeW(
        CHANNEL_PIPE, PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1,
        sizeof(ChannelReply), sizeof(ChannelRequest), 0, &security);
    DWORD error = GetLastError();
    LocalFree(security.lpSecurityDescriptor);
    if (pipe == INVALID_HANDLE_VALUE)
    {
        Log("no channel: %lu", error);
        return;
    }
    CreateChangeEvents();
    g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (g_stop)
    {
        g_thread = CreateThread(nullptr, 0, Serve, pipe, 0, nullptr);
    }
    if (g_thread)
    {
        return;
    }
    Log("no channel thread: %lu", GetLastError());
    if (g_stop)
    {
        CloseHandle(g_stop);
    }
    g_stop = nullptr;
    CloseHandle(pipe);
}

void
StopChannel()
{
    if (g_thread)
    {
        SetEvent(g_stop);
        //
        // The service may hold a lock that a call of the channel waits for. The thread and its
        // handles stay then.
        //
        if (WaitForSingleObject(g_thread, 10000))
        {
            Log("the channel does not stop");
            return;
        }
        CloseHandle(g_thread);
        CloseHandle(g_stop);
        g_thread = g_stop = nullptr;
    }
    LineEntry lines[ARRAYSIZE(g_lines)];
    {
        Guard guard;
        CopyMemory(lines, g_lines, sizeof(lines));
        ZeroMemory(g_lines, sizeof(g_lines));
    }
    for (LineEntry &e : lines)
    {
        if (e.Line)
        {
            e.Line->Release();
            e.State->Release();
        }
    }
    Guard guard;
    g_foregroundKnown = false;
    for (HANDLE &event : g_changeEvents)
    {
        if (event)
        {
            CloseHandle(event);
            event = nullptr;
        }
    }
}
