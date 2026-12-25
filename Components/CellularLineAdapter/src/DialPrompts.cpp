/*++

Module Name:

    DialPrompts.cpp

Abstract:

    What the phone service asked before some calls: whether 5# means the fifth entry of the SIM
    card, and whether a video call may cost what it does.

--*/

#include "ChannelInternal.h"

namespace
{
//
// A video call to this line was agreed to a moment ago. The program that asked dials it again.
//
const ULONGLONG allowedFor = 30000;
SRWLOCK g_promptLock = SRWLOCK_INIT;
GUID g_allowedLine;
ULONGLONG g_allowedAt;
//
// The call to add video to, once that is agreed to.
//
DWORD g_addVideoTo;

std::wstring
DisplayNumber(LPCWSTR number)
{
    auto format = reinterpret_cast<HRESULT(STDAPICALLTYPE *)(LPCWSTR, LPWSTR, UINT)>(
        PhoneUtilFunction("Phone_FmtText_GlobalFormat"));
    WCHAR text[64] = {};
    return format && SUCCEEDED(format(number, text, ARRAYSIZE(text))) && *text ? text : number;
}

void
AllowVideo(const GUID &line)
{
    AcquireSRWLockExclusive(&g_promptLock);
    g_allowedLine = line;
    g_allowedAt = GetTickCount64();
    ReleaseSRWLockExclusive(&g_promptLock);
}

bool
TakeAllowed(const GUID &line)
{
    AcquireSRWLockExclusive(&g_promptLock);
    const bool allowed =
        g_allowedAt && g_allowedLine == line && GetTickCount64() - g_allowedAt < allowedFor;
    g_allowedAt = 0;
    ReleaseSRWLockExclusive(&g_promptLock);
    return allowed;
}

void
AddVideo(const GUID &id)
{
    IUnknown *line;
    LineState *state;
    if (FAILED(FindLine(id, &line, &state)))
    {
        return;
    }
    AcquireSRWLockShared(&g_promptLock);
    DWORD call = g_addVideoTo;
    ReleaseSRWLockShared(&g_promptLock);
    OldVideoLine *video = nullptr;
    HRESULT hr = line->QueryInterface(IID_VideoLine, reinterpret_cast<void **>(&video));
    if (SUCCEEDED(hr))
    {
        hr = video->AddVideo(&call, operationMark | NewOperation(0, id));
    }
    if (FAILED(hr))
    {
        Log("no video: %08lx", hr);
    }
    SafeRelease(video);
    line->Release();
    state->Release();
}

//
// "Don't show this message again"
//
void
StopAsking(const GUID &id)
{
    IUnknown *line;
    LineState *state;
    if (FAILED(FindLine(id, &line, &state)))
    {
        return;
    }
    OldLine *phone = nullptr;
    HRESULT hr = line->QueryInterface(IID_PhoneLine, reinterpret_cast<void **>(&phone));
    if (SUCCEEDED(hr))
    {
        hr = phone->SetVideoChargesEnabled(FALSE);
    }
    if (FAILED(hr))
    {
        Log("video charges are asked about again: %08lx", hr);
    }
    SafeRelease(phone);
    line->Release();
    state->Release();
}

PhoneDialog
ChargesDialog(const GUID &line)
{
    PhoneDialog dialog;
    std::wstring title = ReadPhoneText(L"VideoCallingChargesTitle"),
                 text = ReadPhoneText(L"VideoCallingChargesMessage"); // the operator can set these
    dialog.Title = title.empty() ? PhoneText(50034) : title;
    dialog.Text = text.empty() ? PhoneText(50035) : text;
    dialog.Buttons = {PhoneText(50038), PhoneText(50033)};
    dialog.Checkbox = PhoneText(50036);
    dialog.Checked = StopAsking;
    dialog.Line = line;
    return dialog;
}
} // namespace

/*++

Routine Description:

    Whether the number is a shortcut to an entry of the SIM card: 1# to 999#. The place in the
    phone book starts with 0.

--*/

bool
ParseSimShortcut(LPCWSTR number,
                 DWORD &place)
{
    int digits = 0;
    place = 0;
    for (; number && *number >= L'0' && *number <= L'9' && digits < 4; number++, digits++)
    {
        place = place * 10 + (*number - L'0');
    }
    return digits && digits < 4 && number[0] == L'#' && !number[1] && place && place-- <= 999;
}

/*++

Routine Description:

    Asks whether to call the number that is there. Nobody is called without the answer, because
    the user may have meant to go on with the number.

--*/

HRESULT
AskSimShortcut(OldCellularLine *cellular,
               const GUID &line,
               LPCWSTR number,
               DWORD place)
{
    WCHAR name[81] = {}, found[65] = {};
    HRESULT hr = cellular->ReadSimPhonebookEntry(place, name, ARRAYSIZE(name) - 1, found,
                                                 ARRAYSIZE(found) - 1);
    if (SUCCEEDED(hr) && !*found)
    {
        hr = HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    if (FAILED(hr))
    {
        Log("SIM entry %lu: %08lx", place + 1, hr);
        ShowPhoneMessage(ServiceErrorText(hr).c_str());
        return hr;
    }
    const std::wstring shortcut(number, wcslen(number) - 1), shown = DisplayNumber(found);
    PhoneDialog dialog;
    dialog.Title = PhoneText(TextPhone);
    dialog.Text = PhoneText(*name ? TextSimShortcutName : TextSimShortcut,
                            {shortcut.c_str(), shown.c_str(), name});
    dialog.Buttons = {PhoneText(TextCall), PhoneText(TextCancel)};
    dialog.Link = std::wstring(L"tel:") + found;
    dialog.Line = line;
    ShowPhoneDialog(dialog);
    return S_OK;
}

/*++

Routine Description:

    Some operators want the user to know what a video call costs. Returns false if there is
    nothing to ask, and the call can go ahead.

--*/

bool
AskVideoCall(OldLine *line,
             const GUID &id,
             LPCWSTR number)
{
    BOOL charges = FALSE;
    if (TakeAllowed(id) || FAILED(line->IsVideoChargesEnabled(&charges)) || !charges)
    {
        return false;
    }
    PhoneDialog dialog = ChargesDialog(id);
    dialog.Link = std::wstring(L"tel:") + number;
    dialog.Video = true;
    dialog.Chosen = AllowVideo;
    ShowPhoneDialog(dialog);
    return true;
}

bool
AskAddVideo(IUnknown *line,
            const GUID &id,
            DWORD call)
{
    OldLine *phone = nullptr;
    BOOL charges = FALSE;
    if (SUCCEEDED(line->QueryInterface(IID_PhoneLine, reinterpret_cast<void **>(&phone))) &&
        FAILED(phone->IsVideoChargesEnabled(&charges)))
    {
        charges = FALSE;
    }
    SafeRelease(phone);
    if (!charges)
    {
        return false;
    }
    AcquireSRWLockExclusive(&g_promptLock);
    g_addVideoTo = call;
    ReleaseSRWLockExclusive(&g_promptLock);
    PhoneDialog dialog = ChargesDialog(id);
    dialog.Chosen = AddVideo;
    ShowPhoneDialog(dialog);
    return true;
}
