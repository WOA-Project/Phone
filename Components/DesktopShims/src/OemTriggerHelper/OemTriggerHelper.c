/*++

Module Name:

    OemTriggerHelper.c

Abstract:

    Desktop stand-in for the phone's OemTriggerHelper.dll.

    apperso needs this module to start: the ARM32 original imports it, the ARM64 build loads it
    before it registers for temporary SIM unlock expiration. Desktop Windows has no device
    manufacturer trigger broker, so there is nothing to raise. apperso ignores the result.

Environment:

    User mode, ARM and ARM64. Built without the C runtime

--*/

#define E_NOTIMPL 0x80004001UL

unsigned long __stdcall
RaiseDeviceManufacturerNotificationTrigger(const unsigned short *TriggerId)
{
    (void)TriggerId;

    return E_NOTIMPL;
}
