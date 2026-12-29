/*++

Module Name:

    Voicemail.cpp

Abstract:

    Voicemail: the number, and visual voicemail. Windows lost visual voicemail in 25227 and the number in 25346.

Environment:

    User mode, ARM64

--*/

#include "Client.h"

namespace
{
//
// The one function that is needed of what the provider of visual voicemail offers
//
struct VoicemailAccessor : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Unused3() = 0;
    virtual HRESULT STDMETHODCALLTYPE Unused4() = 0;
    virtual HRESULT STDMETHODCALLTYPE Initialize(PCWSTR text) = 0;
};
const IID IID_VoicemailAccessor = {
    0x7b5c5900, 0x132c, 0x4446, {0x8b, 0xbb, 0xf5, 0xbb, 0x39, 0x33, 0x3c, 0xc5}};

const int ConnectionUnknown = 4;

HRESULT CommandForLine(DWORD command, const GUID *line, DWORD value = 0)
{
    GUID id;
    const HRESULT hr = FindLine(line, &id);
    return SUCCEEDED(hr) ? AskInternal(FrontLineCommand, command, &id, value) : hr;
}

HRESULT AskAboutLine(DWORD question, const GUID *line, int *answer)
{
    GUID id;
    DWORD second;
    const HRESULT hr = IsInitialized() ? FindLine(line, &id) : NotInitialized;
    return SUCCEEDED(hr) ? AskInternal(FrontAskLine, question, &id, answer, &second) : hr;
}
}

HRESULT STDAPICALLTYPE PhoneCallVoicemail(const GUID *line)
{
    RETURN_IF_WINDOWS_HAS(PhoneCallVoicemail, line);
    GUID id;
    const HRESULT hr = FindLine(line, &id);
    return SUCCEEDED(hr) ? AskPublic(FrontCallVoicemail, &id) : hr;
}

HRESULT STDAPICALLTYPE PhoneModifyVoicemailAddress(const GUID *line, int overridden, PCWSTR number)
{
    RETURN_IF_WINDOWS_HAS(PhoneModifyVoicemailAddress, line, overridden, number);
    VoicemailAddressSetting setting = {overridden, L""};
    if ((number != nullptr) && (wcsncpy_s(setting.Address, number, _TRUNCATE) == STRUNCATE))
    {
        return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    }
    GUID id;
    const HRESULT hr = FindLine(line, &id);
    return SUCCEEDED(hr) ? AskInternal(FrontModifyLineSetting, &id, SettingVoicemailAddress,
                                       static_cast<DWORD>(sizeof(setting)), reinterpret_cast<const BYTE *>(&setting))
                         : hr;
}

HRESULT STDAPICALLTYPE PhoneGetVoicemailNumberAndOverrideInfo(PCWSTR line, PWSTR number, UINT numberSize, PWSTR own,
                                                              UINT ownSize, int *overridden)
{
    RETURN_IF_WINDOWS_HAS(PhoneGetVoicemailNumberAndOverrideInfo, line, number, numberSize, own, ownSize, overridden);
    return IsInitialized() ? AskInternal(FrontGetVoicemailNumbers, line, numberSize, number, ownSize, own, overridden)
                           : NotInitialized;
}

HRESULT STDAPICALLTYPE PhoneActivateVisualVoicemail(const GUID *line)
{
    RETURN_IF_WINDOWS_HAS(PhoneActivateVisualVoicemail, line);
    return CommandForLine(LineActivateVoicemail, line);
}

HRESULT STDAPICALLTYPE PhoneDeactivateVisualVoicemail(const GUID *line)
{
    RETURN_IF_WINDOWS_HAS(PhoneDeactivateVisualVoicemail, line);
    return CommandForLine(LineDeactivateVoicemail, line);
}

HRESULT STDAPICALLTYPE PhoneStartVisualVoicemailSync(const GUID *line, ULONG reason)
{
    RETURN_IF_WINDOWS_HAS(PhoneStartVisualVoicemailSync, line, reason);
    return IsInitialized() ? CommandForLine(LineSyncVoicemail, line, reason) : NotInitialized;
}

