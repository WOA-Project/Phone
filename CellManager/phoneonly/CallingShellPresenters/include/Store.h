/*++

Module Name:

    Store.h

Abstract:

    The store makes the parts of the call window and hands them to the page and to the shell

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>

struct IController;                             // Controller.h
struct IMinimizedCallView;                      // MinimizedCallPresenter.h
struct IIncomingCallPage;                       // IncomingCallPresenter.h
struct INoticeView;                             // slice 4, the second interface of the notice presenter
struct ICallProgressView;                       // slice 3, the second interface of the progress presenter

//
// The object answers for this id as well
//
struct __declspec(uuid("868ae702-3e11-4eb0-a449-d8179fa202c6")) __declspec(novtable) ICallingShellPresenterStoreBase
    : IUnknown
{
};

//
// Object 180009280, 120 bytes, table 180078a40
//
struct __declspec(uuid("03ecbe10-d8c8-41fc-b12c-41c0feb3c82d")) __declspec(novtable) ICallingShellPresenterStore
    : ICallingShellPresenterStoreBase
{
    virtual HRESULT STDMETHODCALLTYPE Shutdown() = 0;                                           //  3  180008db0
    virtual HRESULT STDMETHODCALLTYPE GetController(IController **controller) = 0;              //  4  180008f30
    virtual HRESULT STDMETHODCALLTYPE GetMinimizedCall(IMinimizedCallView **view) = 0;          //  5  180008f90
    virtual HRESULT STDMETHODCALLTYPE GetSecondaryMinimizedCall(IMinimizedCallView **view) = 0; //  6  180008fe0
    virtual HRESULT STDMETHODCALLTYPE GetIncomingCall(IIncomingCallPage **page) = 0;            //  7  180009030
    virtual HRESULT STDMETHODCALLTYPE GetNotice(INoticeView **view) = 0;                        //  8  180009080
    virtual HRESULT STDMETHODCALLTYPE GetCallProgress(ICallProgressView **view) = 0;            //  9  1800090d0
};

//
// Exported, 180006970
//
extern "C" HRESULT STDAPICALLTYPE CreateCallingShellPresenterStore(ICallingShellPresenterStore **store);
