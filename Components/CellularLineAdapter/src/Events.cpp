/*++

Module Name:

    Events.cpp

Abstract:

    Events for background tasks that SystemEventTriggerControllerSink of the 19564 service
    published. The event broker of Windows still takes them, and the phone service may still send
    them.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"

namespace
{
const UINT64 voicemailChanged = 0x41840B3EA3BD5875;    // WNF_SEB_VOICEMAIL_CHANGED
const UINT64 airplaneModeEnded = 0x41840B3EA3BD7075;   // WNF_SEB_AIRPLANE_MODE_DISABLED_FOR_...
const DWORD anyOption = 0xFFFFFFFF;

struct EventHeader
{
    WORD Size; // of the data, times four
    WORD Reserved;
    DWORD Options;
};

struct VoicemailEvent
{
    EventHeader Header;
    GUID Details; // the class that a background task gets
    GUID Line;
    DWORD Count;
    WCHAR Text[256];
};

static_assert(sizeof(EventHeader) == 8 && sizeof(VoicemailEvent) == 8 + 548, "of the event broker");

void
Publish(UINT64 state,
        EventHeader *event,
        DWORD size)
{
    DWORD session;
    if (!ProcessIdToSessionId(GetCurrentProcessId(), &session) || session)
    {
        return; // only the real service does
    }
    static const auto publish =
        reinterpret_cast<LONG(NTAPI *)(UINT64, const void *, const void *, ULONG, const void *)>(
            GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlPublishWnfStateData"));
    event->Size = static_cast<WORD>((size - sizeof(EventHeader)) * 4);
    event->Options = anyOption;
    const LONG status = publish ? publish(state, nullptr, event, size, nullptr) : -1;
    if (status < 0)
    {
        Log("event %016llx: %08lx", state, status);
    }
}
} // namespace

void
PublishVoicemail(const GUID &line,
                 DWORD count,
                 LPCWSTR text)
{
    VoicemailEvent event = {};
    event.Details = {0x4456c5c3, 0xdc01, 0x4ff3, {0xaf, 0x4e, 0x06, 0xf4, 0xeb, 0xcc, 0x3b, 0x09}};
    event.Line = line;
    event.Count = count;
    wcsncpy_s(event.Text, text ? text : L"", _TRUNCATE);
    Publish(voicemailChanged, &event.Header, sizeof(event));
}

/*++

Routine Description:

    The modem leaves airplane mode for an emergency call.

--*/

void
PublishAirplaneModeEnded()
{
    EventHeader event = {};
    Publish(airplaneModeEnded, &event, sizeof(event));
}
