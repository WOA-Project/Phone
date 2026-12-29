/*++

Module Name:

    ServiceCodeText.cpp

Abstract:

    The text of what a service code brought: SupSvcResultTextBuilder of the 23595 phone service.

    The original asked for the SIM or the UIM variant of an error text. The texts of Windows have
    only the first.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "DialCodes.h"

namespace
{
//
// SupSvcResult of PhoneProviders.dll. The other structures are what its interfaces return: they
// begin with the same fields.
//
struct SupSvcResult
{
    const void *Methods;
    BYTE Reserved[16];
    HRESULT Error;
    DWORD Code;
    DWORD Operation;
    DWORD Status; // 1 on, 2 off
    DWORD Classes;
};
static_assert(offsetof(SupSvcResult, Error) == 24 && offsetof(SupSvcResult, Classes) == 40, "SupSvcResult");

//
// The string class of the phone service
//
struct ResultString
{
    const WCHAR *Begin;
    const WCHAR *End;
};

struct TextResult // of USSD, and the IMEI without the kind
{
    SupSvcResult Base;
    ResultString Text;
    BYTE Reserved[16];
    DWORD Kind; // UssdKind
};
static_assert(offsetof(TextResult, Text) == 48 && offsetof(TextResult, Kind) == 80, "TextResult");

struct CallerIdResult
{
    SupSvcResult Base;
    DWORD State;
};
static_assert(offsetof(CallerIdResult, State) == 48, "CallerIdResult");

//
// One entry for each class of service, in a ring that starts in the result itself
//
struct ForwardingEntry
{
    const ForwardingEntry *Next;
    const ForwardingEntry *Previous;
    DWORD Classes;
    DWORD Seconds;
    WCHAR Number[256];
    DWORD Status;
};
static_assert(offsetof(ForwardingEntry, Number) == 24 && offsetof(ForwardingEntry, Status) == 536, "ForwardingEntry");

enum UssdKind
{
    UssdText = 1,
    UssdQuestion = 2,
    UssdTimeout = 3,
    UssdFailed = 4
};

const GUID IID_UssdResult = {0x13199e84, 0x4692, 0x4526, {0xb7, 0xf4, 0x5e, 0x65, 0x58, 0xa5, 0x0f, 0xc0}};
const GUID IID_ImeiResult = {0xc5496be4, 0xf7ba, 0x4d86, {0x89, 0x5b, 0x67, 0x0b, 0x79, 0xdf, 0x75, 0xed}};

//
// Call forwarding and the own caller ID
//
const GUID IID_InterrogateResult = {0xeaa03f31, 0xe762, 0x437d, {0x8e, 0x9a, 0x58, 0xb8, 0x32, 0xfd, 0xd4, 0xcf}};

struct CodeText
{
    DWORD Code;
    UINT Text;
};

const CodeText ErrorTexts[] = {
    {0x80088103, 10080}, {0x80088102, 10017}, {0x80088104, 10014}, {0x80088100, 10015},
    {0x80088101, 10004}, {0x80088105, 10005}, {0x80088106, 10007}, {0x80088109, 10018},
    {0x8008810A, 10002}, {0x8008810B, 10019}, {0x80070057, 10008}, {0x800710DD, 10007},
};

const CodeText ForwardingTexts[] = {
    {0x80021, 10037}, {0x80067, 10038}, {0x80061, 10039}, {0x80062, 10040}, {0x80FF2, 10041}, {0x80FF4, 10042},
};

template <size_t Count>
UINT Find(const CodeText (&texts)[Count], DWORD code, UINT fallback)
{
    for (const CodeText& entry : texts)
    {
        if (entry.Code == code)
        {
            return entry.Text;
        }
    }
    return fallback;
}

template <class T>
const T *GetDetail(IUnknown *object, REFGUID iid)
{
    void *detail = nullptr;
    return SUCCEEDED(object->QueryInterface(iid, &detail)) ? static_cast<const T *>(detail) : nullptr;
}

void ReleaseDetail(const void *detail)
{
    static_cast<IUnknown *>(const_cast<void *>(detail))->Release();
}

std::wstring GetString(const ResultString& text)
{
    return ((text.Begin != nullptr) && (text.End > text.Begin)) ? std::wstring(text.Begin, text.End) : std::wstring();
}

//
// "Voice, Data, and Fax"
//
std::wstring ClassText(DWORD classes)
{
    std::wstring names[8];
    UINT count = 0;
    for (UINT bit = 0; bit < ARRAYSIZE(names); bit++)
    {
        if ((classes & (1u << bit)) != 0)
        {
            names[count++] = PhoneText(10051 + bit);
        }
    }
    if (count == 0)
    {
        return {};
    }
    return PhoneText(10043 + count - 1,
                     {names[0].c_str(), names[1].c_str(), names[2].c_str(), names[3].c_str(), names[4].c_str(),
                      names[5].c_str(), names[6].c_str(), names[7].c_str()});
}

std::wstring ForwardingText(const SupSvcResult *result)
{
    const auto first = reinterpret_cast<const ForwardingEntry *>(result + 1);
    const std::wstring reason = PhoneText(Find(ForwardingTexts, result->Code, 0));
    std::wstring text;

    for (const ForwardingEntry *entry = first->Next; entry != first; entry = entry->Next)
    {
        const std::wstring status = PhoneText((entry->Status == 1) ? 10035 : 10036);
        const std::wstring classes = ClassText(entry->Classes);
        const std::wstring seconds = std::to_wstring(entry->Seconds);
        UINT format = (entry->Classes != 0) ? 10027 : 10031;
        format += (entry->Number[0] == 0) ? 1 : 0;
        format += (entry->Seconds != 0) ? 2 : 0;

        if (!text.empty())
        {
            text += L'\n';
        }
        text += PhoneText(format, {reason.c_str(), status.c_str(), entry->Number, classes.c_str(), seconds.c_str()});
    }
    return text;
}

bool HasClasses(DWORD code)
{
    switch (code)
    {
    case 0x80033:
    case 0x80035:
    case 0x80043:
    case 0x80330:
    case 0x80331:
    case 0x80332:
    case 0x80333:
    case 0x80351:
    case 0x80353:
        return true;
    }
    return false;
}

std::wstring StatusText(const SupSvcResult *result)
{
    if (result->Operation != ServiceInterrogate)
    {
        return PhoneText(10020);
    }
    return PhoneText((result->Status == 1) ? 10022 : (result->Status == 2) ? 10024 : 10026);
}

std::wstring SuccessText(IUnknown *object)
{
    const auto result = reinterpret_cast<const SupSvcResult *>(object);
    const bool asked = result->Operation == ServiceInterrogate;

    switch (result->Code)
    {
    case CodeUssd:
    case CodeOther:
        return PhoneText(10019);
    case 0x800F4:
    case 0x80F42:
        return PhoneText(10003);
    case 0x800F5:
    case 0x80F52:
        return PhoneText(10021);
    }

    if (result->Code == CodeImei)
    {
        const TextResult *imei = GetDetail<TextResult>(object, IID_ImeiResult);
        if (imei == nullptr)
        {
            return {};
        }
        const std::wstring text = GetString(imei->Text);
        ReleaseDetail(imei);
        return text;
    }

    if (asked && (Find(ForwardingTexts, result->Code, 0) != 0))
    {
        const SupSvcResult *forwarding = GetDetail<SupSvcResult>(object, IID_InterrogateResult);
        if (forwarding == nullptr)
        {
            return {};
        }
        const std::wstring text = ForwardingText(forwarding);
        ReleaseDetail(forwarding);
        return text;
    }

    if (asked && (result->Code == CodeCallerId))
    {
        const CallerIdResult *callerId = GetDetail<CallerIdResult>(object, IID_InterrogateResult);
        if (callerId == nullptr)
        {
            return {};
        }
        const DWORD state = callerId->State;
        ReleaseDetail(callerId);
        return PhoneText(((state == 1) || (state == 2)) ? 10022 : (state == 3) ? 10024 : 10026);
    }

    if (asked && (result->Status == 1) && HasClasses(result->Code))
    {
        const std::wstring classes = ClassText(result->Classes);
        return classes.empty() ? PhoneText(10022) : PhoneText(10023, {classes.c_str()});
    }
    return StatusText(result);
}
}

std::wstring ServiceCodeErrorText(HRESULT error)
{
    const std::wstring text = PhoneText(Find(ErrorTexts, static_cast<DWORD>(error), 10010));
    return text.empty() ? PhoneText(10010) : text; // Windows has lost 10018
}

HRESULT ReadServiceCodeResult(IUnknown *object, ServiceCodeResult& result)
{
    if (object == nullptr)
    {
        return E_POINTER;
    }

    const auto base = reinterpret_cast<const SupSvcResult *>(object);
    result = {base->Error, base->Code, false, {}};

    if ((base->Code & CodeNetworkText) != 0)
    {
        const TextResult *ussd = GetDetail<TextResult>(object, IID_UssdResult);
        if (ussd != nullptr)
        {
            result.Answer = ussd->Kind == UssdQuestion;
            result.Text = (ussd->Kind == UssdTimeout)  ? PhoneText(10117)
                          : (ussd->Kind == UssdFailed) ? PhoneText(10118)
                                                       : GetString(ussd->Text);
            ReleaseDetail(ussd);
            return S_OK;
        }
    }
    result.Text = FAILED(base->Error) ? ServiceCodeErrorText(base->Error) : SuccessText(object);
    return S_OK;
}
