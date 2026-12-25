/*++

Module Name:

    ServiceCodes.cpp

Abstract:

    Service codes such as *21*number# and *#06#, and the text of their results.

    The services after 22621 lost the GSM parser and the result text, so a code arrives here as
    a number to dial. This is DialParse_GSM and SupSvcResultTextBuilder of the 19564 service.
    The texts themselves are still in the inbox PhoneServiceRes.dll, in the language of the
    system.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"

namespace
{
//
// The codes the provider knows, as hexadecimal digits. Zeros in front count as F.
//
const DWORD knownCodes[] = {
    0x21,  0x30,  0x31,  0x33,  0x35,  0x37,  0x43,  0x61,  0x62,  0x66,  0x67,
    0x75,  0x76,  0x77,  0x96,  0xF3,  0xF4,  0xF5,  0xF6,  0x300, 0x330, 0x331,
    0x332, 0x333, 0x351, 0x353, 0x360, 0x361, 0x362, 0x363, 0x591, 0x592, 0x593,
    0x594, 0x750, 0x751, 0x752, 0x753, 0x754, 0xF42, 0xF52, 0xF70, 0xF71, 0xF72,
    0xF73, 0xF74, 0xF75, 0xF76, 0xF77, 0xF78, 0xF79, 0xF83, 0xFF2, 0xFF4,
};
const DWORD codeKnown = 0x80000, codeText = 0x100000, codeUssd = 0x10001C, codeOther = 0x10001D,
            codeSilent = 0x20000;
const DWORD codeCallerId = 0x80031, codeImei = 0x800F6;

//
// What the provider reports (SupSvcResult), as far as it is needed.
//
struct Result
{
    void *Methods;
    BYTE Reserved[16];
    HRESULT Error;   // 24
    DWORD Code;      // 28
    DWORD Operation; // 32, ServiceOperation
    DWORD Status;    // 36: 1 on, 2 off
    DWORD Classes;   // 40
};

const GUID IID_ForwardingResult = {
    0xeaa03f31, 0xe762, 0x437d, {0x8e, 0x9a, 0x58, 0xb8, 0x32, 0xfd, 0xd4, 0xcf}}; // and caller id
const GUID IID_ImeiResult = {
    0xc5496be4, 0xf7ba, 0x4d86, {0x89, 0x5b, 0x67, 0x0b, 0x79, 0xdf, 0x75, 0xed}};
const GUID IID_UssdResult = {
    0x13199e84, 0x4692, 0x4526, {0xb7, 0xf4, 0x5e, 0x65, 0x58, 0xa5, 0x0f, 0xc0}};

//
// An entry of the call forwarding result, one for each class of service.
//
struct ForwardingEntry
{
    ForwardingEntry *Next;
    ForwardingEntry *Previous;
    DWORD Classes, Seconds;
    WCHAR Number[256];
    DWORD Status;
};

static_assert(offsetof(ForwardingEntry,
                       Status) == 536,
              "forwarding entry");

std::wstring
Text(UINT id,
     std::initializer_list<const WCHAR *> inserts = {})
{
    return PhoneText(id, inserts);
}

/*++

Routine Description:

    "Voice, data and fax", from one bit for each class.

--*/

std::wstring
ClassText(DWORD classes)
{
    std::wstring names[8];
    int count = 0;
    for (int bit = 0; bit < 8; bit++)
    {
        if (classes & (1u << bit))
        {
            names[count++] = Text(10051 + bit);
        }
    }
    if (!count)
    {
        return std::wstring();
    }
    return Text(10043 + count - 1,
                {names[0].c_str(), names[1].c_str(), names[2].c_str(), names[3].c_str(),
                 names[4].c_str(), names[5].c_str(), names[6].c_str(), names[7].c_str()});
}

UINT
ForwardingReason(DWORD code)
{
    switch (code)
    {
    case 0x80021:
        return 10037; // all calls
    case 0x80067:
        return 10038; // busy
    case 0x80061:
        return 10039; // no answer
    case 0x80062:
        return 10040; // not reachable
    case 0x80FF2:
        return 10041;
    case 0x80FF4:
        return 10042;
    }
    return 0;
}

