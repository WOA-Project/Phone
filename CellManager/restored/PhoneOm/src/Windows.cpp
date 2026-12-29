/*++

Module Name:

    Windows.cpp

Abstract:

    The functions that the PhoneOm.dll of Windows still has are passed on to it. None of them has
    more than eight parameters or one that is a floating point number, so all go through in the
    same registers, whatever they mean.

Environment:

    User mode, ARM64

--*/

#include "Client.h"

FARPROC FindWindowsFunction(PCSTR name)
{
    //
    // With the full path, because this module has the same name
    //
    static const HMODULE module = [] {
        WCHAR path[MAX_PATH];
        const WCHAR file[] = L"\\PhoneOm.dll";
        const UINT length = GetSystemDirectoryW(path, ARRAYSIZE(path) - ARRAYSIZE(file));
        return ((length != 0) && (wcscpy_s(path + length, ARRAYSIZE(path) - length, file) == 0))
                   ? LoadLibraryExW(path, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH)
                   : nullptr;
    }();
    return (module != nullptr) ? GetProcAddress(module, name) : nullptr;
}

#define PASS_ON(name)                                                                                                  \
    extern "C" ULONG_PTR Pass##name(ULONG_PTR a, ULONG_PTR b, ULONG_PTR c, ULONG_PTR d, ULONG_PTR e, ULONG_PTR f,      \
                                    ULONG_PTR g, ULONG_PTR h)                                                          \
    {                                                                                                                  \
        static const auto function = WindowsFunction<decltype(&Pass##name)>(#name);                                    \
        return (function != nullptr) ? function(a, b, c, d, e, f, g, h)                                                \
                                     : static_cast<ULONG_PTR>(HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND));               \
    }

PASS_ON(CreatePhoneRpcClient)
PASS_ON(DllGetActivationFactory)
PASS_ON(DllGetClassObject)
PASS_ON(GetBluetoothHandsFreeLineInfo)
PASS_ON(IsCallOriginManagerSupported)
PASS_ON(PhoneAcceptIncoming)
PASS_ON(PhoneAcceptIncomingEx)
PASS_ON(PhoneCallCapabilityAccessCheck)
PASS_ON(PhoneCheckLineOwnership)
PASS_ON(PhoneClearIdleCallsFromController)
PASS_ON(PhoneDial)
PASS_ON(PhoneDropAccept)
PASS_ON(PhoneDropAcceptEx)
PASS_ON(PhoneEnableBluetoothHandsFree)
PASS_ON(PhoneEnd)
PASS_ON(PhoneEndEx)
PASS_ON(PhoneExecutePendingDtmfWait)
PASS_ON(PhoneFlash)
PASS_ON(PhoneFormatPhoneNumber)
PASS_ON(PhoneFreeCallInfo)
PASS_ON(PhoneGetActiveAppByType)
PASS_ON(PhoneGetActiveSpamFilterApp)
PASS_ON(PhoneGetAllCallsForDeviceId)
PASS_ON(PhoneGetAppListByType)
PASS_ON(PhoneGetAvailableActions)
PASS_ON(PhoneGetBlockPrivateNumbersSetting)
PASS_ON(PhoneGetBlockUnknownNumbersSetting)
PASS_ON(PhoneGetBluetoothHandsFreeState)
PASS_ON(PhoneGetCallCounts)
PASS_ON(PhoneGetCallInfo)
PASS_ON(PhoneGetCallState)
PASS_ON(PhoneGetContactPictureHandle)
PASS_ON(PhoneGetDefaultOutgoingLine)
PASS_ON(PhoneGetElapsedTime)
PASS_ON(PhoneGetLinePublicInfo)
PASS_ON(PhoneGetLinePublicSettings)
PASS_ON(PhoneGetLines)
PASS_ON(PhoneGetLinesEx)
PASS_ON(PhoneGetMute)
PASS_ON(PhoneGetProviderLineInfo)
PASS_ON(PhoneGetProviderLineLockInfo)
PASS_ON(PhoneGetProviderLineServiceInfo)
PASS_ON(PhoneGetSpeaker)
PASS_ON(PhoneGetState)
PASS_ON(PhoneGetWiredHeadsetState)
PASS_ON(PhoneHandleAppUninstallByType)
PASS_ON(PhoneIsActionAvailable)
PASS_ON(PhoneIsDtmfWaitPending)
PASS_ON(PhoneIsImmediateDialString)
PASS_ON(PhoneIsPhoneNumberInBlockList)
PASS_ON(PhoneModifyCallerIdSetting)
PASS_ON(PhoneNotificationHelper_CreateInstance)
PASS_ON(PhonePublicDial)
PASS_ON(PhoneRejectIncoming)
PASS_ON(PhoneRejectIncomingEx)
PASS_ON(PhoneRejectIncomingForTextReply)
PASS_ON(PhoneSendDTMF)
PASS_ON(PhoneSendDTMFStart)
PASS_ON(PhoneSendDTMFStop)
PASS_ON(PhoneSetActiveAppByType)
PASS_ON(PhoneSetActiveSpamFilterApp)
PASS_ON(PhoneSetBlockPrivateNumbersSetting)
PASS_ON(PhoneSetBlockUnknownNumbersSetting)
PASS_ON(PhoneSetBluetoothHfpCallAudioTransfer)
PASS_ON(PhoneSetCallOriginInfo)
PASS_ON(PhoneSetCallerAsActiveAppByType)
PASS_ON(PhoneSetFilterAppBlockList)
PASS_ON(PhoneSetHold)
PASS_ON(PhoneSetHoldEx)
PASS_ON(PhoneSetMute)
PASS_ON(PhoneSetReminderInfo)
PASS_ON(PhoneSetSpeaker)
PASS_ON(PhoneSpamFilteringEnabled)
PASS_ON(PhoneSwap)
PASS_ON(PhoneSwapEx)
PASS_ON(PhoneWaitForAPIReady)
PASS_ON(ShouldPlayCallWaitingTone)

//
// The threads of a listener can still be here.
//
extern "C" HRESULT PassDllCanUnloadNow()
{
    return S_FALSE;
}
