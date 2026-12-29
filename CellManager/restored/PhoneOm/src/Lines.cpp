/*++

Module Name:

    Lines.cpp

Abstract:

    Lines: emergency numbers, call forwarding, names, prefixes and video calling

Environment:

    User mode, ARM64

--*/

#include "Client.h"

namespace
{
HRESULT CommandForLine(DWORD command, const GUID *line, DWORD value = 0)
{
    GUID id;
    const HRESULT hr = FindLine(line, &id);
    return SUCCEEDED(hr) ? AskInternal(FrontLineCommand, command, &id, value) : hr;
}

HRESULT AskAboutLine(DWORD question, const GUID *line, int *answer, int *second = nullptr)
{
    GUID id;
    DWORD other = 0;
    HRESULT hr = FindLine(line, &id);
    if (SUCCEEDED(hr))
    {
        hr = AskInternal(FrontAskLine, question, &id, answer, &other);
    }
    if (SUCCEEDED(hr) && (second != nullptr))
    {
        *second = static_cast<int>(other);
    }
    return hr;
}

HRESULT AskAboutDevice(DWORD question, int *answer)
{
    return IsInitialized() ? AskPublic(FrontAskDevice, question, answer) : NotInitialized;
}

//
// The newer PhoneOm.dll of Windows keeps a few functions that always give the same answer. It is the
// one without video calls.
//
bool IsWindowsReduced()
{
    static const bool reduced = (FindWindowsFunction("PhoneAddVideo") == nullptr);
    return reduced;
}

//
// For everything that all lines have to do
//
HRESULT CommandForAll(DWORD command, const GUID& line)
{
    HRESULT answer = NotFound;
    for (UINT server = 0; server < ServerCount; server++)
    {
        const HRESULT hr = AskServer(server, PhoneFrontInternal_v1_0_c_ifspec, FrontLineCommand, command, &line, 0);
        if ((server == 0) || SUCCEEDED(hr) || (IsServerGone(answer) && !IsServerGone(hr)))
        {
            answer = hr;
        }
    }
    return answer;
}
}

HRESULT FindLine(const GUID *line, GUID *found)
{
    *found = GUID_NULL;
    if (line != nullptr)
    {
        *found = *line;
        return S_OK;
    }
    using GetLine = HRESULT(STDAPICALLTYPE *)(GUID * line);
    static const auto getLine = WindowsFunction<GetLine>("PhoneGetDefaultOutgoingLine");
    return (getLine != nullptr) ? getLine(found) : NotFound;
}

BOOL STDAPICALLTYPE PhoneIsEmergencyNumber(PCWSTR number)
{
    static const auto windowsFunction = WindowsFunction<decltype(&PhoneIsEmergencyNumber)>("PhoneIsEmergencyNumber");
    BOOL emergency = (windowsFunction != nullptr) ? windowsFunction(number) : FALSE;
    if (!IsWindowsReduced() || (number == nullptr))
    {
        return emergency;
    }

    //
    // It is one if a server says so. An IMS line can know others than the SIM.
    //
    for (UINT server = 0; (server < ServerCount) && !emergency; server++)
    {
        int answer = FALSE;
        const HRESULT hr = AskServer(server, PhoneFrontPublic_v1_0_c_ifspec, FrontIsEmergencyNumber, number, &answer);
        emergency = SUCCEEDED(hr) && (answer != FALSE);
    }
    return emergency;
}

//
// The Windows of 25300 still has it, but there it crashes the phone service. So Windows is only
// asked if there is no line of ours.
//
HRESULT STDAPICALLTYPE PhoneExitEmergencyMode()
{
    static const auto windowsFunction = WindowsFunction<decltype(&PhoneExitEmergencyMode)>("PhoneExitEmergencyMode");
    const HRESULT hr = AskInternal(FrontLineCommand, LineExitEmergencyMode, &GUID_NULL, 0);
    return (IsServerGone(hr) && (windowsFunction != nullptr)) ? windowsFunction() : hr;
}

