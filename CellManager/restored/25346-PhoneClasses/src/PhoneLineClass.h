/*++

Module Name:

    PhoneLineClass.h

Abstract:

    What newer versions of Windows left out of Windows.ApplicationModel.Calls.PhoneLine:

    - PhoneVoicemail.DialVoicemailAsync, last observed working in 25300
    - PhoneLine.CellularDetails and PhoneLineConfiguration.IsVideoCallingEnabled, last in 29639

    The interfaces are those of the Windows SDK. The EWDK this is built with does not have them.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <inspectable.h>
#include <windows.foundation.h>

enum PhoneSimState : int
{
    SimUnknown,
    SimPinNotRequired,
    SimPinUnlocked,
    SimPinLocked,
    SimPukLocked,
    SimNotInserted,
    SimInvalid,
    SimDisabled
};

enum OperatorTextLocation : int
{
    OperatorTextDefault,
    OperatorTextTile,
    OperatorTextDialer,
    OperatorTextInCallUI
};

MIDL_INTERFACE("192601D5-147C-4769-B673-98A5EC8426CB")
IPhoneLineCellularDetails : public IInspectable
{
public:
    virtual HRESULT STDMETHODCALLTYPE get_SimState(PhoneSimState *state) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_SimSlotIndex(int *slot) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsModemOn(boolean *on) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RegistrationRejectCode(int *code) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetNetworkOperatorDisplayText(OperatorTextLocation location, HSTRING *text) = 0;
};

MIDL_INTERFACE("F38B5F23-CEB0-404F-BCF2-BA9F697D8ADF")
IPhoneLineStatics : public IInspectable
{
public:
    virtual HRESULT STDMETHODCALLTYPE FromIdAsync(GUID id, IInspectable **operation) = 0;
};

//
// Places in the method tables: 0 to 5 belong to IInspectable.
//
const UINT SlotFromIdAsync = 6;             // IPhoneLineStatics
const UINT SlotGetResults = 8;              // IAsyncOperation
const UINT SlotLineId = 8;                  // IPhoneLine
const UINT SlotLineVoicemail = 12;          //
const UINT SlotLineCellularDetails = 14;    //
const UINT SlotLineConfiguration = 19;      //
const UINT SlotDialVoicemailAsync = 9;      // IPhoneVoicemail
const UINT SlotIsVideoCallingEnabled = 6;   // IPhoneLineConfiguration

HRESULT RestoreFactory(IUnknown *factory);
HRESULT RestoreLine(IUnknown *line);

HRESULT CreateCellularDetails(const GUID& line, IInspectable **details);
HRESULT CreateVoicemailCall(const GUID& line, ABI::Windows::Foundation::IAsyncAction **action);
