/*++

Module Name:

    PhoneFrontServer.cpp

Abstract:

    The functions of rpc\PhoneFront.idl. They run on threads of the RPC runtime.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "PhoneFront.h"

namespace
{
const HRESULT IsShutdown = HRESULT_FROM_WIN32(ERROR_INVALID_STATE);

const DWORD MaximumConference = 16;

SRWLOCK g_lock = SRWLOCK_INIT;
PhoneFront *g_front;

template <class Function>
HRESULT WithFront(Function function)
{
    ComPtr<PhoneFront> front;
    AcquireSRWLockShared(&g_lock);
    front = g_front;
    ReleaseSRWLockShared(&g_lock);
    if (front == nullptr)
    {
        return IsShutdown;
    }
    try
    {
        return function(*front.Get());
    }
    catch (const std::exception&)
    {
        return E_OUTOFMEMORY;
    }
}

template <class Function>
HRESULT WithRecording(Function function)
{
    return WithFront([&](PhoneFront& front) {
        return (front.Recording() != nullptr) ? function(*front.Recording()) : E_NOINTERFACE;
    });
}

PWSTR CopyForClient(PCWSTR text)
{
    if (text == nullptr)
    {
        return nullptr;
    }
    const size_t size = (wcslen(text) + 1) * sizeof(WCHAR);
    void *copy = MIDL_user_allocate(size);
    if (copy != nullptr)
    {
        memcpy(copy, text, size);
    }
    return static_cast<PWSTR>(copy);
}
}

HRESULT ServeFrontCallCommand(handle_t, DWORD verb, DWORD callId, DWORD other)
{
    return WithFront([&](PhoneFront& front) { return front.CallCommand(verb, callId, other); });
}

HRESULT ServeFrontSendText(handle_t, DWORD callId, LPCWSTR text)
{
    return WithFront([&](PhoneFront& front) { return front.SendText(callId, text); });
}

HRESULT ServeFrontLineCommand(handle_t, DWORD command, const GUID *line, DWORD value)
{
    return WithFront([&](PhoneFront& front) { return front.LineCommand(command, *line, value); });
}

HRESULT ServeFrontAskLine(handle_t, DWORD question, const GUID *line, int *first, DWORD *second)
{
    *first = 0;
    *second = 0;
    return WithFront([&](PhoneFront& front) { return front.AskLine(question, *line, first, second); });
}

HRESULT ServeFrontGetLineText(handle_t, DWORD which, const GUID *line, DWORD size, LPWSTR text)
{
    text[0] = 0;
    return WithFront([&](PhoneFront& front) { return front.GetLineText(which, *line, text, size); });
}

HRESULT ServeFrontGetSimDetails(handle_t, const GUID *line, FRONT_SIM_DETAILS *details)
{
    *details = {};
    return WithFront([&](PhoneFront& front) { return front.GetSimDetails(*line, details); });
}

HRESULT ServeFrontGetPlaceText(handle_t, DWORD which, const GUID *line, DWORD size, LPWSTR text)
{
    text[0] = 0;
    return WithFront([&](PhoneFront& front) { return front.GetPlaceText(which, *line, text, size); });
}

HRESULT ServeFrontSaveVoicemailPassword(handle_t, const GUID *line, LPCWSTR password)
{
    return WithFront([&](PhoneFront& front) { return front.Commands()->SaveVvmPassword(*line, password); });
}

HRESULT ServeFrontModifyLineSetting(handle_t, const GUID *line, int setting, DWORD size, const BYTE *data)
{
    return WithFront(
        [&](PhoneFront& front) { return front.Commands()->ModifyLineSetting(*line, setting, data, size); });
}

HRESULT ServeFrontGetComponentInfo(handle_t, const GUID *line, BYTE *info)
{
    memset(info, 0, 268);
    return WithFront([&](PhoneFront& front) { return front.Commands()->GetCellularApiComponentInfo(*line, info); });
}

HRESULT ServeFrontGetVoicemailAccessor(handle_t, const GUID *line, GUID *classId, WCHAR *text)
{
    *classId = {};
    text[0] = 0;
    return WithFront([&](PhoneFront& front) {
        return front.Commands()->GetVoicemailAccessorCreationParams(*line, classId, text, 260);
    });
}

HRESULT ServeFrontGetVoicemailNumbers(handle_t, LPCWSTR line, DWORD numberSize, LPWSTR number, DWORD ownSize, LPWSTR own,
                            int *overridden)
{
    number[0] = 0;
    own[0] = 0;
    *overridden = 0;
    return WithFront(
        [&](PhoneFront&) { return ReadVoicemailNumbers(line, number, numberSize, own, ownSize, overridden); });
}

HRESULT ServeFrontMapPrefix(handle_t, int toPlus, LPCWSTR number, LPCWSTR operatorNumber, const GUID *defaultLine, DWORD size,
                  LPWSTR result)
{
    result[0] = 0;
    return WithFront([&](PhoneFront& front) {
        LineServiceInfo service = {};
        const HRESULT hr =
            (operatorNumber == nullptr) ? front.Facts()->GetServiceInfo(*defaultLine, &service) : S_OK;
        return SUCCEEDED(hr) ? MapDialPrefix(toPlus != 0, number, operatorNumber, service.Country, result, size) : hr;
    });
}

HRESULT ServeFrontGetAssistedNumber(handle_t, LPCWSTR number, int international, LPCWSTR operatorNumber, DWORD size,
                          LPWSTR result)
{
    result[0] = 0;
    return WithFront([&](PhoneFront&) {
        return GetAssistedDialNumber(number, international, operatorNumber, result, size);
    });
}

HRESULT ServeFrontGetAssistedDialSetting(handle_t, int *setting)
{
    *setting = 0;
    return WithFront([&](PhoneFront&) { return GetAssistedDialSetting(setting); });
}

HRESULT ServeFrontGetAggregateBranding(handle_t, int *known, int *color)
{
    *known = 0;
    *color = -1;
    return WithFront([&](PhoneFront& front) { return front.GetAggregateBranding(known, color); });
}

HRESULT ServeFrontGetLineInfo(handle_t, const GUID *line, BYTE *info)
{
    memset(info, 0, sizeof(LineInfo));
    return WithFront(
        [&](PhoneFront& front) { return front.Facts()->GetInfo(*line, reinterpret_cast<LineInfo *>(info)); });
}

HRESULT ServeFrontGetLineServiceInfo(handle_t, const GUID *line, BYTE *info)
{
    memset(info, 0, sizeof(LineServiceInfo));
    return WithFront([&](PhoneFront& front) {
        return front.Facts()->GetServiceInfo(*line, reinterpret_cast<LineServiceInfo *>(info));
    });
}

HRESULT ServeFrontGetConferenceCalls(handle_t, DWORD conference, DWORD *count, DWORD *calls)
{
    *count = 0;
    memset(calls, 0, MaximumConference * sizeof(DWORD));
    return WithFront([&](PhoneFront& front) {
        for (DWORD call : front.Commands()->GetConferenceCalls(conference))
        {
            if (*count < MaximumConference)
            {
                calls[(*count)++] = call;
            }
        }
        return S_OK;
    });
}

HRESULT ServeFrontAdvise(handle_t, DWORD count, const int *events, GUID *eventName, FRONT_LISTENER *listener)
{
    *eventName = {};
    *listener = nullptr;
    return WithFront([&](PhoneFront& front) {
        FrontListener *added = nullptr;
        const HRESULT hr = front.AddListener(events, count, &added);
        if (SUCCEEDED(hr))
        {
            *eventName = added->GetName();
            *listener = added; // with its reference
        }
        return hr;
    });
}

HRESULT ServeFrontGetNotice(FRONT_LISTENER listener, FRONT_NOTICE *notice, int *lost)
{
    return static_cast<FrontListener *>(listener)->GetNotice(notice, lost);
}

HRESULT ServeFrontUnadvise(FRONT_LISTENER *listener)
{
    FRONT_LISTENER_rundown(*listener);
    *listener = nullptr;
    return S_OK;
}

HRESULT ServeFrontCallVoicemail(handle_t, const GUID *line)
{
    return WithFront([&](PhoneFront& front) { return front.CallVoicemail(*line); });
}

HRESULT ServeFrontGetRecordingState(handle_t, const GUID *line, int *state)
{
    *state = CallRecordingNotAvailable;
    return WithRecording([&](RecordingControl& recording) {
        CallRecordingState value;
        const HRESULT hr = recording.GetRecordingState(*line, &value);
        *state = value;
        return hr;
    });
}

HRESULT ServeFrontIsEmergencyNumber(handle_t, LPCWSTR number, int *emergency)
{
    *emergency = 0;
    return WithFront([&](PhoneFront& front) {
        *emergency = front.IsEmergencyNumber(number);
        return S_OK;
    });
}

HRESULT ServeFrontAskDevice(handle_t, DWORD question, int *answer)
{
    *answer = 0;
    return WithFront([&](PhoneFront&) {
        *answer = AskPhone(question);
        return S_OK;
    });
}

HRESULT ServeFrontGetRecordingApps(handle_t, int *supported, int *chosen, DWORD size, LPWSTR preferred, DWORD *count,
                         FRONT_APP **apps)
{
    *supported = 0;
    *chosen = 0;
    preferred[0] = 0;
    *count = 0;
    *apps = nullptr;
    return WithRecording([&](RecordingControl& recording) {
        RecordingApplicationList list = {};
        HRESULT hr = recording.GetRecordingApplications(supported, chosen, preferred, size, &list);
        if (SUCCEEDED(hr) && (list.Count != 0))
        {
            *apps = static_cast<FRONT_APP *>(MIDL_user_allocate(list.Count * sizeof(FRONT_APP)));
            hr = (*apps != nullptr) ? hr : E_OUTOFMEMORY;
            for (UINT i = 0; (*apps != nullptr) && (i < list.Count); i++)
            {
                (*apps)[i] = {CopyForClient(list.Applications[i].PackageFamilyName),
                              CopyForClient(list.Applications[i].DisplayName)};
                *count = i + 1;
            }
        }
        PhoneFreeRecordingApplicationList(&list);
        return hr;
    });
}

HRESULT ServeFrontSetRecordingApp(handle_t, LPCWSTR family)
{
    return WithRecording([&](RecordingControl& recording) { return recording.SetRecordingApplication(family); });
}

HRESULT ServeFrontIsVideoCallingEnabled(handle_t, const GUID *line, int *enabled)
{
    *enabled = 0;
    return WithFront([&](PhoneFront& front) {
        LineServiceInfo service = {};
        const HRESULT hr = front.Facts()->GetServiceInfo(*line, &service);
        *enabled = (service.Features & FeatureVideoCallingOn) != 0;
        return hr;
    });
}

HRESULT ServeFrontGetVideoCapabilities(handle_t, const GUID *defaultLine, LPCWSTR number, int *capabilities)
{
    *capabilities = 0;
    return WithFront(
        [&](PhoneFront& front) { return front.GetVideoCapabilities(*defaultLine, number, capabilities); });
}

void SetPhoneFront(PhoneFront *front)
{
    AcquireSRWLockExclusive(&g_lock);
    g_front = front;
    ReleaseSRWLockExclusive(&g_lock);
}

//
// Also called by the RPC runtime when a client is gone
//
void __RPC_USER FRONT_LISTENER_rundown(FRONT_LISTENER context)
{
    if (context != nullptr)
    {
        static_cast<FrontListener *>(context)->Close();
    }
}

void FrontListener::Close()
{
    WithFront([&](PhoneFront& front) {
        front.RemoveListener(this);
        return S_OK;
    });
    Release();
}

void *__RPC_USER MIDL_user_allocate(size_t size)
{
    return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, size);
}

void __RPC_USER MIDL_user_free(void *memory)
{
    HeapFree(GetProcessHeap(), 0, memory);
}
