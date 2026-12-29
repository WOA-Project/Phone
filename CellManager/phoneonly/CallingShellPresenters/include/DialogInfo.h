/*++

Module Name:

    DialogInfo.h

Abstract:

    The dialogs of the call window, shown as a notification of the system
    (CallingPresenterSystemDialogAdapter)

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>
#include "Text.h"

//
// 180019a78, 600 bytes in the original. Names with a number are fields that no dialog of the
// controller fills; the number is the offset.
//
struct DialogInfo
{
    Text Title;                     // 0x000
    Text Body;                      // 0x020
    Text Text40;                    // 0x040
    Text Text60;                    // 0x060
    DWORD Value80 = 0;              // 0x080
    TextList List88;                // 0x088, a vector
    DWORD ValueA0 = MAXDWORD;       // 0x0a0
    DWORD ValuesA4[4] = {};         // 0x0a4
    Text TextB8;                    // 0x0b8
    Text TextD8;                    // 0x0d8
    DWORD ValueF8 = MAXDWORD;       // 0x0f8
    DWORD ValueFC = 0;              // 0x0fc
    Text Text100;                   // 0x100
    Text Text120;                   // 0x120
    DWORD Value140 = MAXDWORD;      // 0x140
    DWORD Value144 = 0;             // 0x144
    TextList Buttons;               // 0x148, a vector
    Text Text160;                   // 0x160
    Text Text180;                   // 0x180
    Text Text1A0;                   // 0x1a0
    Text Text1C0;                   // 0x1c0
    Text Sound;                     // 0x1e0, ms-winsoundevent:...
    Text Text200;                   // 0x200
    Text Text220;                   // 0x220
    DWORD Timeout = 0;              // 0x240, milliseconds, 0: stays
    DWORD Value244 = 0;             // 0x244
    ULONGLONG Value248 = 0;         // 0x248
    ULONGLONG Value250 = 0;         // 0x250
};

struct DialogResult
{
    DWORD Reason = 3;               // 0x00
    DWORD Button = MAXDWORD;        // 0x04
    DWORD Value8 = 0;               // 0x08
    DWORD ValueC = MAXDWORD;        // 0x0c
    Text Text10;                    // 0x10
    Text Text30;                    // 0x30
    DWORD Value50 = MAXDWORD;       // 0x50
    DWORD Values54[2] = {};         // 0x54
};

//
// Object 180059008, table 18007b920
//
struct __declspec(uuid("367626d0-4ad1-4b08-b3c0-6ca5c97c3133")) __declspec(novtable) ISystemDialog : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Initialize(DWORD kind, const DialogInfo *info) = 0;       //  3  180053b30
    virtual HRESULT STDMETHODCALLTYPE Show() = 0;                                               //  4  180053e70
    virtual HRESULT STDMETHODCALLTYPE ShowAndWait(DialogResult *result) = 0;                    //  5  1800546f0
    virtual HRESULT STDMETHODCALLTYPE GetClosedEvent(HANDLE *event) = 0;                        //  6  180054790
    virtual HRESULT STDMETHODCALLTYPE GetResult(DialogResult *result) = 0;                      //  7  1800547a0
    virtual HRESULT STDMETHODCALLTYPE Close() = 0;                                              //  8  180054950
};

HRESULT CreateSystemDialog(ISystemDialog **dialog);                                             // 180053818
