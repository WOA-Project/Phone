/*++

Module Name:

    RemindMePresenter.h

Abstract:

    The list of times for a reminder to call back ("Remind me")

Environment:

    User mode, ARM64

--*/

#pragma once
#include "Controller.h"
#include "ListPicker.h"

//
// Object 180016e38, table 1800792d0; IPickerPage is table 180079320. The interface id is the one of
// ITextReplyPresenter, the slots are the same.
//
struct __declspec(uuid("ae56048c-97c1-42dc-8677-3fe99f563f8a")) __declspec(novtable) IRemindMePresenter : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Show(const TextList *times) = 0;                          //  3  180016310
    virtual HRESULT STDMETHODCALLTYPE Hide() = 0;                                               //  4  1800164e0
    virtual BOOL STDMETHODCALLTYPE IsShown() = 0;                                               //  5  180009980

    //
    // One listener only
    //
    virtual HRESULT STDMETHODCALLTYPE AddEvents(IPickerEvents *events) = 0;                     //  6  180016650
    virtual HRESULT STDMETHODCALLTYPE RemoveEvents(IPickerEvents *events) = 0;                  //  7  180016720
};

HRESULT CreateRemindMePresenter(IRemindMePresenter **presenter);                                // 180016018
