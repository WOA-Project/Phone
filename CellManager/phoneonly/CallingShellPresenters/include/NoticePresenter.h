/*++

Module Name:

    NoticePresenter.h

Abstract:

    A line of text at the top of the screen. The user can tap it, and it can go away by itself.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>
#include <hstring.h>
#include "Controller.h"
#include "DeferredCall.h"

//
// Object 18004be10, table 18007b3f0. Slots 8 to 11 are its destructor, Initialize and two parts of its timer.
//
struct __declspec(uuid("61355553-cc6d-4e76-a127-9f22b7cea3ae")) __declspec(novtable) INoticePresenter : IUnknown
{
    //
    // 0 milliseconds: until Hide()
    //
    virtual HRESULT STDMETHODCALLTYPE Show(PCWSTR text, DWORD milliseconds) = 0;                //  3  18004aa70
    virtual HRESULT STDMETHODCALLTYPE Hide() = 0;                                               //  4  18004abb0
    virtual BOOL STDMETHODCALLTYPE IsVisible() = 0;                                             //  5  18004ac90
    virtual HRESULT STDMETHODCALLTYPE Advise(INoticePresenterEvents *events) = 0;               //  6  18004acd0
    virtual HRESULT STDMETHODCALLTYPE Unadvise(INoticePresenterEvents *events) = 0;             //  7  18004ade0
};

enum class NoticeProperty : DWORD
{
    Text = 0,
    Visible = 1,
};

struct INoticeViewEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnPropertyChanged(NoticeProperty property) = 0;           //  3
};

//
// What the page binds to: offset 8 of the object, table 18007b3a0
//
struct __declspec(novtable) INoticeView : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetText(HSTRING *text) = 0;                               //  3  18004aef0
    virtual BOOL STDMETHODCALLTYPE IsVisible() = 0;                                             //  4  18004af80
    virtual HRESULT STDMETHODCALLTYPE Tap() = 0;                                                //  5  18004afe0
    virtual HRESULT STDMETHODCALLTYPE AddEvents(INoticeViewEvents *events) = 0;                 //  6  18004b070
    virtual HRESULT STDMETHODCALLTYPE RemoveEvents(INoticeViewEvents *events) = 0;              //  7  18004b180
    virtual HRESULT STDMETHODCALLTYPE Shutdown() = 0;                                           //  8  18004b290
};

HRESULT CreateNoticePresenter(IPresenterDispatcher *dispatcher, INoticePresenter **presenter);  // 18004a658

//
// The second interface, with a new reference, and its Shutdown
//
HRESULT GetNoticeView(INoticePresenter *presenter, INoticeView **view);
HRESULT ShutdownNoticePresenter(INoticePresenter *presenter);
