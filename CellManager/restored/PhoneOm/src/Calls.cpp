/*++

Module Name:

    Calls.cpp

Abstract:

    Commands for calls: conferences, video, text and recording

Environment:

    User mode, ARM64

--*/

#include "Client.h"

namespace
{
HRESULT Command(DWORD verb, const DWORD *call, DWORD other = 0)
{
    return (call != nullptr) ? AskInternal(FrontCallCommand, verb, *call, other) : E_POINTER;
}

HRESULT CommandIfReady(DWORD verb, const DWORD *call, DWORD other = 0)
{
    return IsInitialized() ? Command(verb, call, other) : NotInitialized;
}
}

HRESULT STDAPICALLTYPE PhoneConference(const DWORD *first, const DWORD *second)
{
    //
    // Windows still has this one and PhonePrivate, but on newer builds they do nothing.
    //
    static const auto windowsFunction = WindowsFunction<decltype(&PhoneConference)>("PhoneConference");
    const HRESULT hr = (windowsFunction != nullptr) ? windowsFunction(first, second) : E_NOTIMPL;
    if (hr != E_NOTIMPL)
    {
        return hr;
    }
    if ((first == nullptr) || (second == nullptr))
    {
        return E_POINTER;
    }
    if ((*first == 0) != (*second == 0))
    {
        return E_INVALIDARG;
    }
    return Command(VerbConference, first, *second);
}

HRESULT STDAPICALLTYPE PhonePrivate(const DWORD *call)
{
    static const auto windowsFunction = WindowsFunction<decltype(&PhonePrivate)>("PhonePrivate");
    const HRESULT hr = (windowsFunction != nullptr) ? windowsFunction(call) : E_NOTIMPL;
    return (hr != E_NOTIMPL) ? hr : Command(VerbPrivate, call);
}

//
// The records are those of PhoneGetState on this Windows. Keep their native layout.
// The first field contains caller text. The call id moved when 128 bytes were removed
// ahead of it. Newer records no longer identify their conference.
//
HRESULT STDAPICALLTYPE PhoneGetCallsInConference(const DWORD *conference, void **calls, UINT *count)
{
    RETURN_IF_WINDOWS_HAS(PhoneGetCallsInConference, conference, calls, count);
    if ((conference == nullptr) || (calls == nullptr) || (count == nullptr))
    {
        return E_POINTER;
    }

    *calls = nullptr;
    *count = 0;
    using GetState = HRESULT(STDAPICALLTYPE *)(BYTE * *calls, UINT * count, void *counts);
    static const auto getState = WindowsFunction<GetState>("PhoneGetState");
    BYTE *all = nullptr;
    UINT allCount = 0;
    const HRESULT hr = (getState != nullptr) ? getState(&all, &allCount, nullptr) : NotPossible;
    if (FAILED(hr))
    {
        return hr;
    }
    if (allCount == 0)
    {
        LocalFree(all);
        return E_FAIL;
    }

    const SIZE_T bytes = all != nullptr ? LocalSize(all) : 0;
    const SIZE_T size = bytes / allCount;
    if (bytes % allCount != 0 || (size != 6596 && size != 6600 && size != 6124))
    {
        LocalFree(all);
        return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    }
    const SIZE_T idOffset = size == 6124 ? 2916 : 3044;

    //
    // Each server knows the calls on its own lines.
    //
    DWORD members[ServerCount][16] = {};
    DWORD memberCounts[ServerCount] = {};
    for (UINT server = 0; server < ServerCount; server++)
    {
        const HRESULT asked = AskServer(server, PhoneFrontInternal_v1_0_c_ifspec, FrontGetConferenceCalls,
                                        *conference, &memberCounts[server], members[server]);
        memberCounts[server] = SUCCEEDED(asked) ? memberCounts[server] : 0;
    }
    const auto isMember = [&](DWORD id) {
        for (UINT server = 0; server < ServerCount; server++)
        {
            for (DWORD i = 0; (i < memberCounts[server]) && (i < ARRAYSIZE(members[server])); i++)
            {
                if (members[server][i] == id)
                {
                    return true;
                }
            }
        }
        return false;
    };

    UINT found = 0;
    for (UINT i = 0; i < allCount; i++)
    {
        DWORD id;
        memcpy(&id, all + i * size + idOffset, sizeof(id));
        if (isMember(id))
        {
            memmove(all + found * size, all + i * size, size);
            found++;
        }
    }
    if (found == 0)
    {
        LocalFree(all);
        return E_FAIL;
    }
    // Callers also use LocalSize and the returned count to identify the record layout.
    if (found < allCount)
    {
        BYTE *const selected = static_cast<BYTE *>(LocalAlloc(LMEM_FIXED, found * size));
        if (selected == nullptr)
        {
            LocalFree(all);
            return E_OUTOFMEMORY;
        }
        memcpy(selected, all, found * size);
        LocalFree(all);
        all = selected;
    }
    *calls = all;
    *count = found;
    return S_OK;
}

