/*++

Module Name:

    CallInfoItemUpdate.cpp

Abstract:

    How a call item takes over new state of the phone service and tells its listeners what is
    different: the call record, the line, the service of the line and the possible actions.

Environment:

    User mode, ARM64

--*/

#include "CallInfoItemClass.h"
#include "CallInfoFields.h"
#include "Dialer.h"
#include "Platform.h"
#include "ResourceText.h"

namespace
{
const size_t DisplayNameLength = 80;

bool Differs(PCWSTR first, PCWSTR second)
{
    return wcscmp(first, second) != 0;
}

bool Differs(const FILETIME &first, const FILETIME &second)
{
    return memcmp(&first, &second, sizeof(first)) != 0;
}

bool Differs(const PhoneContactId &first, const PhoneContactId &second)
{
    return memcmp(&first, &second, sizeof(first)) != 0;
}

bool Differs(const GUID &first, const GUID &second)
{
    return memcmp(&first, &second, sizeof(first)) != 0;
}

bool Differs(DWORD first, DWORD second)
{
    return first != second;
}

//
// What the listeners hear for the fields of the record, in this order. Some fields cause several
// changes, some are compared and never told.
//
struct FieldChange
{
    ULONGLONG Fields;
    CallInfoChange Change;
};

const ULONGLONG NameFields = FieldName | FieldNumber | FieldState | FieldBit17 | FieldCallerId | FieldFlags |
                             FieldForwardedFrom | FieldConferenceParticipant;

const FieldChange FieldChanges[] =
{
    { FieldCallId, CallChangedCallId },
    { FieldConference, CallChangedConference },
    { NameFields, CallChangedDisplayName },
    { NameFields, CallChangedNumber },
    { FieldNumberLabel | FieldCallerId, CallChangedNumberLabel },
    { FieldNumberType | FieldCallerId, CallChangedNumberType },
    { FieldState, CallChangedState },
    { FieldEndReason, CallChangedEndReason },
    { FieldPicturePath, CallChangedPicture },
    { FieldRingtonePath, CallChangedRingtone },
    { FieldStartTime, CallChangedStartTime },
    { FieldText1912, CallChangedText1912 },
    { FieldValue3032, CallChangedValue3032 },
    { FieldLine, CallChangedLine },
    { FieldState | FieldLine, CallChangedBrandingText },
    { FieldState | FieldLine, CallChangedBrandingLogo },
    { FieldValue6576, CallChangedReceivedText },
    { FieldFlags, CallChangedFlagBit5 },
    { FieldFlags, CallChangedForwarded },
    { FieldFlags, CallChangedFlagBit7 },
    { FieldTime3004, CallChangedTime3004 },
    { FieldFlags | FieldForwardedFrom, CallChangedForwardedFrom },
    { FieldKind, CallChangedKind },
    { FieldNumberLocation, CallChangedNumberLocation },
    { FieldText416, CallChangedText416 },
    { FieldOriginLocation, CallChangedOriginLocation },
    { FieldOriginDescription, CallChangedOriginDescription },
    { FieldUpgradeState, CallChangedUpgradeState },
    { FieldText3844, CallChangedText3844 },
    { FieldText4100, CallChangedText4100 },
    { FieldAudioCodec, CallChangedAudioCodec },
    { FieldVideoPrecondition, CallChangedVideoPrecondition },
    { FieldVideoQuality, CallChangedVideoQuality },
    { FieldVideoCapability1, CallChangedVideoCapability1 },
    { FieldVideoCapability2, CallChangedVideoCapability2 },
    { FieldVideoCapability4, CallChangedVideoCapability4 },
    { FieldVideoCapability8, CallChangedVideoCapability8 },
    { FieldVideoRequest, CallChangedVideoRequest },
    { FieldVideoRequestResult, CallChangedVideoRequestResult },
    { FieldValue3800, CallChangedValue3800 },
    { FieldValue3804, CallChangedValue3804 },
    { FieldValue3808, CallChangedValue3808 },
    { FieldRecordingState, CallChangedRecordingState },
    { FieldTransfer, CallChangedTransferState },
    { FieldKind, CallChangedKindAgain },
    { FieldValue6584, CallChangedValue6584 },
    { FieldRemotelyHeld, CallChangedRemoteHold },
};

//
// The same for the actions. Two actions that belong together are one change.
//
struct ActionChange
{
    PhoneAction Action;
    PhoneAction Other;
    CallInfoChange Change;
};

const ActionChange ActionChangesBeforeHeadset[] =
{
    { PhoneActionDial, PhoneActionDial, CallChangedDial },
    { PhoneActionAnswer, PhoneActionAnswer, CallChangedAnswer },
    { PhoneActionReject, PhoneActionReject, CallChangedReject },
    { PhoneActionAnswerAndEnd, PhoneActionAnswerAndEnd, CallChangedAnswerAndEnd },
    { PhoneActionEnd, PhoneActionEnd, CallChangedEnd },
    { PhoneActionSpeakerOn, PhoneActionSpeakerOff, CallChangedSpeaker },
    { PhoneActionMute, PhoneActionUnmute, CallChangedMute },
    { PhoneActionHold, PhoneActionResume, CallChangedHold },
    { PhoneActionConference, PhoneActionConference, CallChangedMerge },
    { PhoneActionFlash, PhoneActionFlash, CallChangedFlash },
    { PhoneActionSwap, PhoneActionSwap, CallChangedSwap },
    { PhoneActionPrivate, PhoneActionPrivate, CallChangedPrivate },
    { PhoneActionDropFromConference, PhoneActionDropFromConference, CallChangedDropFromConference },
    { PhoneActionBluetoothOn, PhoneActionBluetoothOff, CallChangedBluetooth },
};

const ActionChange ActionChangesAfterHeadset[] =
{
    { PhoneActionLocalVideoOff, PhoneActionLocalVideoOn, CallChangedLocalVideo },
    { PhoneActionAddVideo, PhoneActionAddVideo, CallChangedAddVideo },
    { PhoneActionDropVideo, PhoneActionDropVideo, CallChangedDropVideo },
    { PhoneActionAcceptVideo, PhoneActionAcceptVideo, CallChangedAcceptVideo },
    { PhoneActionRejectVideo, PhoneActionRejectVideo, CallChangedRejectVideo },
    { PhoneActionPauseVideo, PhoneActionPauseVideo, CallChangedPauseVideo },
    { PhoneActionStartRecording, PhoneActionStartRecording, CallChangedStartRecording },
    { PhoneActionPauseRecording, PhoneActionPauseRecording, CallChangedPauseRecording },
    { PhoneActionTransfer, PhoneActionTransfer, CallChangedTransfer },
    { PhoneActionUpgradeToRealTimeText, PhoneActionUpgradeToRealTimeText, CallChangedUpgradeToRealTimeText },
    { PhoneActionDowngradeFromRealTimeText, PhoneActionDowngradeFromRealTimeText,
      CallChangedDowngradeFromRealTimeText },
};

//
// Lets PhoneUtil write into the room of the text
//
HRESULT WriteDisplayNumber(PCWSTR number, Text *text)
{
    HRESULT hr = GetDisplayNumberWithLeftToRightMarker(number, text->Buffer(), text->Capacity());
    text->ReleaseBuffer();
    return hr;
}
}

