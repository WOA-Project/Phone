/*++

Module Name:

    MinimizedCallPresenter.h

Abstract:

    The small call window: name, state and duration of a call while its app or the call progress
    window is not in view. The controller has two, one for each display.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>
#include <hstring.h>
#include "Controller.h"
#include "Text.h"

//
// What Show() gets, 184 bytes in the original (18002d2a0)
//
struct MinimizedCallInfo
{
    BOOL IsNewCall = FALSE;                 // 0x00  tells the view even if the window is there already
    Text Name;                              // 0x08
    Text State;                             // 0x28
    BOOL WasShownBefore = FALSE;            // 0x48  ICallInfoItem slot 50; the first time the presenter
                                            //       looks if the network is missing
    Text Branding;                          // 0x50
    Text Hint;                              // 0x70  what a tap does
    FILETIME StartTime = {};                // 0x90
    BOOL IsRunning = FALSE;                 // 0x98  the duration counts
    BOOL ShowLine = FALSE;                  // 0x9c
    BOOL IsRecording = FALSE;               // 0xa0
    MinimizedCallAction TapAction = MinimizedCallAction::None; // 0xa4
    DWORD Kind = 0;                         // 0xa8  PhoneCallKind
    DWORD OtherKind = 0;                    // 0xac  of the second call, 99 if there is none
    BOOL IsVideoCall = FALSE;               // 0xb0
};

//
// Object 18001d610, table 1800797f0. Slots 10 to 17 are internal ones of the class.
//
struct __declspec(uuid("271e27da-ab87-4be9-89c8-c68d483265ee")) __declspec(novtable) IMinimizedCallPresenter : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Show(const MinimizedCallInfo *info) = 0;                  //  3  18001a5e0
    virtual HRESULT STDMETHODCALLTYPE SetScreenOn(BOOL on) = 0;                                 //  4  18001b390
    virtual HRESULT STDMETHODCALLTYPE Hide() = 0;                                               //  5  18001b460
    virtual BOOL STDMETHODCALLTYPE IsVisible() = 0;                                             //  6  18001b5b0
    virtual MinimizedCallAction STDMETHODCALLTYPE GetTapAction() = 0;                           //  7  18001b5f0
    virtual HRESULT STDMETHODCALLTYPE Advise(IMinimizedCallPresenterEvents *events) = 0;        //  8  18001b650
    virtual HRESULT STDMETHODCALLTYPE Unadvise(IMinimizedCallPresenterEvents *events) = 0;      //  9  18001b760
};

enum class MinimizedCallChange : DWORD
{
    Shown = 0,
    Duration = 1,
    Name = 2,
    State = 3,
    HintVisible = 4,
    Hint = 5,
    Branding = 6,
    Visible = 7,
    LineShown = 8,
    Recording = 9,
    Kind = 10,
    VideoCall = 11,
};

struct IMinimizedCallViewEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnChanged(MinimizedCallChange change) = 0;                //  3
};

//
// What the page binds to. Offset 8 of the object, table 1800799b0.
//
struct __declspec(novtable) IMinimizedCallView : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetName(HSTRING *name) = 0;                               //  3  18001b870
    virtual HRESULT STDMETHODCALLTYPE GetState(HSTRING *state) = 0;                             //  4  18001ba20
    virtual HRESULT STDMETHODCALLTYPE GetDuration(HSTRING *duration) = 0;                       //  5  18001bab0
    virtual HRESULT STDMETHODCALLTYPE GetBranding(HSTRING *branding) = 0;                       //  6  18001bbc0
    virtual HRESULT STDMETHODCALLTYPE GetHint(HSTRING *hint) = 0;                               //  7  18001bc50

    //
    // 0 no call, 3 video, 2 real-time text, 1 voice
    //
    virtual DWORD STDMETHODCALLTYPE GetKindIcon() = 0;                                          //  8  18001bd10
    virtual DWORD STDMETHODCALLTYPE GetOtherKindIcon() = 0;                                     //  9  18001bd20
    virtual BOOL STDMETHODCALLTYPE IsHintVisible() = 0;                                         // 10  18001bd30
    virtual BOOL STDMETHODCALLTYPE IsVisible() = 0;                                             // 11  18001bd90
    virtual BOOL STDMETHODCALLTYPE IsLineShown() = 0;                                           // 12  18001be50
    virtual BOOL STDMETHODCALLTYPE IsVideoCall() = 0;                                           // 13  18001be60
    virtual HRESULT STDMETHODCALLTYPE OnTapped(DWORD display) = 0;                              // 14  18001be70
    virtual HRESULT STDMETHODCALLTYPE Advise(IMinimizedCallViewEvents *events) = 0;             // 15  18001bea0
    virtual HRESULT STDMETHODCALLTYPE Unadvise(IMinimizedCallViewEvents *events) = 0;           // 16  18001bfb0
    virtual HRESULT STDMETHODCALLTYPE Shutdown() = 0;                                           // 17  18001c0c0
    virtual BOOL STDMETHODCALLTYPE IsRecording() = 0;                                           // 18  18001bdf0
};

//
// 18001a0c8, called by the store
//
HRESULT CreateMinimizedCallPresenter(IPresenterDispatcher *dispatcher, IMinimizedCallPresenter **presenter);

//
// The second interface of the same object, without a new reference
//
IMinimizedCallView *GetMinimizedCallView(IMinimizedCallPresenter *presenter);
