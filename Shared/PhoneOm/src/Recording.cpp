/*++

Module Name:

    Recording.cpp

Abstract:

    Call recording, and the app that records.

Environment:

    User mode, ARM64

--*/

#include "PhoneOmInternal.h"

namespace
{
LPWSTR
CopyLocal(const WCHAR *text)
{
    const size_t size = (wcslen(text) + 1) * sizeof(WCHAR);
    LPWSTR copy = static_cast<LPWSTR>(LocalAlloc(LMEM_FIXED, size));
    if (copy)
    {
        memcpy(copy, text, size);
    }
    return copy;
}

} // namespace

extern "C"
{
HRESULT STDAPICALLTYPE
PhoneStartRecording(const int *call)
{
    TRY_INBOX(PhoneStartRecording, call);
    return SendCallCommand(ChannelRecord, call, ChannelRecordingStart);
}

HRESULT STDAPICALLTYPE
PhonePauseRecording(const int *call)
{
    TRY_INBOX(PhonePauseRecording, call);
    return SendCallCommand(ChannelRecord, call, ChannelRecordingPause);
}

HRESULT STDAPICALLTYPE
PhoneFinishRecording(const int *call)
{
    TRY_INBOX(PhoneFinishRecording, call);
    return SendCallCommand(ChannelRecord, call, ChannelRecordingFinish);
}

void STDAPICALLTYPE
PhoneFreeRecordingApplicationList(RecordingApplicationList *list)
{
    if (!list)
    {
        return;
    }
    for (DWORD i = 0; i < list->Count; i++)
    {
        LocalFree(list->Entries[i].Family);
        LocalFree(list->Entries[i].Name);
    }
    LocalFree(list->Entries);
    *list = {};
}

HRESULT STDAPICALLTYPE
PhoneGetRecordingApplications(int *supported,
                              int *chosen,
                              WCHAR *preferred,
                              UINT size,
                              RecordingApplicationList *list)
{
    TRY_INBOX(PhoneGetRecordingApplications, supported, chosen, preferred, size, list);
    ChannelReply reply;
    if (!supported || !chosen || !preferred || !size || !list)
    {
        return E_POINTER;
    }
    *supported = *chosen = 0;
    *list = {};
    HRESULT hr = ReadText(ChannelGetPreferredRecorder, nullptr, preferred, size);
    if (FAILED(hr))
    {
        return hr;
    }
    for (DWORD i = 0;; i++)
    {
        hr = SendCommand(ChannelGetRecordingApplication, nullptr, i, 0, nullptr, reply);
        if (FAILED(hr))
        {
            break;
        }
        *supported = reply.A;
        *chosen = reply.B;
        if (hr == S_FALSE)
        {
            return S_OK;
        }
        void *entries =
            list->Entries
                ? LocalReAlloc(list->Entries, (i + 1) * sizeof(*list->Entries), LMEM_MOVEABLE)
                : LocalAlloc(LMEM_FIXED, sizeof(*list->Entries));
        if (!entries)
        {
            hr = E_OUTOFMEMORY;
            break;
        }
        list->Entries = static_cast<RecordingApplicationEntry *>(entries);
        list->Entries[i] = {CopyLocal(reply.Text), CopyLocal(reply.Text2)};
        list->Count = i + 1;
        if (!list->Entries[i].Family || !list->Entries[i].Name)
        {
            hr = E_OUTOFMEMORY;
            break;
        }
    }
    PhoneFreeRecordingApplicationList(list);
    return hr;
}

HRESULT STDAPICALLTYPE
PhoneSetRecordingApplication(const WCHAR *family)
{
    TRY_INBOX(PhoneSetRecordingApplication, family);
    ChannelReply reply;
    return SendCommand(ChannelSetPreferredRecorder, nullptr, family != nullptr, 0, family,
                       reply); // null for none
}
} // extern "C"