ULONGLONG TakeOverCallInfo(PhoneCallInfo *current, const PhoneCallInfo &next, ULONGLONG watchedFields)
{
    ULONGLONG changes = 0;
    auto compare = [&](CallInfoField field, const auto &first, const auto &second)
    {
        if ((watchedFields & field) != 0 && Differs(first, second))
        {
            changes |= field;
        }
    };

    compare(FieldName, current->Name, next.Name);
    compare(FieldNumber, current->Number, next.Number);
    compare(FieldText288, current->Text288, next.Text288);
    compare(FieldText736, current->Text736, next.Text736);
    compare(FieldForwardedFrom, current->ForwardedFrom, next.ForwardedFrom);
    compare(FieldText992, current->Text992, next.Text992);
    compare(FieldText1152, current->Text1152, next.Text1152);
    compare(FieldNumberLabel, current->NumberLabel, next.NumberLabel);
    compare(FieldPicturePath, current->PicturePath, next.PicturePath);
    compare(FieldText1912, current->Text1912, next.Text1912);
    compare(FieldRingtonePath, current->RingtonePath, next.RingtonePath);
    compare(FieldFlags, current->Flags, next.Flags);
    compare(FieldNumberType, static_cast<DWORD>(current->NumberType), static_cast<DWORD>(next.NumberType));
    compare(FieldStartTime, current->StartTime, next.StartTime);
    compare(FieldEndTime, current->EndTime, next.EndTime);
    compare(FieldTime3004, current->Time3004, next.Time3004);
    compare(FieldState, current->State, next.State);
    compare(FieldEndReason, current->EndReason, next.EndReason);
    compare(FieldDirection, current->Direction, next.Direction);
    compare(FieldValue3032, current->Value3032, next.Value3032);
    compare(FieldCallerId, current->CallerId, next.CallerId);
    compare(FieldRecordingState, current->RecordingState, next.RecordingState);
    compare(FieldLine, current->Line, next.Line);
    compare(FieldCallId, current->Id, next.Id);
    compare(FieldConference, current->Conference, next.Conference);
    compare(FieldValue3080, current->Values3076[1], next.Values3076[1]);
    compare(FieldContact, current->Contact, next.Contact);
    compare(FieldKind, current->Kind, next.Kind);
    compare(FieldNumberLocation, current->NumberLocation, next.NumberLocation);
    compare(FieldText416, current->Text416, next.Text416);
    compare(FieldOriginLocation, current->OriginLocation, next.OriginLocation);
    compare(FieldOriginDescription, current->OriginDescription, next.OriginDescription);
    compare(FieldBlockState, current->BlockState, next.BlockState);
    compare(FieldBlockText, current->BlockText, next.BlockText);
    compare(FieldUpgradeState, current->Upgrade, next.Upgrade);
    compare(FieldText3844, current->Text3844, next.Text3844);
    compare(FieldText4100, current->Text4100, next.Text4100);
    compare(FieldAudioCodec, current->AudioCodec, next.AudioCodec);
    compare(FieldVideoPrecondition, current->VideoPreconditions & 1, next.VideoPreconditions & 1);
    compare(FieldVideoQuality, current->VideoQuality, next.VideoQuality);
    compare(FieldVideoCapability1, current->VideoCapabilities & 1, next.VideoCapabilities & 1);
    compare(FieldVideoCapability2, current->VideoCapabilities & 2, next.VideoCapabilities & 2);
    compare(FieldVideoCapability4, current->VideoCapabilities & 4, next.VideoCapabilities & 4);
    compare(FieldVideoCapability8, current->VideoCapabilities & 8, next.VideoCapabilities & 8);
    compare(FieldVideoRequest, current->VideoRequest, next.VideoRequest);
    compare(FieldVideoRequestResult, current->VideoRequestResult, next.VideoRequestResult);
    compare(FieldValue3800, current->Value3800, next.Value3800);
    compare(FieldValue3804, current->Value3804, next.Value3804);
    compare(FieldValue3808, current->Value3808, next.Value3808);
    compare(FieldNetworkConference, current->IsNetworkConference, next.IsNetworkConference);
    compare(FieldTransfer, current->Transfer, next.Transfer);
    compare(FieldKindAgain, current->Kind, next.Kind);
    compare(FieldValue6576, current->Value6576, next.Value6576);
    compare(FieldConferenceParticipant, current->IsConferenceParticipant, next.IsConferenceParticipant);
    compare(FieldRemotelyHeld, current->IsRemotelyHeld, next.IsRemotelyHeld);
    compare(FieldValue6584, current->Value6584, next.Value6584);

    memcpy_s(current, sizeof(*current), &next, sizeof(next));
    return changes;
}