std::wstring
ForwardingText(const BYTE *result,
               DWORD code)
{
    const std::wstring reason = Text(ForwardingReason(code)), on = Text(10035), off = Text(10036);
    const ForwardingEntry *head = reinterpret_cast<const ForwardingEntry *>(result + 48);
    std::wstring text;
    int lines = 0;
    for (const ForwardingEntry *e = head->Next; e && e != head && lines < 16; e = e->Next, lines++)
    {
        //
        // The formats: class, number, seconds; each present or not.
        //
        static const UINT formats[2][2][2] = {{{10032, 10034}, {10031, 10033}},
                                              {{10028, 10030}, {10027, 10029}}};
        WCHAR seconds[16];
        swprintf_s(seconds, L"%lu", e->Seconds);
        const std::wstring classes = ClassText(e->Classes),
                           number(e->Number, wcsnlen(e->Number, ARRAYSIZE(e->Number)));
        const UINT format = formats[!classes.empty()][!number.empty()][e->Seconds != 0];
        if (!text.empty())
        {
            text += L"\n";
        }
        text += Text(format, {reason.c_str(), e->Status == 1 ? on.c_str() : off.c_str(),
                              number.c_str(), classes.c_str(), seconds});
    }
    return text;
}

std::wstring
Range(const BYTE *object)
{
    const WCHAR *start = *reinterpret_cast<const WCHAR *const *>(object + 48);
    const WCHAR *end = *reinterpret_cast<const WCHAR *const *>(object + 56);
    return start && end >= start && end - start < 1024 ? std::wstring(start, end) : std::wstring();
}

std::wstring
StatusText(DWORD status)
{
    return Text(status == 1 ? 10022 : status == 2 ? 10024 : 10026);
}
} // namespace

std::wstring
ServiceErrorText(HRESULT error)
{
    static const struct
    {
        DWORD Error;
        UINT Text;
    } texts[] = {
        {0x80088102, 10080},
        {0x80088103, 10017},
        {0x80088104, 10014},
        {0x80088100, 10015},
        {0x80088101, 10004},
        {0x80088105, 10005},
        {0x80088106, 10007},
        {0x80088109, 10018},
        {0x8008810A, 10002},
        {0x8008810B, 10019},
        {static_cast<DWORD>(E_INVALIDARG), 10008},
        {0x800710DD, 10007},
    };

    for (const auto &t : texts)
    {
        if (t.Error != static_cast<DWORD>(error))
        {
            continue;
        }
        const std::wstring text = Text(t.Text); // some are empty for lack of a SIM or UIM variant
        if (!text.empty())
        {
            return text;
        }
    }
    return Text(10010);
}

bool
ParseServiceCode(LPCWSTR number,
                 ServiceCode &code)
{
    ZeroMemory(&code, sizeof(code));
    const size_t length = number ? wcslen(number) : 0;
    if (length < 2 || length >= ARRAYSIZE(code.Original) || wcspbrk(number, L",;pPwW"))
    {
        return false;
    }
    wcscpy_s(code.Original, number);
    wcscpy_s(code.Buffer, number);
    DialAction &action = code.Action;
    action.Original = code.Original;

    static const struct
    {
        const WCHAR *Prefix;
        ServiceOperation Operation;
    } prefixes[] = {{L"*#", ServiceInterrogate},
                    {L"**", ServiceRegister},
                    {L"##", ServiceErase},
                    {L"*", ServiceActivate},
                    {L"#", ServiceDeactivate}};

    WCHAR *p = code.Buffer;
    for (const auto &prefix : prefixes)
    {
        if (!wcsncmp(p, prefix.Prefix, wcslen(prefix.Prefix)))
        {
            action.Operation = prefix.Operation;
            p += wcslen(prefix.Prefix);
            break;
        }
    }

    bool known = action.Operation != 0;
    DWORD value = 0;
    int digits = 0;
    for (bool front = true; known && *p >= L'0' && *p <= L'9'; p++, digits++)
    {
        front = front && *p == L'0';
        value = value << 4 | (front ? 0xF : *p - L'0');
    }
    if (known)
    {
        bool listed = false;
        for (DWORD k : knownCodes)
        {
            listed = listed || k == value;
        }
        known = listed && digits >= 2 && digits <= 3;
    }
    const WCHAR *rest = L"";
    if (known)
    {
        while (known && *p == L'*')
        {
            *p++ = 0;
            if (action.Count == ARRAYSIZE(action.Parameters))
            {
                known = false;
                break;
            }
            action.Parameters[action.Count++] = p;
            while (*p && *p != L'*' && *p != L'#')
            {
                p++;
            }
        }
        known = known && *p == L'#';
        if (known)
        {
            *p = 0;
            rest = p + 1;
        }
    }
    //
    // *31#number hides or shows the own number for one call: that is a call.
    //
    if (known && *rest && (codeKnown | value) == codeCallerId)
    {
        return false;
    }
    if (known && !*rest)
    {
        action.Code = codeKnown | value;
        return true;
    }
    if (number[length - 1] != L'#')
    {
        return false;
    }

    //
    // Everything else with # at the end is for the network.
    //
    ZeroMemory(&action, sizeof(action));
    action.Code = codeUssd;
    action.Operation = ServiceActivate;
    action.Count = 1;
    action.Parameters[0] = action.Original = code.Original;
    return true;
}

