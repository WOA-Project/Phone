/*++

Module Name:

    CallInfoFields.h

Abstract:

    The fields of a call record that CallInfoItem compares, one bit each.

Environment:

    User mode, ARM64

--*/

#pragma once
#include "PhoneApi.h"

enum CallInfoField : ULONGLONG
{
    FieldName = 1ull << 0,
    FieldNumber = 1ull << 1,
    FieldText288 = 1ull << 2,
    FieldText736 = 1ull << 3,
    FieldText992 = 1ull << 4,
    FieldText1152 = 1ull << 5,
    FieldNumberLabel = 1ull << 6,
    FieldText1912 = 1ull << 7,
    FieldContact = 1ull << 9,
    FieldNumberType = 1ull << 10,
    FieldStartTime = 1ull << 11,
    FieldEndTime = 1ull << 12,
    FieldTime3004 = 1ull << 13,
    FieldState = 1ull << 14,
    FieldEndReason = 1ull << 15,
    FieldDirection = 1ull << 16,
    FieldBit17 = 1ull << 17,        // in the table of changes, but nothing sets it
    FieldValue3032 = 1ull << 18,
    FieldCallerId = 1ull << 19,
    FieldRecordingState = 1ull << 20,
    FieldLine = 1ull << 21,
    FieldCallId = 1ull << 22,
    FieldConference = 1ull << 23,
    FieldKind = 1ull << 24,
    FieldValue3080 = 1ull << 25,
    FieldPicturePath = 1ull << 26,
    FieldFlags = 1ull << 27,
    FieldForwardedFrom = 1ull << 28,
    FieldNumberLocation = 1ull << 29,
    FieldText416 = 1ull << 30,
    FieldBlockText = 1ull << 31,
    FieldUpgradeState = 1ull << 32,
    FieldText3844 = 1ull << 33,
    FieldText4100 = 1ull << 34,
    FieldAudioCodec = 1ull << 35,
    FieldOriginLocation = 1ull << 36,
    FieldVideoQuality = 1ull << 37,
    FieldVideoCapability1 = 1ull << 38,
    FieldVideoCapability2 = 1ull << 39,
    FieldVideoCapability4 = 1ull << 40,
    FieldVideoRequest = 1ull << 41,
    FieldVideoRequestResult = 1ull << 42,
    FieldValue3800 = 1ull << 43,
    FieldValue3804 = 1ull << 44,
    FieldValue3808 = 1ull << 45,
    FieldVideoPrecondition = 1ull << 46,
    FieldVideoCapability8 = 1ull << 47,
    FieldRingtonePath = 1ull << 48,
    FieldOriginDescription = 1ull << 49,
    FieldBlockState = 1ull << 50,
    FieldNetworkConference = 1ull << 51,
    FieldTransfer = 1ull << 52,
    FieldKindAgain = 1ull << 53,
    FieldValue6576 = 1ull << 54,
    FieldConferenceParticipant = 1ull << 55,
    FieldRemotelyHeld = 1ull << 56,
    FieldValue6584 = 1ull << 57,
};

//
// All but the four texts nobody shows
//
const ULONGLONG DefaultWatchedFields =
    ~static_cast<ULONGLONG>(FieldText288 | FieldText736 | FieldText992 | FieldText1152);

//
// 180072778: compares the watched fields, says which are different and copies the whole record
//
ULONGLONG TakeOverCallInfo(PhoneCallInfo *current, const PhoneCallInfo &next, ULONGLONG watchedFields);