IFACEMETHODIMP CallInfoItem::Update(const PhoneCallInfo *info)
{
    ScopedLock lock(m_lock);

    ULONGLONG changes = TakeOverCallInfo(&m_info, *info, m_watchedFields);
    BOOL waitingChanged = UpdateWaiting();
    BOOL wasNameFromNumber = m_nameFromNumber;
    if (changes != 0)
    {
        //
        // The record is taken over already, so if this fails nobody hears of the changes
        //
        HRESULT hr = BuildDisplayName(*info, &m_displayName, &m_nameFromNumber);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    bool nameSourceChanged = (wasNameFromNumber == FALSE) != (m_nameFromNumber == FALSE);

    if ((changes & (FieldState | FieldLine)) != 0)
    {
        UpdateBranding();
    }

    BOOL dtmfWaitPending = IsConference() ? FALSE : PhoneIsDtmfWaitPending(&info->Id);
    BOOL wasDtmfWaitPending = m_dtmfWaitPending;
    m_dtmfWaitPending = dtmfWaitPending;
    lock.Leave();

    for (const FieldChange &entry : FieldChanges)
    {
        if ((entry.Fields & changes) != 0)
        {
            HRESULT hr = Notify(entry.Change);
            if (FAILED(hr))
            {
                return hr;
            }
        }
    }

    if (waitingChanged)
    {
        HRESULT hr = Notify(CallChangedWaiting);
        if (FAILED(hr))
        {
            return hr;
        }
    }

    if ((changes & FieldLine) != 0)
    {
        HRESULT hr = UpdateLineInfo();
        if (FAILED(hr))
        {
            return hr;
        }
        hr = UpdateServiceInfo();
        if (FAILED(hr))
        {
            return hr;
        }
    }

    if (changes != 0)
    {
        UpdateSystemType(m_service);
        UpdateHoldSupport(m_service);
    }

    if (nameSourceChanged)
    {
        HRESULT hr = Notify(CallChangedNameFromNumber);
        if (FAILED(hr))
        {
            return hr;
        }
    }

    if (wasDtmfWaitPending != dtmfWaitPending)
    {
        HRESULT hr = Notify(CallChangedDtmfWait);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

IFACEMETHODIMP CallInfoItem::UpdateLineInfo()
{
    GUID line = Read(m_info.Line);
    PhoneLineInfo info = {};
    if (line != GUID_NULL)
    {
        HRESULT hr = PhoneGetProviderLineInfo(&line, &info);
        if (FAILED(hr))
        {
            return hr;
        }
    }

    {
        ScopedLock lock(m_lock);
        memcpy_s(&m_line, sizeof(m_line), &info, sizeof(info));
        UpdateBranding();
    }

    for (CallInfoChange change : { CallChangedBrandingText, CallChangedBrandingLogo, CallChangedLineInfo,
                                   CallChangedKindAgain })
    {
        HRESULT hr = Notify(change);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

IFACEMETHODIMP CallInfoItem::UpdateServiceInfo()
{
    GUID line = Read(m_info.Line);
    PhoneLineServiceInfo info = {};
    if (line != GUID_NULL)
    {
        HRESULT hr = PhoneGetProviderLineServiceInfo(&line, &info);
        if (FAILED(hr))
        {
            return hr;
        }
    }

    {
        ScopedLock lock(m_lock);
        memcpy_s(&m_service, sizeof(m_service), &info, sizeof(info));
        UpdateBranding();
    }

    for (CallInfoChange change : { CallChangedBrandingText, CallChangedBrandingLogo })
    {
        HRESULT hr = Notify(change);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    UpdateSystemType(info);
    UpdateHoldSupport(info);
    return S_OK;
}

IFACEMETHODIMP CallInfoItem::UpdateActions()
{
    ScopedLock lock(m_lock);

    int actions[64] = {};
    UINT count = PhoneActionCount;
    PhoneCallId call = GetCallId();
    HRESULT hr = Calling::ReadActions(IsDesktopHost(), call, actions, &count, PhoneGetAvailableActions);
    if (FAILED(hr))
    {
        return hr;
    }

    int previous[PhoneActionCount];
    memcpy(previous, m_actions, sizeof(previous));
    memcpy(m_actions, actions, sizeof(m_actions));

    //
    // If this fails the new actions stay and nobody hears of them
    //
    int headset = 0;
    hr = PhoneGetWiredHeadsetState(&headset);
    if (FAILED(hr))
    {
        return hr;
    }
    bool headsetChanged = headset != m_wiredHeadset;
    m_wiredHeadset = headset;
    lock.Leave();

    auto notify = [&](const ActionChange &entry)
    {
        if (actions[entry.Action] == previous[entry.Action] && actions[entry.Other] == previous[entry.Other])
        {
            return S_OK;
        }
        return Notify(entry.Change);
    };

    for (const ActionChange &entry : ActionChangesBeforeHeadset)
    {
        hr = notify(entry);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (headsetChanged)
    {
        hr = Notify(CallChangedWiredHeadset);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    for (const ActionChange &entry : ActionChangesAfterHeadset)
    {
        hr = notify(entry);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return S_OK;
}

//
// A call that rings while there is another one. Says whether that is different now.
//
BOOL CallInfoItem::UpdateWaiting()
{
    ScopedLock lock(m_lock);

    PhoneCallCounts counts;
    if (FAILED(PhoneGetCallCounts(&counts)))
    {
        return FALSE;
    }
    BOOL wasWaiting = m_waiting;
    m_waiting = m_info.State == CallStateIncoming && counts.Values[7] != 0;
    return wasWaiting != m_waiting;
}

HRESULT CallInfoItem::UpdateBranding()
{
    ScopedLock lock(m_lock);

    int place = m_info.State == CallStateIncoming ? BrandingPlaceIncomingCall : BrandingPlaceCall;
    HRESULT hr = m_branding->Initialize(place, &m_line, &m_service, FALSE);
    if (FAILED(hr))
    {
        return hr;
    }
    PCWSTR text = m_branding->GetText();
    return m_brandingText.Assign(text != nullptr ? text : L"") ? S_OK : E_OUTOFMEMORY;
}

void CallInfoItem::UpdateSystemType(const PhoneLineServiceInfo &service)
{
    BOOL was;
    BOOL is;
    {
        ScopedLock lock(m_lock);
        was = m_systemType6Or8;
        is = service.SystemType == 6 || service.SystemType == 8;
        m_systemType6Or8 = is;
    }
    if (was != is)
    {
        Notify(CallChangedSystemType);
    }
}

void CallInfoItem::UpdateHoldSupport(const PhoneLineServiceInfo &service)
{
    BOOL was;
    BOOL is;
    {
        ScopedLock lock(m_lock);
        was = m_supportsHold;
        is = service.SupportsHold;
        m_supportsHold = is;
    }
    if (was != is)
    {
        Notify(CallChangedHoldSupport);
    }
}

//
// fromNumber may be null
//
HRESULT CallInfoItem::BuildDisplayName(const PhoneCallInfo &info, Text *name, BOOL *fromNumber)
{
    if (!name->Reserve(DisplayNameLength))
    {
        return E_OUTOFMEMORY;
    }

    BOOL isFromNumber = FALSE;
    if (info.IsNetworkConference != 0 || info.CallerId == CallerIdState3)
    {
        Text text;
        HRESULT hr = LoadResourceText(info.IsNetworkConference != 0 ? L"IDS_CONFERENCE_CALLNAME" : L"IDS_IN_CALL",
                                      &text);
        if (FAILED(hr))
        {
            return hr;
        }
        hr = WriteDisplayNumber(text.Get(), name);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    else if (info.Name[0] != L'\0' && wcscmp(info.Name, info.Number) != 0)
    {
        //
        // The original does not look at the result here
        //
        WriteDisplayNumber(info.Name, name);
    }
    else
    {
        HRESULT hr = GetDisplayNameFromCallInformation(nullptr, info.Number, CallerIdFlags(info.CallerId),
                                                       name->Buffer(), name->Capacity());
        name->ReleaseBuffer();
        if (FAILED(hr))
        {
            return hr;
        }
        isFromNumber = TRUE;
    }

    if (fromNumber != nullptr)
    {
        *fromNumber = isFromNumber;
    }
    return S_OK;
}