//
// Until 25227 the service shows the notice, and our lines do nothing here. In 25300 it is the other
// way round.
//
HRESULT STDAPICALLTYPE PhoneRefreshEcbmState()
{
    static const auto windowsFunction = WindowsFunction<decltype(&PhoneRefreshEcbmState)>("PhoneRefreshEcbmState");
    if (!IsInitialized())
    {
        return NotInitialized;
    }
    const HRESULT hr = (windowsFunction != nullptr) ? windowsFunction() : S_OK;
    const HRESULT asked = CommandForAll(LineRefreshEmergencyMode, GUID_NULL);
    return (windowsFunction != nullptr) ? hr : asked;
}

HRESULT STDAPICALLTYPE PhoneIsVoiceRoamingRestrictionActive(const GUID *line, int *active)
{
    static const auto windowsFunction =
        WindowsFunction<decltype(&PhoneIsVoiceRoamingRestrictionActive)>("PhoneIsVoiceRoamingRestrictionActive");
    if ((windowsFunction != nullptr) && !IsWindowsReduced())
    {
        return windowsFunction(line, active);
    }
    if (active == nullptr)
    {
        return E_POINTER;
    }
    *active = FALSE;
    if (!IsInitialized())
    {
        return NotInitialized;
    }

    //
    // A line that is not one of ours has no restriction, as Windows says.
    //
    const HRESULT hr = AskAboutLine(LineRoamingRestriction, line, active);
    return ((windowsFunction != nullptr) && (IsServerGone(hr) || (hr == NotFound))) ? windowsFunction(line, active)
                                                                                 : hr;
}

HRESULT STDAPICALLTYPE PhoneGetCellularApiComponentInfo(const GUID *line, void *info)
{
    static const auto windowsFunction =
        WindowsFunction<decltype(&PhoneGetCellularApiComponentInfo)>("PhoneGetCellularApiComponentInfo");
    if ((windowsFunction != nullptr) && !IsWindowsReduced())
    {
        return windowsFunction(line, info);
    }
    GUID id;
    const HRESULT hr = FindLine(line, &id);
    return SUCCEEDED(hr) ? AskInternal(FrontGetComponentInfo, &id, static_cast<BYTE *>(info)) : hr;
}

//
// Windows still has it, but forgot what it was for: the name of the network on the call screen.
//
HRESULT STDAPICALLTYPE PhoneSetForegroundLine(const GUID *line)
{
    static const auto windowsFunction = WindowsFunction<decltype(&PhoneSetForegroundLine)>("PhoneSetForegroundLine");
    static const bool forgot = (FindWindowsFunction("PhoneGetAggregateBranding") == nullptr);
    if (!IsInitialized())
    {
        return NotInitialized;
    }
    const HRESULT hr = (windowsFunction != nullptr) ? windowsFunction(line) : S_OK;
    if (forgot && (line != nullptr))
    {
        const HRESULT asked = CommandForAll(LineForeground, *line);
        return (windowsFunction != nullptr) ? hr : asked;
    }
    return hr;
}

HRESULT STDAPICALLTYPE PhoneGetAggregateBranding(PhoneAggregateBranding *branding)
{
    RETURN_IF_WINDOWS_HAS(PhoneGetAggregateBranding, branding);
    if (branding == nullptr)
    {
        return E_POINTER;
    }
    if (!IsInitialized())
    {
        return NotInitialized;
    }
    *branding = {};
    return AskInternal(FrontGetAggregateBranding, &branding->Known, &branding->Color);
}

HRESULT STDAPICALLTYPE PhoneGetBrandingText(const GUID *line, PWSTR text, UINT size)
{
    RETURN_IF_WINDOWS_HAS(PhoneGetBrandingText, line, text, size);
    GUID id;
    const HRESULT hr = IsInitialized() ? FindLine(line, &id) : NotInitialized;
    return SUCCEEDED(hr) ? AskInternal(FrontGetLineText, LineBranding, &id, size, text) : hr;
}

