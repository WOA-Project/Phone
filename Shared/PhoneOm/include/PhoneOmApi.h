/*++

Module Name:

    PhoneOmApi.h

Abstract:

    The exported functions, as PhoneOm.dll of build 19564 has them. PhoneOm.def lists the names.

Environment:

    User mode, ARM64

--*/

#pragma once

#include <windows.h>
#include <objbase.h>

struct PhoneNotifyData
{
    DWORD Event;
    GUID Line;
    DWORD Value;
};

typedef int(CALLBACK *ListenerCallback)(void *listener,
                                        ULONG_PTR context,
                                        const PhoneNotifyData *data);

struct RecordingApplicationEntry
{
    LPWSTR Family, Name;
};

struct RecordingApplicationList
{
    DWORD Count;
    RecordingApplicationEntry *Entries;
};

struct AggregateBranding
{
    int Color;
    WCHAR Text[100];
    int Known;
};

static_assert(sizeof(PhoneNotifyData) == 24 && sizeof(AggregateBranding) == 208 &&
                  sizeof(RecordingApplicationList) == 16,
              "layout");

struct PhoneNotificationSink : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    OnPhoneChange(const PhoneNotifyData *data) = 0;
};

struct PhoneNotificationHelper : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    Advise(int event) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    Unadvise(int event) = 0;
    virtual void STDMETHODCALLTYPE
    Shutdown() = 0;
};

struct DTMFModeListener : IUnknown
{
    virtual int STDMETHODCALLTYPE
    IsContinuousDTMFEnabled() = 0;
    virtual int STDMETHODCALLTYPE
    GetContinuousModeUsed() = 0;
    virtual void STDMETHODCALLTYPE
    SetContinuousModeUsed(int used) = 0;
};

