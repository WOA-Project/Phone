/*++

Module Name:

    DialParser.cpp

Abstract:

    DialParse_Base, DialParse_GSM and DialParse_CDMA of the 23595 phone service.

    Left out: whether an entry of the SIM phone book exists. That only told the dial pad to dial
    it at once, before the call button is pressed, and the service no longer asks for that.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "DialCodes.h"
#include <strsafe.h>

namespace
{
const WCHAR OverridesKey[] = L"Service\\SupplementaryServiceCodeOverrides";

const HRESULT ParseIncomplete = 0x001880E0; // no # at the end yet

//
// The digits of a code. Zeros in front count as F, so that they are not lost.
//
const DWORD RawDialString = 0x0A;
const DWORD RawSimPhoneBook = 0x1B;
const DWORD RawUssd = 0x1C;
const DWORD RawOverflow = 0x1D;

const DWORD KnownCodes[] = {
    0x21,  0x30,  0x31,  0x33,  0x35,  0x37,  0x43,  0x61,  0x62,  0x66,  0x67,  0x75,  0x76,  0x77,
    0x96,  0xF3,  0xF4,  0xF5,  0x300, 0x330, 0x331, 0x332, 0x333, 0x351, 0x353, 0x360, 0x361, 0x362,
    0x363, 0x591, 0x592, 0x593, 0x594, 0x750, 0x751, 0x752, 0x753, 0x754, 0xF42, 0xF52, 0xF70, 0xF71,
    0xF72, 0xF73, 0xF74, 0xF75, 0xF76, 0xF77, 0xF78, 0xF79, 0xF83, 0xFF2, 0xFF4,
};

//
// What the registry may map a code to.
//
const DWORD AllowedOverrides[] = {
    0x1D,  0x21,  0x30,  0x31,  0x33,  0x35,  0x37,  0x43,  0x61,  0x62,  0x66,  0x67,  0x75,  0x76,
    0x77,  0x96,  0xF3,  0xF4,  0xF5,  0x300, 0x330, 0x331, 0x332, 0x333, 0x351, 0x353, 0x360, 0x361,
    0x362, 0x363, 0x591, 0x592, 0x593, 0x594, 0x750, 0x751, 0x752, 0x753, 0x754, 0xF42, 0xF52, 0xF70,
    0xF71, 0xF72, 0xF73, 0xF74, 0xF75, 0xF76, 0xF77, 0xF78, 0xF79, 0xFF2, 0xFF4,
};

template <size_t Count>
bool Contains(const DWORD (&codes)[Count], DWORD code)
{
    for (DWORD known : codes)
    {
        if (known == code)
        {
            return true;
        }
    }
    return false;
}

bool IsDigit(WCHAR c)
{
    return (c >= L'0') && (c <= L'9');
}

DWORD GetServiceCode(DWORD raw)
{
    switch (raw)
    {
    case RawDialString:
        return CodeDialString;
    case RawSimPhoneBook:
        return CodeSimPhoneBook;
    case RawUssd:
        return CodeUssd;
    case 0xF6:
        return CodeImei;
    }
    return Contains(KnownCodes, raw) ? (raw | CodeService) : CodeOther;
}

bool ChangesPin(DWORD raw)
{
    return ((raw >= 0xF3) && (raw <= 0xF5)) || (raw == 0xF42) || (raw == 0xF52);
}

//
// One or two digits: 0 to 4, 11 to 19 and 21 to 29. 4*number transfers the call.
//
bool GetInCallCode(PCWSTR text, DWORD& code, bool& hasNumber)
{
    hasNumber = false;
    if (text[0] == 0)
    {
        return false;
    }
    if (((text[1] != 0) && (text[2] != 0)) || !IsDigit(text[0]) || ((text[1] != 0) && !IsDigit(text[1])))
    {
        hasNumber = (text[0] == L'4') && (text[1] == L'*');
        code = 4;
        return hasNumber;
    }

    code = text[0] - L'0';
    if (text[1] == 0)
    {
        return code <= 4;
    }
    const DWORD second = text[1] - L'0';
    const bool valid = ((code == 1) || (code == 2)) && (second != 0);
    code = code * 16 + second;
    return valid;
}
}

void DialParser::Reset()
{
    m_pause[0] = 0;
    m_next = m_text;
    ZeroMemory(m_parameters, sizeof(m_parameters));
    m_count = 0;
    m_operation = 0;
    m_code = 0;
    m_hasRest = false;
    m_complete = true;
    m_inCall = false;
}

//
// Codes of the operator, from the registry.
//
bool DialParser::ParseSpecificCode(DialAction& action)
{
    const std::wstring text(m_text);

    for (PCWSTR name : {L"PartnerImmediateDialStrings", L"PartnerNonImmediateDialStrings"})
    {
        for (const std::wstring& entry : ReadPhoneTexts(SettingsKey, name))
        {
            if (entry == text)
            {
                action.Flags = (wcscmp(name, L"PartnerImmediateDialStrings") == 0) ? ActionImmediate : 0;
                action.Code = CodePartner;
                action.Count = 1;
                action.Parameters[0] = m_text;
                return true;
            }
        }
    }

    if (ReadPhoneText(SettingsKey, L"PersoUnlockCode") == text)
    {
        action.Code = CodePersoUnlock;
        return true;
    }

    if (m_context.Roaming &&
        (ReadPhoneNumber(SettingsKey, L"AllowHomeNetworkSpecificDialStringsWhileRoaming", FALSE) == FALSE))
    {
        for (const std::wstring& entry : ReadPhoneTexts(SettingsKey, L"HomeNetworkSpecificDialStrings"))
        {
            if (!entry.empty() && (text.compare(0, entry.size(), entry) == 0))
            {
                action.Code = CodeNotRoaming;
                return true;
            }
        }
    }
    return false;
}

//
// Takes the part behind the first pause away from the number.
//
bool DialParser::SplitPause()
{
    WCHAR *pause = m_text + wcscspn(m_text, L"p,w");
    m_pause[0] = 0;
    if (*pause == 0)
    {
        return false;
    }

    WCHAR *to = m_pause;
    for (const WCHAR *from = pause; *from != 0; from++)
    {
        if ((*from != L' ') && (*from != L'\t'))
        {
            *to++ = *from;
        }
    }
    *to = 0;
    *pause = 0;
    return true;
}

void DialParser::ParseDialString()
{
    const size_t length = wcslen(m_text);
    const bool endsCode = (length != 0) && (m_text[length - 1] == L'#');

    m_operation = ServiceActivate;
    if (!SplitPause() && endsCode)
    {
        m_code = RawUssd;
        return;
    }
    m_code = RawDialString;
    m_parameters[m_count++] = m_text;
    if (m_pause[0] != 0)
    {
        m_parameters[m_count++] = m_pause;
    }
}

void DialParser::ParseNormalCase()
{
    while ((m_next - m_text < 3) && IsDigit(*m_next))
    {
        m_next++;
    }

    if ((m_next[0] == L'#') && (m_next[1] == 0))
    {
        m_next[0] = 0;
        m_operation = ServiceInterrogate;
        m_code = RawSimPhoneBook;
        m_parameters[m_count++] = m_text;
        return;
    }

    bool hasNumber;
    if (GetInCallCode(m_text, m_code, hasNumber))
    {
        m_operation = ServiceActivate;
        m_inCall = true;
        if (hasNumber)
        {
            m_parameters[m_count++] = m_text + 2;
        }
        return;
    }
    ParseDialString();
}

HRESULT DialParser::ParseCode(std::wstring& digits)
{
    if (*m_next == L'*')
    {
        m_next++;
        m_operation = (*m_next == L'*') ? ServiceRegister : (*m_next == L'#') ? ServiceInterrogate : ServiceActivate;
        m_next += (m_operation != ServiceActivate) ? 1 : 0;
    }
    else
    {
        m_next++;
        m_operation = ServiceDeactivate;
        if (*m_next == L'#')
        {
            m_next++;
            if (m_context.SimId.empty() ||
                (ReadPhoneNumber((SimSettingsKey + m_context.SimId).c_str(),
                                 L"EnableSupplementaryServiceEraseToDeactivateOverride", FALSE) == FALSE))
            {
                m_operation = ServiceErase;
            }
        }
    }

    DWORD code = 0;
    bool front = true;
    for (; IsDigit(*m_next); m_next++)
    {
        digits += *m_next;
        front = front && (*m_next == L'0');
        const DWORD digit = front ? 0xF : (*m_next - L'0');
        code = (((code & 0xF0000000) != 0) || (code == RawOverflow)) ? RawOverflow : (code * 16 + digit);
    }

    if ((code != 0) && ((*m_next == L'*') || (*m_next == L'#')))
    {
        m_code = code;
        return S_OK;
    }
    m_operation = 0;
    return (*m_next != 0) ? E_INVALIDARG : ParseIncomplete;
}

HRESULT DialParser::ParseParameters()
{
    while ((*m_next == L'*') && (m_count < ARRAYSIZE(m_parameters)))
    {
        *m_next++ = 0;
        m_parameters[m_count++] = m_next;
        while ((*m_next != 0) && (*m_next != L'*') && (*m_next != L'#'))
        {
            m_next++;
        }
    }

    if (*m_next == 0)
    {
        m_complete = false;
        return ParseIncomplete;
    }
    if (*m_next != L'#')
    {
        return E_INVALIDARG;
    }
    *m_next++ = 0;
    if (*m_next != 0)
    {
        if (m_count == ARRAYSIZE(m_parameters))
        {
            return E_INVALIDARG;
        }
        m_hasRest = true;
        m_parameters[m_count++] = m_next;
    }
    return S_OK;
}

void DialParser::BuildAction(DialAction& action) const
{
    action.Operation = m_operation;
    action.Count = m_count;
    CopyMemory(action.Parameters, m_parameters, sizeof(m_parameters));
    if (m_inCall)
    {
        action.Code = m_code | CodeInCall;
        return;
    }

    action.Flags = m_hasRest ? ActionHasRest : 0;
    action.Code = GetServiceCode(m_code);
    if (ChangesPin(m_code) && (m_code != 0xF3))
    {
        action.Flags |= ((m_operation == ServiceRegister) && m_complete) ? ActionImmediate : ActionNotImmediate;
    }
    else if ((action.Code == CodeImei) && (m_operation == ServiceInterrogate) && m_complete)
    {
        action.Flags |= ActionImmediate;
    }
    else if (action.Code == CodeOther)
    {
        action.Operation = 0;
        action.Count = 0;
    }
}

HRESULT DialParser::ParseGsm(DialAction& action)
{
    if ((m_text[0] != L'*') && (m_text[0] != L'#'))
    {
        ParseNormalCase();
        BuildAction(action);
        return S_OK;
    }
    if (ParseSpecificCode(action))
    {
        return S_OK;
    }

    const std::wstring original(m_text);
    std::wstring digits;
    HRESULT hr = ParseCode(digits);
    if (hr != E_INVALIDARG)
    {
        DWORD code;
        if (!digits.empty() && HasPhoneNumber(OverridesKey, digits.c_str(), code))
        {
            if (!Contains(AllowedOverrides, code))
            {
                return E_INVALIDARG;
            }
            m_code = code;
        }
        hr = (GetServiceCode(m_code) == CodeOther) ? E_INVALIDARG : ParseParameters();
    }
    if (hr == E_INVALIDARG)
    {
        //
        // Not a code of the phone. With a # at the end it is one of the network.
        //
        Reset();
        StringCchCopyW(m_text, ARRAYSIZE(m_text), original.c_str());
        ParseDialString();
    }

    if (ChangesPin(m_code) && !m_context.PinCodes)
    {
        return E_ACCESSDENIED;
    }
    BuildAction(action);
    return S_OK;
}

bool DialParser::ParseCdmaCode()
{
    static const struct
    {
        PCWSTR Prefix;
        DWORD Code;
    } codes[] = {{L"**04*", 0x800F4}, {L"**05*", 0x800F5}, {L"**042*", 0x80F42}, {L"**052*", 0x80F52}};

    const size_t length = wcslen(m_text);
    if ((length < 5) || (length >= 128) || (m_text[0] != L'*') || (m_text[length - 1] != L'#'))
    {
        return false;
    }
    for (const auto& known : codes)
    {
        const size_t prefix = wcslen(known.Prefix);
        if (wcsncmp(m_text, known.Prefix, prefix) == 0)
        {
            m_operation = ServiceRegister;
            m_next = m_text + prefix - 1;
            m_code = known.Code;
            return ParseParameters() == S_OK;
        }
    }
    if (wcscmp(m_text, L"*#06#") == 0)
    {
        m_operation = ServiceInterrogate;
        m_code = CodeImei;
        return true;
    }
    return false;
}

HRESULT DialParser::ParseCdma(DialAction& action)
{
    if (ParseSpecificCode(action))
    {
        return S_OK;
    }

    const std::wstring original(m_text);
    if (ParseCdmaCode())
    {
        if ((m_code != CodeImei) && !m_context.PinCodes)
        {
            return E_ACCESSDENIED;
        }
        action.Flags = ActionImmediate;
        action.Code = m_code;
        action.Operation = m_operation;
        action.Count = m_count;
        CopyMemory(action.Parameters, m_parameters, sizeof(m_parameters));
        return S_OK;
    }

    Reset();
    StringCchCopyW(m_text, ARRAYSIZE(m_text), original.c_str());
    SplitPause();
    action.Code = CodeDialString;
    action.Operation = ServiceActivate;
    action.Count = (m_pause[0] != 0) ? 2 : 1;
    action.Parameters[0] = m_text;
    action.Parameters[1] = (m_pause[0] != 0) ? m_pause : nullptr;
    return S_OK;
}

HRESULT DialParser::Parse(PCWSTR text, DialAction& action)
{
    ZeroMemory(&action, sizeof(action));
    if (text == nullptr)
    {
        return E_INVALIDARG;
    }

    Reset();
    if (FAILED(StringCchCopyW(m_text, ARRAYSIZE(m_text), text)))
    {
        return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    }
    const HRESULT hr = m_context.Cdma ? ParseCdma(action) : ParseGsm(action);
    action.Original = text;
    return hr;
}
