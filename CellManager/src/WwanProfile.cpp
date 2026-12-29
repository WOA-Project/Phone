/*++

Module Name:

    WwanProfile.cpp

Abstract:

    Turns a profile into the XML form that the WWAN service reads. The service
    still has its own writer, but does not export it. This one writes the same
    elements in the same order, for everything UpdateHelper can set.

--*/

#include "pch.h"
#include "WwanTypes.h"

namespace
{
const WCHAR ProfileV1[] = L"http://www.microsoft.com/networking/WWAN/profile/v1";
const WCHAR ProfileV2[] = L"http://www.microsoft.com/networking/WWAN/profile/v2";
const WCHAR ProfileV3[] = L"http://www.microsoft.com/networking/WWAN/profile/v3";
const WCHAR ProfileV4[] = L"http://www.microsoft.com/networking/WWAN/profile/v4";

//
// The values of an element, in the order of their numbers.
//
const PCWSTR BooleanNames[] = {L"false", L"true"};
const PCWSTR CreationTypeNames[] =
    {L"UserProvisioned", L"AdminProvisioned", L"OperatorProvisioned", L"DeviceProvisioned"};
const PCWSTR ConnectionModeNames[] = {L"manual", L"auto", L"auto-home"};
const PCWSTR CompressionNames[] = {L"DISABLE", L"ENABLE"};
const PCWSTR AuthProtocolNames[] = {L"NONE", L"PAP", L"CHAP", L"MsCHAPv2", L"AutoSelection"};
const PCWSTR IpTypeNames[] = {L"Default", L"IPv4", L"IPv6", L"IPv4v6", L"XLAT"};

class ProfileWriter
{
public:
    ProfileWriter(bool extended) : m_namespace(extended ? ProfileV4 : ProfileV1), m_error(ERROR_SUCCESS) {}

    ULONG Error() const { return m_error; }

    const std::wstring& Text() const { return m_text; }

    void Fail() { m_error = ERROR_BAD_PROFILE; }

    void BeginRoot(PCWSTR name)
    {
        m_text = L"<?xml version=\"1.0\"?>\n<";
        m_text.append(name).append(L" xmlns=\"").append(m_namespace).append(L"\">\n");
    }

    void Begin(PCWSTR name) { m_text.append(L"<").append(name).append(L">\n"); }

    void End(PCWSTR name) { m_text.append(L"</").append(name).append(L">\n"); }

    void Element(PCWSTR name, PCWSTR value, PCWSTR elementNamespace = nullptr)
    {
        m_text.append(L"<").append(name);
        if (elementNamespace != nullptr)
        {
            m_text.append(L" xmlns=\"").append(elementNamespace).append(L"\"");
        }
        m_text.append(L">");
        for (PCWSTR next = value; *next != L'\0'; next++)
        {
            switch (*next)
            {
            case L'&':
                m_text.append(L"&amp;");
                break;

            case L'<':
                m_text.append(L"&lt;");
                break;

            case L'>':
                m_text.append(L"&gt;");
                break;

            default:
                m_text.push_back(*next);
                break;
            }
        }
        m_text.append(L"</").append(name).append(L">\n");
    }

    template <size_t Count>
    void Element(PCWSTR name, ULONG value, const PCWSTR (&names)[Count], PCWSTR elementNamespace = nullptr)
    {
        if (value < Count)
        {
            Element(name, names[value], elementNamespace);
        }
        else
        {
            Fail();
        }
    }

