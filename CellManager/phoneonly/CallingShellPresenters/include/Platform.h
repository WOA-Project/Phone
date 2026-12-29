/*++

Module Name:

    Platform.h

Abstract:

    What the presenters need from Windows and the shell that is different on desktop. The recovered
    code calls these functions; Platform.cpp does what the phone did where that works, and the
    desktop part where it does not.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>
#include <windows.ui.core.h>

//
// The dispatcher of the thread with the call window. The phone took it from the main view of its shell.
//
HRESULT GetShellDispatcher(ABI::Windows::UI::Core::ICoreDispatcher **dispatcher);
bool IsDesktopHost();

//
// Keys below Software\Microsoft\Phone. The phone's shell could write them.
//
LSTATUS OpenPhoneKey(HKEY root, PCWSTR path, REGSAM access, HKEY *key);
LSTATUS CreatePhoneKey(HKEY root, PCWSTR path, DWORD options, REGSAM access, HKEY *key, DWORD *disposition);
LSTATUS GetPhoneValue(HKEY root, PCWSTR path, PCWSTR name, DWORD flags, DWORD *type, void *data, DWORD *size);

//
// A WNF state that the phone's shell or its drivers published. The arguments are those of
// RtlQueryWnfStateData, RtlSubscribeWnfStateChangeNotification and
// RtlUnsubscribeWnfNotificationWaitForCompletion.
//
typedef NTSTATUS(NTAPI *ShellStateCallback)(ULONGLONG state, ULONG stamp, const GUID *type, void *context,
                                            const void *data, ULONG size);
NTSTATUS QueryShellState(ULONG *stamp, ULONGLONG state, ShellStateCallback callback, void *context, const GUID *type);
NTSTATUS SubscribeShellState(void **subscription, ULONGLONG state, ULONG stamp, ShellStateCallback callback,
                             void *context, const GUID *type, ULONG options, ULONG unknown);
NTSTATUS UnsubscribeShellState(void *subscription);

//
// Classes of audioses.dll that the original made through its DllGetClassObject.
//
HRESULT CreateAudioClass(REFCLSID classId, REFIID iid, void **object);