/*++

Routine Description:

    One or two digits during a call: hold, conference and so on.

--*/

bool
ParseInCallCode(LPCWSTR number,
                int &command,
                int &party)
{
    const size_t length = number ? wcslen(number) : 0;
    if (length < 1 || length > 2)
    {
        return false;
    }
    for (size_t i = 0; i < length; i++)
    {
        if (number[i] < L'0' || number[i] > L'9')
        {
            return false;
        }
    }
    const int first = number[0] - L'0', second = length == 2 ? number[1] - L'0' : 0;
    party = 0;
    if (length == 1)
    {
        static const int commands[] = {8, 0, 1, 2, 3};
        if (first >= ARRAYSIZE(commands))
        {
            return false;
        }
        command = commands[first];
        return true;
    }
    if (!second)
    {
        return false;
    }
    if (first == 1 && second <= 7)
    {
        command = 4;
        party = second;
        return true;
    }
    if (first == 1)
    {
        command = second == 8 ? 5 : 6;
        return true;
    }
    if (first == 2)
    {
        command = 7;
        party = second;
        return true;
    }
    return false;
}

/*++

Routine Description:

    Whether the original showed anything: the caller of the code asked for it, or only wants to
    hear of errors.

--*/

bool
ShowsServiceResult(IUnknown *object,
                   int show)
{
    const Result *result = reinterpret_cast<const Result *>(object);
    return result && !(result->Code & codeSilent) &&
           (show == 2 || (show == 1 && FAILED(result->Error)));
}

HRESULT
ServiceResultText(IUnknown *object,
                  std::wstring &text,
                  bool &answer)
{
    const Result *result = reinterpret_cast<const Result *>(object);
    BYTE *detail = nullptr;
    answer = false;
    text.clear();
    if (!result)
    {
        return E_POINTER;
    }
    const DWORD code = result->Code;
    const bool asked = result->Operation == ServiceInterrogate;
    if (code & codeText &&
        SUCCEEDED(object->QueryInterface(IID_UssdResult, reinterpret_cast<void **>(&detail))) &&
        detail)
    {
        const DWORD type = *reinterpret_cast<const DWORD *>(detail + 80);
        if (type == 1 || type == 2)
        {
            text = Range(detail);
            answer = type == 2;
        }
        else if (type == 3)
        {
            text = Text(10117);
        }
        else if (type == 4)
        {
            text = Text(10118);
        }
        reinterpret_cast<IUnknown *>(detail)->Release();
        return text.empty() ? E_INVALIDARG : S_OK;
    }
    if (FAILED(result->Error))
    {
        text = ServiceErrorText(result->Error);
    }
    else if (code == codeUssd || code == codeOther)
    {
        text = Text(10019);
    }
    else if (code == 0x800F5 || code == 0x80F52)
    {
        text = Text(10021);
    }
    else if (code == 0x800F4 || code == 0x80F42)
    {
        text = Text(10003);
    }
    else if (ForwardingReason(code) && asked &&
             SUCCEEDED(object->QueryInterface(IID_ForwardingResult,
                                              reinterpret_cast<void **>(&detail))) &&
             detail)
    {
        text = ForwardingText(detail, code);
        reinterpret_cast<IUnknown *>(detail)->Release();
    }
    else if (code == codeImei && asked &&
             SUCCEEDED(
                 object->QueryInterface(IID_ImeiResult, reinterpret_cast<void **>(&detail))) &&
             detail)
    {
        text = Range(detail);
        reinterpret_cast<IUnknown *>(detail)->Release();
    }
    else if (code == codeCallerId && asked &&
             SUCCEEDED(object->QueryInterface(IID_ForwardingResult,
                                              reinterpret_cast<void **>(&detail))) &&
             detail)
    {
        const DWORD state = *reinterpret_cast<const DWORD *>(detail + 48);
        text = Text(state == 1 || state == 2 ? 10022 : state == 3 ? 10024 : 10026);
        reinterpret_cast<IUnknown *>(detail)->Release();
    }
    else if (!asked)
    {
        text = Text(10020);
    }
    else if (result->Status == 1 && result->Classes)
    {
        const std::wstring classes = ClassText(result->Classes);
        text = classes.empty() ? Text(10022) : Text(10023, {classes.c_str()});
    }
    else
    {
        text = StatusText(result->Status);
    }
    return text.empty() ? E_UNEXPECTED : S_OK;
}
