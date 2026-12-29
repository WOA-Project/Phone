/*++

Module Name:

    TextReplyPresenter.h

Abstract:

    The list of short answers to an incoming call ("Ignore with text")

Environment:

    User mode, ARM64

--*/

#pragma once
#include "Controller.h"
#include "ListPicker.h"

//
// Object 180015d18, table 1800791e0; IPickerPage is table 180079280. IPickerEvents is in Controller.h.
//
struct __declspec(uuid("ae56048c-97c1-42dc-8677-3fe99f563f8a")) __declspec(novtable) ITextReplyPresenter : IUnknown
{
    //
    // Empty texts are left out. Without any text the events say at once that the user wants to write
    // one of their own. texts may be null.
    //
    virtual HRESULT STDMETHODCALLTYPE Show(const TextList *texts) = 0;                          //  3  180014cf0
    virtual HRESULT STDMETHODCALLTYPE Hide() = 0;                                               //  4  180015050
    virtual BOOL STDMETHODCALLTYPE IsShown() = 0;                                               //  5  180009980
    virtual HRESULT STDMETHODCALLTYPE AddEvents(IPickerEvents *events) = 0;                     //  6  1800099c0
    virtual HRESULT STDMETHODCALLTYPE RemoveEvents(IPickerEvents *events) = 0;                  //  7  180009ad0
};

HRESULT CreateTextReplyPresenter(ITextReplyPresenter **presenter);                              // 180014a28