//
// As with PhoneExitEmergencyMode, the Windows of 25300 has it, but its service cannot do it any more.
//
HRESULT STDAPICALLTYPE PhoneExplicitCallTransfer(const GUID *line)
{
    static const auto windowsFunction =
        WindowsFunction<decltype(&PhoneExplicitCallTransfer)>("PhoneExplicitCallTransfer");
    GUID id;
    HRESULT hr = IsInitialized() ? FindLine(line, &id) : NotInitialized;
    if (SUCCEEDED(hr))
    {
        hr = AskInternal(FrontLineCommand, LineTransfer, &id, 0);
    }
    return (IsServerGone(hr) && (windowsFunction != nullptr)) ? windowsFunction(line) : hr;
}

HRESULT STDAPICALLTYPE PhoneAddVideo(const DWORD *call)
{
    RETURN_IF_WINDOWS_HAS(PhoneAddVideo, call);
    return CommandIfReady(VerbAddVideo, call);
}

HRESULT STDAPICALLTYPE PhoneDropVideo(const DWORD *call)
{
    RETURN_IF_WINDOWS_HAS(PhoneDropVideo, call);
    return CommandIfReady(VerbDropVideo, call);
}

HRESULT STDAPICALLTYPE PhoneAcceptVideo(const DWORD *call)
{
    RETURN_IF_WINDOWS_HAS(PhoneAcceptVideo, call);
    return CommandIfReady(VerbAcceptVideo, call);
}

HRESULT STDAPICALLTYPE PhoneRejectVideo(const DWORD *call)
{
    RETURN_IF_WINDOWS_HAS(PhoneRejectVideo, call);
    return CommandIfReady(VerbRejectVideo, call);
}

HRESULT STDAPICALLTYPE PhoneSetLocalVideo(const DWORD *call, int on)
{
    RETURN_IF_WINDOWS_HAS(PhoneSetLocalVideo, call, on);
    return CommandIfReady((on != 0) ? VerbEnableLocalVideo : VerbDisableLocalVideo, call);
}

HRESULT STDAPICALLTYPE PhoneSetVideoPaused(const DWORD *call, int paused)
{
    RETURN_IF_WINDOWS_HAS(PhoneSetVideoPaused, call, paused);
    return CommandIfReady(VerbSetVideoPaused, call, static_cast<DWORD>(paused));
}

HRESULT STDAPICALLTYPE PhoneAcceptUpgradingRealTimeTextCall(const DWORD *call)
{
    RETURN_IF_WINDOWS_HAS(PhoneAcceptUpgradingRealTimeTextCall, call);
    return CommandIfReady(VerbAcceptTextCall, call);
}

HRESULT STDAPICALLTYPE PhoneUpgradeToRealTimeTextCall(const DWORD *call)
{
    RETURN_IF_WINDOWS_HAS(PhoneUpgradeToRealTimeTextCall, call);
    return CommandIfReady(VerbUpgradeToTextCall, call);
}

HRESULT STDAPICALLTYPE PhoneDowngradeFromRealTimeTextCall(const DWORD *call)
{
    RETURN_IF_WINDOWS_HAS(PhoneDowngradeFromRealTimeTextCall, call);
    return CommandIfReady(VerbDowngradeFromTextCall, call);
}