HRESULT STDAPICALLTYPE PhoneGetNetworkAlert(PWSTR text, UINT size)
{
    RETURN_IF_WINDOWS_HAS(PhoneGetNetworkAlert, text, size);
    return AskInternal(FrontGetLineText, LineNetworkAlert, &GUID_NULL, size, text);
}

HRESULT STDAPICALLTYPE PhoneRefreshCallForwardingState(const GUID *line)
{
    RETURN_IF_WINDOWS_HAS(PhoneRefreshCallForwardingState, line);
    return IsInitialized() ? CommandForLine(LineRefreshCallForwarding, line) : NotInitialized;
}

HRESULT STDAPICALLTYPE PhoneModifyCallForwarding(const GUID *line, int on, PCWSTR number, int kind)
{
    RETURN_IF_WINDOWS_HAS(PhoneModifyCallForwarding, line, on, number, kind);
    CallForwardingSetting setting = {on, kind, L""};
    if ((number != nullptr) && (wcsncpy_s(setting.Number, number, _TRUNCATE) == STRUNCATE))
    {
        return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    }
    GUID id;
    const HRESULT hr = FindLine(line, &id);
    return SUCCEEDED(hr) ? AskInternal(FrontModifyLineSetting, &id, SettingCallForwarding,
                                       static_cast<DWORD>(sizeof(setting)), reinterpret_cast<const BYTE *>(&setting))
                         : hr;
}

HRESULT STDAPICALLTYPE PhoneInitiateRetrievalOfCIDRestrictionSupport(const GUID *line)
{
    RETURN_IF_WINDOWS_HAS(PhoneInitiateRetrievalOfCIDRestrictionSupport, line);
    return IsInitialized() ? CommandForLine(LineAskCallerIdSupport, line) : NotInitialized;
}

HRESULT STDAPICALLTYPE PhoneGetAssistedDialSetting(int *setting)
{
    RETURN_IF_WINDOWS_HAS(PhoneGetAssistedDialSetting, setting);
    return AskInternal(FrontGetAssistedDialSetting, setting);
}

HRESULT STDAPICALLTYPE PhoneGetAssistedDialNumber(PCWSTR number, int international, PCWSTR operatorNumber,
                                                  PCWSTR reserved, PWSTR result, UINT size)
{
    RETURN_IF_WINDOWS_HAS(PhoneGetAssistedDialNumber, number, international, operatorNumber, reserved, result, size);
    return AskInternal(FrontGetAssistedNumber, number, international, operatorNumber, size, result);
}

namespace
{
HRESULT MapPrefix(int toPlus, PCWSTR number, PCWSTR operatorNumber, PWSTR result, UINT size)
{
    GUID line = GUID_NULL;
    const HRESULT hr = (operatorNumber == nullptr) ? FindLine(nullptr, &line) : S_OK;
    return SUCCEEDED(hr) ? AskInternal(FrontMapPrefix, toPlus, number, operatorNumber, &line, size, result) : hr;
}
}

HRESULT STDAPICALLTYPE PhoneMapIddPrefixToPlus(PCWSTR number, PCWSTR operatorNumber, PCWSTR reserved, PWSTR result,
                                               UINT size)
{
    RETURN_IF_WINDOWS_HAS(PhoneMapIddPrefixToPlus, number, operatorNumber, reserved, result, size);
    return MapPrefix(TRUE, number, operatorNumber, result, size);
}

HRESULT STDAPICALLTYPE PhoneMapPlusToDialingPrefix(PCWSTR number, PCWSTR operatorNumber, PWSTR result, UINT size)
{
    RETURN_IF_WINDOWS_HAS(PhoneMapPlusToDialingPrefix, number, operatorNumber, result, size);
    return MapPrefix(FALSE, number, operatorNumber, result, size);
}

