/*++

Module Name:

    PhoneFunctions.h

Abstract:

    The functions of PhoneOm.dll that Windows does not have any more, as they were in 23595. The
    others are only passed on, see Windows.cpp.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <objbase.h>

struct PhoneNotifyData
{
    int Event; // PH_CHANGEEVENT, with the numbers of 23595
    GUID Line;
    DWORD Value;
};
static_assert(sizeof(PhoneNotifyData) == 24, "PhoneNotifyData");

using PhoneListenerCallback = UINT(CALLBACK *)(void *listener, ULONG_PTR context, const PhoneNotifyData *data);

struct PhoneRecordingApp
{
    PWSTR PackageFamilyName;
    PWSTR DisplayName;
};

struct PhoneRecordingAppList
{
    UINT Count;
    PhoneRecordingApp *Applications;
};
static_assert(sizeof(PhoneRecordingAppList) == 16, "PhoneRecordingAppList");

struct PhoneAggregateBranding
{
    int Color;
    WCHAR Text[100];
    int Known;
};
static_assert(sizeof(PhoneAggregateBranding) == 208, "PhoneAggregateBranding");

struct IDtmfModeListener : IUnknown
{
    virtual int STDMETHODCALLTYPE IsContinuousDTMFEnabled() = 0;
    virtual int STDMETHODCALLTYPE GetContinuousModeUsed() = 0;
    virtual void STDMETHODCALLTYPE SetContinuousModeUsed(int used) = 0;
};

extern "C"
{
HRESULT STDAPICALLTYPE PhoneAPIInitialize();
HRESULT STDAPICALLTYPE PhoneAPIUninitialize();
HRESULT STDAPICALLTYPE PhoneAddListener(PhoneListenerCallback callback, const int *events, UINT count,
                                        ULONG_PTR context, void **listener);
HRESULT STDAPICALLTYPE PhoneRemoveListener(void *listener);

//
// Calls. A null pointer as the id is not allowed, the id 0 is the call the command makes sense for.
//
HRESULT STDAPICALLTYPE PhoneConference(const DWORD *first, const DWORD *second);
HRESULT STDAPICALLTYPE PhonePrivate(const DWORD *call);
HRESULT STDAPICALLTYPE PhoneGetCallsInConference(const DWORD *conference, void **calls, UINT *count);
HRESULT STDAPICALLTYPE PhoneExplicitCallTransfer(const GUID *line);
HRESULT STDAPICALLTYPE PhoneAddVideo(const DWORD *call);
HRESULT STDAPICALLTYPE PhoneDropVideo(const DWORD *call);
HRESULT STDAPICALLTYPE PhoneAcceptVideo(const DWORD *call);
HRESULT STDAPICALLTYPE PhoneRejectVideo(const DWORD *call);
HRESULT STDAPICALLTYPE PhoneSetLocalVideo(const DWORD *call, int on);
HRESULT STDAPICALLTYPE PhoneSetVideoPaused(const DWORD *call, int paused);
HRESULT STDAPICALLTYPE PhoneAcceptUpgradingRealTimeTextCall(const DWORD *call);
HRESULT STDAPICALLTYPE PhoneUpgradeToRealTimeTextCall(const DWORD *call);
HRESULT STDAPICALLTYPE PhoneDowngradeFromRealTimeTextCall(const DWORD *call);
HRESULT STDAPICALLTYPE PhoneSendRealTimeTextData(const DWORD *call, PCWSTR text);
HRESULT STDAPICALLTYPE PhoneReinitiateCallerIdLookup(const DWORD *call); // gone since 21382
HRESULT STDAPICALLTYPE PhoneGetPreferredCallUpgradeLine(GUID *line);
HRESULT STDAPICALLTYPE PhoneSetPreferredCallUpgradeLine(const GUID *line);
HRESULT STDAPICALLTYPE PhoneInitiateCallUpgrade(const DWORD *call);
HRESULT STDAPICALLTYPE PhoneConfirmNonSeamlessUpgrade(const DWORD *call);
HRESULT STDAPICALLTYPE PhoneCancelNonSeamlessUpgrade(const DWORD *call);

//
// Recording
//
HRESULT STDAPICALLTYPE PhoneStartRecording(const DWORD *call);
HRESULT STDAPICALLTYPE PhonePauseRecording(const DWORD *call);
HRESULT STDAPICALLTYPE PhoneFinishRecording(const DWORD *call);
HRESULT STDAPICALLTYPE PhoneGetRecordingApplications(int *supported, int *chosen, PWSTR preferred, UINT size,
                                                     PhoneRecordingAppList *list);
HRESULT STDAPICALLTYPE PhoneSetRecordingApplication(PCWSTR packageFamilyName);
void STDAPICALLTYPE PhoneFreeRecordingApplicationList(PhoneRecordingAppList *list);

//
// Lines
//
BOOL STDAPICALLTYPE PhoneIsEmergencyNumber(PCWSTR number);
HRESULT STDAPICALLTYPE PhoneExitEmergencyMode();
HRESULT STDAPICALLTYPE PhoneRefreshEcbmState();
HRESULT STDAPICALLTYPE PhoneIsVoiceRoamingRestrictionActive(const GUID *line, int *active);
HRESULT STDAPICALLTYPE PhoneGetCellularApiComponentInfo(const GUID *line, void *info);
HRESULT STDAPICALLTYPE PhoneSetForegroundLine(const GUID *line);
HRESULT STDAPICALLTYPE PhoneGetAggregateBranding(PhoneAggregateBranding *branding);
HRESULT STDAPICALLTYPE PhoneGetBrandingText(const GUID *line, PWSTR text, UINT size);
HRESULT STDAPICALLTYPE PhoneGetNetworkAlert(PWSTR text, UINT size);
HRESULT STDAPICALLTYPE PhoneRefreshCallForwardingState(const GUID *line);
HRESULT STDAPICALLTYPE PhoneModifyCallForwarding(const GUID *line, int on, PCWSTR number, int kind);
HRESULT STDAPICALLTYPE PhoneInitiateRetrievalOfCIDRestrictionSupport(const GUID *line);
HRESULT STDAPICALLTYPE PhoneGetAssistedDialSetting(int *setting);
HRESULT STDAPICALLTYPE PhoneGetAssistedDialNumber(PCWSTR number, int international, PCWSTR operatorNumber,
                                                  PCWSTR reserved, PWSTR result, UINT size);
HRESULT STDAPICALLTYPE PhoneMapIddPrefixToPlus(PCWSTR number, PCWSTR operatorNumber, PCWSTR reserved, PWSTR result,
                                               UINT size);
HRESULT STDAPICALLTYPE PhoneMapPlusToDialingPrefix(PCWSTR number, PCWSTR operatorNumber, PWSTR result, UINT size);
HRESULT STDAPICALLTYPE PhoneGetDeviceRealTimeTextEnabled(int *enabled);
HRESULT STDAPICALLTYPE PhoneGetDeviceRealTimeTextAutomaticEnabled(int *enabled);

//
// Video calling
//
HRESULT STDAPICALLTYPE PhoneGetDeviceSupportsVideoCalling(int *supported);
HRESULT STDAPICALLTYPE PhoneIsVideoCallingEnabled(const GUID *line, int *enabled);
HRESULT STDAPICALLTYPE PhoneIsVideoCallingSwitchActionable(const GUID *line, int *actionable);
HRESULT STDAPICALLTYPE PhoneModifyVideoCallingSetting(const GUID *line, int on);
HRESULT STDAPICALLTYPE PhoneRefreshVideoCallingSetting(const GUID *line);
HRESULT STDAPICALLTYPE PhoneGetVideoCapabilities(PCWSTR number, int *capabilities);
HRESULT STDAPICALLTYPE PhoneGetVideoCapabilitySharingSettings(const GUID *line, int *on, int *second);
HRESULT STDAPICALLTYPE PhoneSetVideoCapabilitySharingSettings(const GUID *line, int on);

//
// Voicemail
//
HRESULT STDAPICALLTYPE PhoneCallVoicemail(const GUID *line);
HRESULT STDAPICALLTYPE PhoneModifyVoicemailAddress(const GUID *line, int overridden, PCWSTR number);
HRESULT STDAPICALLTYPE PhoneGetVoicemailNumberAndOverrideInfo(PCWSTR line, PWSTR number, UINT numberSize, PWSTR own,
                                                              UINT ownSize, int *overridden);
HRESULT STDAPICALLTYPE PhoneActivateVisualVoicemail(const GUID *line);
HRESULT STDAPICALLTYPE PhoneDeactivateVisualVoicemail(const GUID *line);
HRESULT STDAPICALLTYPE PhoneStartVisualVoicemailSync(const GUID *line, ULONG reason);
HRESULT STDAPICALLTYPE PhoneIsVvmSetupComplete(const GUID *line, int *complete);
HRESULT STDAPICALLTYPE PhoneMarkVvmSetupComplete(const GUID *line, int complete);
HRESULT STDAPICALLTYPE PhoneSaveVvmPassword(const GUID *line, PCWSTR password);
HRESULT STDAPICALLTYPE PhoneSupportsLocalVvmConfig(const GUID *line, int *supported);
HRESULT STDAPICALLTYPE PhoneGetVisualVoicemailBranding(const GUID *line, PWSTR text, UINT size);
HRESULT STDAPICALLTYPE PhoneMarkDataAffinityNotificationSeen(const GUID *line);
HRESULT STDAPICALLTYPE PhoneGetProviderLineVvmConnectivityState(const GUID *line, int *state);
HRESULT STDAPICALLTYPE PhoneGetVisualVoicemailAccessor(const GUID *line, IUnknown **accessor);

HRESULT STDAPICALLTYPE DTMFModeListener_CreateInstance(IDtmfModeListener **listener);
HRESULT STDAPICALLTYPE RetrieveSystemNotificationCallbackPayload(PCWSTR id, PWSTR *arguments, void **input,
                                                                 ULONG *count);
}