    void Number(PCWSTR name, ULONG value) { Element(name, std::to_wstring((LONG)value).c_str()); }

private:
    PCWSTR m_namespace;
    ULONG m_error;
    std::wstring m_text;
};

void WriteLogonCredentials(ProfileWriter& writer, const WWAN_PROFILE& profile)
{
    writer.Begin(L"UserLogonCred");
    writer.Element(L"UserName", profile.userName);
    if (profile.ignorePassword)
    {
        writer.Element(L"IgnorePassword", TRUE, BooleanNames);
    }

    //
    // Form 0 leaves the password out. Form 1 encrypts it, which only the store of
    // the WWAN service uses.
    //
    if ((profile.passwordForm != 0) && ((profile.contextFlags & WWAN_CONTEXT_HAS_PASSWORD) != 0))
    {
        if ((profile.passwordForm == 1) || (profile.encryptedPasswordSize != 0))
        {
            writer.Fail();
        }
        else
        {
            writer.Element(L"Password", profile.password);
        }
    }
    writer.End(L"UserLogonCred");
}

void WriteContext(ProfileWriter& writer, const WWAN_PROFILE& profile)
{
    writer.Begin(L"Context");
    if ((profile.contextFlags & WWAN_CONTEXT_HAS_ACCESS_STRING) != 0)
    {
        writer.Element(L"AccessString", profile.accessString);
    }
    if ((profile.contextFlags & WWAN_CONTEXT_HAS_USER_NAME) != 0)
    {
        WriteLogonCredentials(writer, profile);
    }
    writer.Element(L"Compression", profile.compression, CompressionNames);
    writer.Element(L"AuthProtocol", profile.authProtocol, AuthProtocolNames);
    if (profile.isExtendedProfile && ((profile.contextFlags & WWAN_CONTEXT_HAS_IP_TYPE) != 0))
    {
        writer.Element(L"IPType", profile.ipType, IpTypeNames);
    }
    writer.End(L"Context");
}

void WriteExtendedPart(ProfileWriter& writer, const WWAN_PROFILE& profile)
{
    if (profile.purposeGroupCount != 0)
    {
        writer.Begin(L"PurposeGroups");
        for (ULONG i = 0; i < profile.purposeGroupCount; i++)
        {
            WCHAR text[40];

            if (StringFromGUID2(profile.purposeGroups[i], text, ARRAYSIZE(text)) == 0)
            {
                writer.Fail();
                break;
            }
            writer.Element(L"PurposeGroupGuid", text);
        }
        writer.End(L"PurposeGroups");
    }

    //
    // UpdateHelper only zeroes the profile for the internet, so that one gets this
    // element. Windows wrote it like that too.
    //
    if (!profile.adminEnable)
    {
        writer.Element(L"AdminEnable", FALSE, BooleanNames);
    }

    if ((profile.mmscUrl[0] != L'\0') || (profile.mmsMaximumMessageSize != 0))
    {
        writer.Begin(L"MmsConfiguration");
        if (profile.mmscUrl[0] != L'\0')
        {
            writer.Element(L"MmscUrl", profile.mmscUrl);
        }
        if (profile.mmscPort != 0)
        {
            writer.Number(L"MmscPort", profile.mmscPort);
        }
        if (profile.mmsMaximumMessageSize != 0)
        {
            writer.Number(L"MmsMaximumMessageSize", profile.mmsMaximumMessageSize);
        }
        writer.End(L"MmsConfiguration");
    }
}

ULONG WriteProfile(const WWAN_PROFILE& profile, std::wstring& text)
{
    PCWSTR root = profile.isExtendedProfile ? L"MBNProfileExt" : L"MBNProfile";
    ProfileWriter writer(profile.isExtendedProfile != 0);

    writer.BeginRoot(root);
    writer.Element(L"Name", profile.name);
    if (profile.description[0] != L'\0')
    {
        writer.Element(L"Description", profile.description);
    }
    if (profile.iconFilePath[0] != L'\0')
    {
        writer.Element(L"ICONFilePath", profile.iconFilePath);
    }
    writer.Element(L"IsDefault", profile.isDefault != 0, BooleanNames);
    writer.Element(L"ProfileCreationType", profile.profileCreationType, CreationTypeNames);
    if (!profile.isExtendedProfile || (profile.subscriberId[0] != L'\0'))
    {
        writer.Element(L"SubscriberID", profile.subscriberId);
    }
    if (profile.simIccId[0] != L'\0')
    {
        writer.Element(L"SimIccID", profile.simIccId);
    }
    if (profile.homeProviderName[0] != L'\0')
    {
        writer.Element(L"HomeProviderName", profile.homeProviderName);
    }
    writer.Element(L"ConnectionMode", profile.connectionMode, ConnectionModeNames);
    if (profile.contextFlags != 0)
    {
        WriteContext(writer, profile);
    }
    if (profile.isExtendedProfile)
    {
        WriteExtendedPart(writer, profile);
    }
    if (profile.isPurchaseProfile)
    {
        writer.Element(L"IsPurchaseProfile", TRUE, BooleanNames, ProfileV2);
    }

    //
    // Only a profile that never connects by itself can be an additional one.
    //
    if (profile.isAdditionalPdpContextProfile)
    {
        if (profile.isDefault || (profile.connectionMode != WwanConnectionModeManual))
        {
            writer.Fail();
        }
        writer.Element(L"IsAdditionalPdpContextProfile", TRUE, BooleanNames, ProfileV3);
    }
    writer.End(root);

    text = writer.Text();
    return writer.Error();
}
}

void WwanProfileInit(WWAN_PROFILE *profile)
{
    ZeroMemory(profile, sizeof(*profile));
    profile->adminEnable = TRUE;
    profile->unknown1544 = -1;
}

void WwanProfileCleanup(WWAN_PROFILE *profile)
{
    if (profile->encryptedPasswordSize != 0)
    {
        WwanMemFree(profile->encryptedPassword);
        profile->encryptedPasswordSize = 0;
        profile->encryptedPassword = nullptr;
    }
    if (profile->dataRoamingPartners != nullptr)
    {
        WwanMemFree(profile->dataRoamingPartners);
        profile->dataRoamingPartners = nullptr;
    }
}

ULONG WwanProfileGenerateXml(WWAN_PROFILE *profile, ULONG passwordForm, PWSTR *xml, BOOL)
{
    profile->passwordForm = passwordForm;

    try
    {
        std::wstring text;

        ULONG error = WriteProfile(*profile, text);
        if (error != ERROR_SUCCESS)
        {
            return error;
        }

        size_t size = (text.size() + 1) * sizeof(WCHAR);
        PWSTR copy = static_cast<PWSTR>(WwanMemAlloc((ULONG)size));
        if (copy == nullptr)
        {
            return ERROR_NOT_ENOUGH_MEMORY;
        }
        CopyMemory(copy, text.c_str(), size);
        SecureZeroMemory(&text[0], text.size() * sizeof(WCHAR));
        *xml = copy;
        return ERROR_SUCCESS;
    }
    catch (const std::exception&)
    {
        return ERROR_NOT_ENOUGH_MEMORY;
    }
}

void *WwanMemAlloc(ULONG size)
{
    void *memory = operator new[](size, std::nothrow);

    if (memory == nullptr)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return nullptr;
    }
    ZeroMemory(memory, size);
    return memory;
}

void WwanMemFree(void *memory)
{
    operator delete[](memory);
}
