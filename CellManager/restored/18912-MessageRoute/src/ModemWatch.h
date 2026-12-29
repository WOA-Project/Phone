/*++

Module Name:

    ModemWatch.h

Abstract:

    Cell Manager may find out that a modem belongs to a phone after the SMS router asked about it. The router only asks when a
    modem arrives, so for those modems it is told once more that they went and came.

Environment:

    User mode, ARM64. Runs inside the SMS router service

--*/

#pragma once

#include <windows.h>
#include <set>

//
// L2_NOTIFICATION_DATA
//
struct WwanNotification
{
    DWORD Source;
    DWORD Code;
    GUID InterfaceId;
    DWORD DataSize;
    void *Data;
};

using WwanNotificationCallback = VOID(WINAPI *)(WwanNotification *notification, void *context);

struct GuidLess
{
    bool operator()(const GUID& a, const GUID& b) const { return memcmp(&a, &b, sizeof(a)) < 0; }
};

class ModemWatch
{
public:
    //
    // Without Cell Manager there is nothing to watch, and nothing happens.
    //
    void Start(WwanNotificationCallback callback, void *context);

    //
    // The callback is not called any more when this returns. The caller must not hold a lock that the callback needs.
    //
    void Stop();

    void Add(const GUID& interfaceId);
    bool Remove(const GUID& interfaceId); // true if it was on the list

private:
    static VOID CALLBACK OnChange(PTP_CALLBACK_INSTANCE, void *context, PTP_WAIT, TP_WAIT_RESULT);
    bool Arm();
    void Tell();

    SRWLOCK m_lock = SRWLOCK_INIT;
    std::set<GUID, GuidLess> m_waiting;
    WwanNotificationCallback m_callback = nullptr;
    void *m_context = nullptr;
    HKEY m_key = nullptr;
    HANDLE m_changed = nullptr;
    PTP_WAIT m_wait = nullptr;
};
