/*++

Module Name:

    ListPicker.h

Abstract:

    The lists the call window shows over itself. The page sees the same interface in all three: the
    list of the call progress window (here), the text replies (TextReplyPresenter.h) and the times of
    a reminder (RemindMePresenter.h).

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>
#include <hstring.h>
#include "Text.h"

//
// Hands out one text after the other, nullptr after the last one. Object of slice 4, table 18007b520,
// made by 18004bf08.
//
struct __declspec(uuid("483caf20-7519-4ac6-8e59-eb9d692363ae")) __declspec(novtable) ITextSequence : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetNext(HSTRING *text) = 0;                               //  3  18004c110
};

enum class PickerProperty : DWORD
{
    Items = 0,
    Visible = 1,
};

struct IPickerPageEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnPropertyChanged(PickerProperty property) = 0;           //  3
};

//
// What the page binds to. The second address is the one of the text replies, the third the one of
// the reminders.
//
struct __declspec(uuid("e545b943-df98-40d2-a384-ef655b12e222")) __declspec(novtable) IPickerPage : IUnknown
{
    virtual BOOL STDMETHODCALLTYPE IsVisible() = 0;                                             //  3  180009be0
    virtual HRESULT STDMETHODCALLTYPE GetItems(ITextSequence **items) = 0; //  4  180009c40  1800154c0  1800167c0
    virtual HRESULT STDMETHODCALLTYPE Select(UINT index) = 0; //  5  180009e50  180015610  180016930
    virtual HRESULT STDMETHODCALLTYPE AddEvents(IPickerPageEvents *events) = 0; //  6  180009fc0  180009fc0  180016ab0
    virtual HRESULT STDMETHODCALLTYPE RemoveEvents(IPickerPageEvents *events) = 0; //  7  18000a0d0  18000a0d0  180016b80
    virtual HRESULT STDMETHODCALLTYPE Shutdown() = 0; //  8  18000a1e0  1800157f0  1800157f0
};

//
// The list of the call progress window
//
struct IListPickerEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnSelected(UINT index) = 0;                               //  3
    virtual HRESULT STDMETHODCALLTYPE OnVisibilityChanged() = 0;                                //  4
};

//
// Object 18000b470, table 180078bf0; IPickerPage is table 180078b50
//
struct __declspec(uuid("c81cfc92-f76b-4f5f-aa2c-6c83a53ce9bd")) __declspec(novtable) IListPicker : IUnknown
{
    //
    // The original took a vector of strings
    //
    virtual HRESULT STDMETHODCALLTYPE Show(const TextList *items) = 0;                          //  3  180009670
    virtual HRESULT STDMETHODCALLTYPE Hide() = 0;                                               //  4  1800098d0
    virtual BOOL STDMETHODCALLTYPE IsShown() = 0;                                               //  5  180009980
    virtual HRESULT STDMETHODCALLTYPE AddEvents(IListPickerEvents *events) = 0;                 //  6  1800099c0
    virtual HRESULT STDMETHODCALLTYPE RemoveEvents(IListPickerEvents *events) = 0;              //  7  180009ad0
};

HRESULT CreateListPicker(IListPicker **picker);                                                 // 180009328