HRESULT STDAPICALLTYPE PhoneIsVvmSetupComplete(const GUID *line, int *complete)
{
    RETURN_IF_WINDOWS_HAS(PhoneIsVvmSetupComplete, line, complete);
    return AskAboutLine(LineIsVoicemailSetUp, line, complete);
}

HRESULT STDAPICALLTYPE PhoneMarkVvmSetupComplete(const GUID *line, int complete)
{
    RETURN_IF_WINDOWS_HAS(PhoneMarkVvmSetupComplete, line, complete);
    return IsInitialized() ? CommandForLine(LineMarkVoicemailSetUp, line, static_cast<DWORD>(complete))
                           : NotInitialized;
}

HRESULT STDAPICALLTYPE PhoneSaveVvmPassword(const GUID *line, PCWSTR password)
{
    RETURN_IF_WINDOWS_HAS(PhoneSaveVvmPassword, line, password);
    GUID id;
    const HRESULT hr = IsInitialized() ? FindLine(line, &id) : NotInitialized;
    return SUCCEEDED(hr) ? AskInternal(FrontSaveVoicemailPassword, &id, password) : hr;
}

HRESULT STDAPICALLTYPE PhoneSupportsLocalVvmConfig(const GUID *line, int *supported)
{
    RETURN_IF_WINDOWS_HAS(PhoneSupportsLocalVvmConfig, line, supported);
    return AskAboutLine(LineSupportsVoicemailSettings, line, supported);
}

HRESULT STDAPICALLTYPE PhoneGetVisualVoicemailBranding(const GUID *line, PWSTR text, UINT size)
{
    RETURN_IF_WINDOWS_HAS(PhoneGetVisualVoicemailBranding, line, text, size);
    GUID id;
    const HRESULT hr = FindLine(line, &id);
    return SUCCEEDED(hr) ? AskInternal(FrontGetLineText, LineVoicemailBranding, &id, size, text) : hr;
}

HRESULT STDAPICALLTYPE PhoneMarkDataAffinityNotificationSeen(const GUID *line)
{
    RETURN_IF_WINDOWS_HAS(PhoneMarkDataAffinityNotificationSeen, line);
    return IsInitialized() ? CommandForLine(LineMarkDataNoticeSeen, line) : NotInitialized;
}

HRESULT STDAPICALLTYPE PhoneGetProviderLineVvmConnectivityState(const GUID *line, int *state)
{
    RETURN_IF_WINDOWS_HAS(PhoneGetProviderLineVvmConnectivityState, line, state);
    GUID id;
    LineInfo info = {};
    HRESULT hr = IsInitialized() ? FindLine(line, &id) : NotInitialized;
    if (SUCCEEDED(hr))
    {
        hr = AskInternal(FrontGetLineInfo, &id, reinterpret_cast<BYTE *>(&info));
    }
    if (SUCCEEDED(hr))
    {
        const bool setUp = (info.VoicemailSetUp == 3) || (info.VoicemailSetUp == 4);
        *state = setUp ? info.VoicemailConnection : ConnectionUnknown;
    }
    return hr;
}

HRESULT STDAPICALLTYPE PhoneGetVisualVoicemailAccessor(const GUID *line, IUnknown **accessor)
{
    RETURN_IF_WINDOWS_HAS(PhoneGetVisualVoicemailAccessor, line, accessor);
    GUID id;
    CLSID classId = {};
    WCHAR text[260] = L"";
    HRESULT hr = FindLine(line, &id);
    if (SUCCEEDED(hr))
    {
        hr = AskInternal(FrontGetVoicemailAccessor, &id, &classId, text);
    }
    if (FAILED(hr))
    {
        return hr;
    }

    VoicemailAccessor *created = nullptr;
    hr = CoCreateInstance(classId, nullptr, CLSCTX_INPROC_SERVER, IID_VoicemailAccessor,
                          reinterpret_cast<void **>(&created));
    if (SUCCEEDED(hr))
    {
        hr = created->Initialize(text);
        if (SUCCEEDED(hr))
        {
            *accessor = created;
        }
        else
        {
            created->Release();
        }
    }
    return hr;
}
