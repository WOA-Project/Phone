/*++

Module Name:

    VideoRequestPresenter.h

Abstract:

    The question whether a call becomes a video call: the other side asks for video, this side waits
    for the answer, or the held call would end with the change. It is a part of the call progress
    window. Object 180064c48 (112 bytes), tables 18007c090 and, for the page, 18007c020.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <hstring.h>
#include <unknwn.h>
#include "CallInfoItem.h"

//
// What the page is told. The numbers are certain, which function belongs to one is concluded from the order.
//
enum class VideoRequestProperty : DWORD
{
    IsVisible = 0,
    IsOutgoing = 1,
    IsIncoming = 2,
    DismissText = 3,
    IsConfirmation = 4,
    IsConfirmationToo = 5,
};

struct IVideoRequestViewEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnPropertyChanged(VideoRequestProperty property) = 0;         //  3
};

struct __declspec(uuid("d42c4454-c7c8-426e-b32c-74c6f14896ce")) __declspec(novtable) IVideoRequestView : IUnknown
{
    virtual BOOL STDMETHODCALLTYPE IsVisible() = 0;                                                 //  3  1800641f0
    virtual BOOL STDMETHODCALLTYPE IsOutgoing() = 0;                                                //  4  180009be0
    virtual BOOL STDMETHODCALLTYPE IsIncoming() = 0;                                                //  5  180064280
    virtual HRESULT STDMETHODCALLTYPE GetDismissText(HSTRING *text) = 0;                            //  6  1800642e0

    //
    // The user has to agree that the held call ends. Both slots are one function.
    //
    virtual BOOL STDMETHODCALLTYPE IsConfirmation() = 0;                                            //  7  1800643c0
    virtual BOOL STDMETHODCALLTYPE IsConfirmationToo() = 0;                                         //  8  1800643c0
    virtual HRESULT STDMETHODCALLTYPE Accept() = 0;                                                 //  9  180064470
    virtual HRESULT STDMETHODCALLTYPE Dismiss() = 0;                                                // 10  180064540
    virtual BOOL STDMETHODCALLTYPE OnBackKey() = 0;                                                 // 11  180064670
    virtual HRESULT STDMETHODCALLTYPE Advise(IVideoRequestViewEvents *events) = 0;                  // 12  1800646f0
    virtual HRESULT STDMETHODCALLTYPE Unadvise(IVideoRequestViewEvents *events) = 0;                // 13  180064800
};

struct __declspec(uuid("77afd80c-1243-4334-b28e-7857727ed350")) __declspec(novtable) IVideoRequestPresenter : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Show(ICallInfoItem *call) = 0;                                //  3  180063f50
    virtual HRESULT STDMETHODCALLTYPE Hide() = 0;                                                   //  4  1800640c0
    virtual BOOL STDMETHODCALLTYPE IsShown() = 0;                                                   //  5  180009980
};

//
// The page's side comes with QueryInterface. 180063cb8
//
HRESULT CreateVideoRequestPresenter(IVideoRequestPresenter **presenter);