HRESULT STDAPICALLTYPE PhoneSendRealTimeTextData(const DWORD *call, PCWSTR text)
{
    RETURN_IF_WINDOWS_HAS(PhoneSendRealTimeTextData, call, text);
    if ((text == nullptr) || (call == nullptr))
    {
        return E_POINTER;
    }
    return IsInitialized() ? AskInternal(FrontSendText, *call, text) : NotInitialized;
}

HRESULT STDAPICALLTYPE PhoneStartRecording(const DWORD *call)
{
    RETURN_IF_WINDOWS_HAS(PhoneStartRecording, call);
    return CommandIfReady(RecordingRequestStart, call);
}

HRESULT STDAPICALLTYPE PhonePauseRecording(const DWORD *call)
{
    RETURN_IF_WINDOWS_HAS(PhonePauseRecording, call);
    return CommandIfReady(RecordingRequestPause, call);
}

HRESULT STDAPICALLTYPE PhoneReinitiateCallerIdLookup(const DWORD *call)
{
    RETURN_IF_WINDOWS_HAS(PhoneReinitiateCallerIdLookup, call);
    return CommandIfReady(LookupRequestRepeat, call);
}

HRESULT STDAPICALLTYPE PhoneFinishRecording(const DWORD *call)
{
    RETURN_IF_WINDOWS_HAS(PhoneFinishRecording, call);
    return CommandIfReady(RecordingRequestFinish, call);
}

HRESULT STDAPICALLTYPE PhoneGetRecordingApplications(int *supported, int *chosen, PWSTR preferred, UINT size,
                                                     PhoneRecordingAppList *list)
{
    RETURN_IF_WINDOWS_HAS(PhoneGetRecordingApplications, supported, chosen, preferred, size, list);
    if (!IsInitialized())
    {
        return NotInitialized;
    }
    static_assert(sizeof(FRONT_APP) == sizeof(PhoneRecordingApp), "FRONT_APP");
    DWORD count = 0;
    FRONT_APP *apps = nullptr;
    const HRESULT hr = AskPublic(FrontGetRecordingApps, supported, chosen, size, preferred, &count, &apps);
    if (SUCCEEDED(hr))
    {
        list->Count = count;
        list->Applications = reinterpret_cast<PhoneRecordingApp *>(apps);
    }
    return hr;
}

HRESULT STDAPICALLTYPE PhoneSetRecordingApplication(PCWSTR packageFamilyName)
{
    RETURN_IF_WINDOWS_HAS(PhoneSetRecordingApplication, packageFamilyName);
    return IsInitialized() ? AskPublic(FrontSetRecordingApp, packageFamilyName) : NotInitialized;
}

void STDAPICALLTYPE PhoneFreeRecordingApplicationList(PhoneRecordingAppList *list)
{
    if (list == nullptr)
    {
        return;
    }
    for (UINT i = 0; i < list->Count; i++)
    {
        LocalFree(list->Applications[i].PackageFamilyName);
        LocalFree(list->Applications[i].DisplayName);
    }
    list->Count = 0;
    LocalFree(list->Applications);
    list->Applications = nullptr;
}

//
// The phone service answered this from the setting until 25163. Windows still has the function, but it
// always says no on later ones, so it is not asked. No key is an error, as it was.
//
HRESULT STDAPICALLTYPE PhoneGetShouldMuteKeypad(int *mute)
{
    if (!IsInitialized())
    {
        return NotInitialized;
    }

    HKEY key;
    LSTATUS error = RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\EventSounds\\Sounds\\Keypress", 0,
                                  KEY_QUERY_VALUE, &key);
    if (error != ERROR_SUCCESS)
    {
        return HRESULT_FROM_WIN32(error);
    }

    DWORD disabled = 0;
    DWORD size = sizeof(disabled);
    error = RegQueryValueExW(key, L"Disabled", nullptr, nullptr, reinterpret_cast<BYTE *>(&disabled), &size);
    RegCloseKey(key);
    if (error == ERROR_FILE_NOT_FOUND)
    {
        disabled = 0;
    }
    else if (error != ERROR_SUCCESS)
    {
        return HRESULT_FROM_WIN32(error);
    }
    else if (disabled > 1)
    {
        return HRESULT_FROM_WIN32(ERROR_BAD_CONFIGURATION);
    }
    *mute = static_cast<int>(disabled);
    return S_OK;
}
