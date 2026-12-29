/*++

Module Name:

    ListenerIds.h

Abstract:

    The ids of the interfaces through which the phone, a call and a timer call their listeners. The
    call monitor, the ringtone manager and the boot delay notifier answer to them.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <guiddef.h>

inline constexpr GUID IID_PhoneNotificationSink = {
    0x004c5096, 0xf0e3, 0x2c62, {0x16, 0x4a, 0x73, 0xff, 0x6f, 0x58, 0xef, 0x67}};

inline constexpr GUID IID_CallInfoItemListener = {
    0xea7c060c, 0x25d2, 0x476d, {0x99, 0x70, 0xe7, 0x4e, 0xe7, 0x28, 0x3a, 0x20}};

inline constexpr GUID IID_OneShotTimerEvents = {
    0x03d89e50, 0x4c2e, 0x49ae, {0xa2, 0x12, 0x06, 0x94, 0xe4, 0xa6, 0xa0, 0xe5}};