extern "C"
{
HRESULT STDAPICALLTYPE
PhoneAPIInitialize();

HRESULT STDAPICALLTYPE
PhoneAPIUninitialize();

HRESULT STDAPICALLTYPE
PhoneGetLines(GUID **lines,
              UINT *count);

HRESULT STDAPICALLTYPE
PhoneIsVoiceRoamingRestrictionActive(const GUID *line,
                                     int *active);

HRESULT STDAPICALLTYPE
PhoneIsPhoneNumberInBlockList(const WCHAR *number,
                              int *blocked);

HRESULT STDAPICALLTYPE
PhoneSimGetPin2(void *async,
                const GUID *line,
                BOOL ask,
                WCHAR *pin2,
                UINT size);

HRESULT STDAPICALLTYPE
PhoneSimNotifyPin2Available(const GUID *line,
                            UINT request,
                            const WCHAR *pin2);

HRESULT STDAPICALLTYPE
PhoneGetLinesEx(DWORD capabilities,
                GUID **lines,
                UINT *count);

HRESULT STDAPICALLTYPE
PhoneGetDefaultOutgoingLine(GUID *line);

HRESULT STDAPICALLTYPE
PhoneGetProviderLineLockInfo(const GUID *line,
                             void *info);

HRESULT STDAPICALLTYPE
PhoneGetCellularApiComponentInfo(const GUID *line,
                                 void *info);

HRESULT STDAPICALLTYPE
PhoneModifyCallerIdSetting(const GUID *line,
                           int setting);

HRESULT STDAPICALLTYPE
PhoneGetAppListByType(int type,
                      void **apps,
                      UINT *count);

HRESULT STDAPICALLTYPE
PhoneGetActiveAppByType(int type,
                        void *app);

HRESULT STDAPICALLTYPE
PhoneSetActiveAppByType(int type,
                        const void *app);

HRESULT STDAPICALLTYPE
PhoneGetActiveSpamFilterApp(int *type,
                            void *app);

HRESULT STDAPICALLTYPE
PhoneSetActiveSpamFilterApp(int type,
                            const void *app);

HRESULT STDAPICALLTYPE
PhoneAddListener(ListenerCallback callback,
                 const int *events,
                 UINT count,
                 ULONG_PTR context,
                 void **listener);

HRESULT STDAPICALLTYPE
PhoneRemoveListener(void *listener);

HRESULT STDAPICALLTYPE
PhoneNotificationHelper_CreateInstance(void *sink,
                                       void **helper);

HRESULT STDAPICALLTYPE
DTMFModeListener_CreateInstance(DTMFModeListener **listener);

HRESULT STDAPICALLTYPE
PhoneGetProviderLineInfo(const GUID *line,
                         void *info);

HRESULT STDAPICALLTYPE
PhoneGetProviderLineServiceInfo(const GUID *line,
                                void *info);

HRESULT STDAPICALLTYPE
PhoneGetCallCounts(void *counts);

HRESULT STDAPICALLTYPE
PhoneRefreshCallForwardingState(const GUID *line);

HRESULT STDAPICALLTYPE
PhoneModifyCallForwarding(const GUID *line,
                          int on,
                          const WCHAR *number,
                          int kind);

HRESULT STDAPICALLTYPE
PhoneInitiateRetrievalOfCIDRestrictionSupport(const GUID *line);

HRESULT STDAPICALLTYPE
PhoneGetVoicemailNumberAndOverrideInfo(const WCHAR *line,
                                       WCHAR *number,
                                       UINT numberSize,
                                       WCHAR *own,
                                       UINT ownSize,
                                       int *overridden);

HRESULT STDAPICALLTYPE
PhoneModifyVoicemailAddress(const GUID *line,
                            int overridden,
                            const WCHAR *number);

HRESULT STDAPICALLTYPE
PhoneCallVoicemail(const GUID *line);

HRESULT STDAPICALLTYPE
PhoneSupportsLocalVvmConfig(const GUID *line,
                            int *supported);

HRESULT STDAPICALLTYPE
PhoneIsVvmSetupComplete(const GUID *line,
                        int *complete);

HRESULT STDAPICALLTYPE
PhoneMarkVvmSetupComplete(const GUID *line,
                          int complete);

HRESULT STDAPICALLTYPE
PhoneActivateVisualVoicemail(const GUID *line);

HRESULT STDAPICALLTYPE
PhoneDeactivateVisualVoicemail(const GUID *line);

HRESULT STDAPICALLTYPE
PhoneGetVisualVoicemailBranding(const GUID *line,
                                WCHAR *text,
                                UINT size);

HRESULT STDAPICALLTYPE
PhoneStartVisualVoicemailSync(const GUID *line,
                              ULONG reason);

HRESULT STDAPICALLTYPE
PhoneMarkDataAffinityNotificationSeen(const GUID *line);

HRESULT STDAPICALLTYPE
PhoneSaveVvmPassword(const GUID *line,
                     const WCHAR *password);

HRESULT STDAPICALLTYPE
PhoneGetProviderLineVvmConnectivityState(const GUID *line,
                                         int *state);

HRESULT STDAPICALLTYPE
PhoneGetVisualVoicemailAccessor(const GUID *line,
                                IUnknown **accessor);

HRESULT STDAPICALLTYPE
PhoneRefreshVideoCallingSetting(const GUID *line);

HRESULT STDAPICALLTYPE
PhoneModifyVideoCallingSetting(const GUID *line,
                               int on);

HRESULT STDAPICALLTYPE
PhoneIsVideoCallingEnabled(const GUID *line,
                           int *enabled);

HRESULT STDAPICALLTYPE
PhoneIsVideoCallingSwitchActionable(const GUID *line,
                                    int *actionable);

HRESULT STDAPICALLTYPE
PhoneGetVideoCapabilitySharingSettings(const GUID *line,
                                       int *on,
                                       int *second);

HRESULT STDAPICALLTYPE
PhoneSetVideoCapabilitySharingSettings(const GUID *line,
                                       int on);

HRESULT STDAPICALLTYPE
PhoneGetVideoCapabilities(const WCHAR *number,
                          int *capabilities);

HRESULT STDAPICALLTYPE
PhoneGetDeviceSupportsVideoCalling(int *supported);

HRESULT STDAPICALLTYPE
PhoneAddVideo(const int *call);

HRESULT STDAPICALLTYPE
PhoneDropVideo(const int *call);

HRESULT STDAPICALLTYPE
PhoneAcceptVideo(const int *call);

HRESULT STDAPICALLTYPE
PhoneRejectVideo(const int *call);

HRESULT STDAPICALLTYPE
PhoneSetLocalVideo(const int *call,
                   int on);

HRESULT STDAPICALLTYPE
PhoneSetVideoPaused(const int *call,
                    int paused);

HRESULT STDAPICALLTYPE
PhoneGetPreferredCallUpgradeLine(GUID *line);

HRESULT STDAPICALLTYPE
PhoneSetPreferredCallUpgradeLine(const GUID *line);

HRESULT STDAPICALLTYPE
PhoneInitiateCallUpgrade(const int *call);

HRESULT STDAPICALLTYPE
PhoneConfirmNonSeamlessUpgrade(const int *call);

HRESULT STDAPICALLTYPE
PhoneCancelNonSeamlessUpgrade(const int *call);

HRESULT STDAPICALLTYPE
PhoneAcceptUpgradingRealTimeTextCall(const int *call);

HRESULT STDAPICALLTYPE
PhoneUpgradeToRealTimeTextCall(const int *call);

HRESULT STDAPICALLTYPE
PhoneDowngradeFromRealTimeTextCall(const int *call);

HRESULT STDAPICALLTYPE
PhoneSendRealTimeTextData(const int *call,
                          const WCHAR *text);

HRESULT STDAPICALLTYPE
PhoneGetDeviceRealTimeTextEnabled(int *enabled);

HRESULT STDAPICALLTYPE
PhoneGetDeviceRealTimeTextAutomaticEnabled(int *enabled);

HRESULT STDAPICALLTYPE
PhoneExplicitCallTransfer(const GUID *line);

HRESULT STDAPICALLTYPE
PhoneReinitiateCallerIdLookup(const int *call);

HRESULT STDAPICALLTYPE
PhoneGetCallInfo(const int *id,
                 void *info);

HRESULT STDAPICALLTYPE
PhoneGetState(void **calls,
              UINT *count,
              void *counts);

void STDAPICALLTYPE
PhoneFreeCallInfo(void *calls,
                  UINT);

HRESULT STDAPICALLTYPE
PhoneGetAvailableActions(const int *id,
                         int *actions,
                         UINT *count);

HRESULT STDAPICALLTYPE
PhoneEnd(const int *call);

HRESULT STDAPICALLTYPE
PhoneRejectIncoming(const int *call);

HRESULT STDAPICALLTYPE
PhoneSetHold(const int *call,
             BOOL hold);

HRESULT STDAPICALLTYPE
PhoneSwap(const int *active,
          const int *held);

HRESULT STDAPICALLTYPE
PhoneFlash(const int *call);

HRESULT STDAPICALLTYPE
PhoneSetMute(BOOL on);

HRESULT STDAPICALLTYPE
PhoneSetSpeaker(BOOL on);

HRESULT STDAPICALLTYPE
PhoneEnableBluetoothHandsFree(BOOL on);

HRESULT STDAPICALLTYPE
PhoneGetBluetoothHandsFreeState(int *state);

HRESULT STDAPICALLTYPE
PhoneGetWiredHeadsetState(int *state);

HRESULT STDAPICALLTYPE
PhoneSendDTMF(const int *call,
              UINT_PTR tone,
              UINT_PTR length);

HRESULT STDAPICALLTYPE
PhoneSendDTMFStart(const int *call,
                   UINT_PTR tone,
                   UINT_PTR option);

HRESULT STDAPICALLTYPE
PhoneSendDTMFStop(const int *call,
                  UINT_PTR tone);

HRESULT STDAPICALLTYPE
PhoneExecutePendingDtmfWait(BOOL send);

HRESULT STDAPICALLTYPE
PhoneWaitForAPIReady(DWORD milliseconds);

BOOL STDAPICALLTYPE
PhoneIsDtmfWaitPending(const int *call);

BOOL STDAPICALLTYPE
PhoneIsEmergencyNumber(const WCHAR *number);

BOOL STDAPICALLTYPE
ShouldPlayCallWaitingTone(void *a);

HRESULT STDAPICALLTYPE
PhoneAcceptIncomingEx(const void *parameters);

HRESULT STDAPICALLTYPE
PhoneDropAcceptEx(const void *parameters);

HRESULT STDAPICALLTYPE
PhoneConference(const int *active,
                const int *held);

HRESULT STDAPICALLTYPE
PhonePrivate(const int *call);

HRESULT STDAPICALLTYPE
PhoneGetCallsInConference(const int *conference,
                          void **calls,
                          UINT *count);

HRESULT STDAPICALLTYPE
PhoneStartRecording(const int *call);

HRESULT STDAPICALLTYPE
PhonePauseRecording(const int *call);

HRESULT STDAPICALLTYPE
PhoneFinishRecording(const int *call);

void STDAPICALLTYPE
PhoneFreeRecordingApplicationList(RecordingApplicationList *list);

HRESULT STDAPICALLTYPE
PhoneGetRecordingApplications(int *supported,
                              int *chosen,
                              WCHAR *preferred,
                              UINT size,
                              RecordingApplicationList *list);

HRESULT STDAPICALLTYPE
PhoneSetRecordingApplication(const WCHAR *family);

HRESULT STDAPICALLTYPE
PhoneGetAssistedDialSetting(int *setting);

HRESULT STDAPICALLTYPE
PhoneGetAssistedDialNumber(const WCHAR *number,
                           int international,
                           const WCHAR *operatorNumber,
                           const WCHAR *reserved,
                           WCHAR *result,
                           UINT size);

HRESULT STDAPICALLTYPE
PhoneMapIddPrefixToPlus(const WCHAR *number,
                        const WCHAR *operatorNumber,
                        const WCHAR *reserved,
                        WCHAR *result,
                        UINT size);

HRESULT STDAPICALLTYPE
PhoneMapPlusToDialingPrefix(const WCHAR *number,
                            const WCHAR *operatorNumber,
                            WCHAR *result,
                            UINT size);

HRESULT STDAPICALLTYPE
PhoneGetBrandingText(const GUID *line,
                     WCHAR *text,
                     UINT size);

HRESULT STDAPICALLTYPE
PhoneSetForegroundLine(const GUID *line);

HRESULT STDAPICALLTYPE
PhoneGetAggregateBranding(AggregateBranding *branding);

HRESULT STDAPICALLTYPE
PhoneGetNetworkAlert(WCHAR *text,
                     UINT size);

HRESULT STDAPICALLTYPE
PhoneExitEmergencyMode(const GUID *line);

HRESULT STDAPICALLTYPE
PhoneRefreshEcbmState();

HRESULT STDAPICALLTYPE
PhoneLineAddCapabilities(int capabilities,
                         const GUID *line);

HRESULT STDAPICALLTYPE
PhoneLineRemoveCapabilities(int capabilities,
                            const GUID *line);

HRESULT STDAPICALLTYPE
RetrieveSystemNotificationCallbackPayload(const WCHAR *id,
                                          LPWSTR *arguments,
                                          void **input,
                                          ULONG *count);
} // extern "C"