HRESULT STDAPICALLTYPE PhoneGetDeviceRealTimeTextEnabled(int *enabled)
{
    RETURN_IF_WINDOWS_HAS(PhoneGetDeviceRealTimeTextEnabled, enabled);
    return AskAboutDevice(DeviceTextCallsOn, enabled);
}

HRESULT STDAPICALLTYPE PhoneGetDeviceRealTimeTextAutomaticEnabled(int *enabled)
{
    RETURN_IF_WINDOWS_HAS(PhoneGetDeviceRealTimeTextAutomaticEnabled, enabled);
    return AskAboutDevice(DeviceTextCallsAutomatic, enabled);
}

HRESULT STDAPICALLTYPE PhoneGetDeviceSupportsVideoCalling(int *supported)
{
    RETURN_IF_WINDOWS_HAS(PhoneGetDeviceSupportsVideoCalling, supported);
    return AskAboutDevice(DeviceSupportsVideoCalling, supported);
}

HRESULT STDAPICALLTYPE PhoneIsVideoCallingEnabled(const GUID *line, int *enabled)
{
    RETURN_IF_WINDOWS_HAS(PhoneIsVideoCallingEnabled, line, enabled);
    GUID id;
    const HRESULT hr = FindLine(line, &id);
    return SUCCEEDED(hr) ? AskPublic(FrontIsVideoCallingEnabled, &id, enabled) : hr;
}

HRESULT STDAPICALLTYPE PhoneIsVideoCallingSwitchActionable(const GUID *line, int *actionable)
{
    RETURN_IF_WINDOWS_HAS(PhoneIsVideoCallingSwitchActionable, line, actionable);
    return AskAboutLine(LineVideoSwitchUsable, line, actionable);
}

HRESULT STDAPICALLTYPE PhoneModifyVideoCallingSetting(const GUID *line, int on)
{
    RETURN_IF_WINDOWS_HAS(PhoneModifyVideoCallingSetting, line, on);
    const VideoCallingSetting setting = {on != 0, TRUE};
    GUID id;
    const HRESULT hr = FindLine(line, &id);
    return SUCCEEDED(hr) ? AskInternal(FrontModifyLineSetting, &id, SettingVideoCalling,
                                       static_cast<DWORD>(sizeof(setting)), reinterpret_cast<const BYTE *>(&setting))
                         : hr;
}

HRESULT STDAPICALLTYPE PhoneRefreshVideoCallingSetting(const GUID *line)
{
    RETURN_IF_WINDOWS_HAS(PhoneRefreshVideoCallingSetting, line);
    return CommandForLine(LineRefreshVideoCalling, line);
}

HRESULT STDAPICALLTYPE PhoneGetVideoCapabilities(PCWSTR number, int *capabilities)
{
    RETURN_IF_WINDOWS_HAS(PhoneGetVideoCapabilities, number, capabilities);
    GUID line;
    const HRESULT hr = IsInitialized() ? FindLine(nullptr, &line) : NotInitialized;
    return SUCCEEDED(hr) ? AskPublic(FrontGetVideoCapabilities, &line, number, capabilities) : hr;
}

HRESULT STDAPICALLTYPE PhoneGetVideoCapabilitySharingSettings(const GUID *line, int *on, int *second)
{
    RETURN_IF_WINDOWS_HAS(PhoneGetVideoCapabilitySharingSettings, line, on, second);
    return IsInitialized() ? AskAboutLine(LineVideoSharing, line, on, second) : NotInitialized;
}

HRESULT STDAPICALLTYPE PhoneSetVideoCapabilitySharingSettings(const GUID *line, int on)
{
    RETURN_IF_WINDOWS_HAS(PhoneSetVideoCapabilitySharingSettings, line, on);
    return IsInitialized() ? CommandForLine(LineSetVideoSharing, line, static_cast<DWORD>(on)) : NotInitialized;
}
