/*++

Module Name:

    VideoCallPresenter.h

Abstract:

    The two pictures of a video call: which of them can be seen, their size and rotation, and when the
    call uses the speaker. Both the call progress window and the incoming call window have one.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>
#include <hstring.h>
#include "CallInfoItem.h"
#include "DeferredCall.h"
#include "VideoCallAgent.h"

//
// Object 18004fa28, 176 bytes, table 18007b690. Slots 5 to 7 are its destructor, Initialize (18004c890) and
// SetVideoPaused (18004e850).
//
struct __declspec(uuid("69c63f03-ffd6-4099-b679-39c1b103cad0")) __declspec(novtable) IVideoCallPresenter : IUnknown
{
    //
    // While the call comes in there is no item, call is null then
    //
    virtual HRESULT STDMETHODCALLTYPE Show(IVideoCallAgent *agent, ICallInfoItem *call, BOOL isIncoming) = 0; //  3  18004ca50
    virtual HRESULT STDMETHODCALLTYPE Hide(BOOL pause) = 0;                                     //  4  18004ccd0
};

enum class VideoCallProperty : DWORD
{
    Visible = 0,
    LocalVideoOff = 1,
    RemoteVideoOff = 2,
    LocalSize = 5,
    RemoteSize = 6,
    LocalRotation = 7,
    RemoteRotation = 8,
    Orientation = 9,
    Camera = 10,
    OnHold = 11,
    Muted = 12,
    Connecting = 14,
    VideoCapability4 = 15,          // slot 16
    CanUseLocalVideo = 16,          // slot 18
    VideoCapability2 = 17,          // slot 17
    ButtonsVisible = 18,            // slot 19
    CanTurnLocalVideoOn = 19,       // slot 20
    PictureVisible = 20,
    PictureUri = 21,
};

struct IVideoCallViewEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnPropertyChanged(VideoCallProperty property) = 0;        //  3
};

//
// What the page binds to: offset 8 of the object, table 18007b590
//
struct __declspec(novtable) IVideoCallView : IUnknown
{
    virtual BOOL STDMETHODCALLTYPE IsVisible() = 0;                                             //  3  18004ce70
    virtual BOOL STDMETHODCALLTYPE IsVideoVisible() = 0;                                        //  4  18004cf80
    virtual BOOL STDMETHODCALLTYPE IsVideoOff(VideoSource source) = 0;                          //  5  18004ced0
    virtual VideoCamera STDMETHODCALLTYPE GetCamera() = 0;                                      //  6  18004d010
    virtual DWORD STDMETHODCALLTYPE GetStreamState(VideoSource source) = 0;                     //  7  18004d0a0
    virtual DWORD STDMETHODCALLTYPE GetOrientation() = 0;                                       //  8  18004d220
    virtual int STDMETHODCALLTYPE GetRotation(VideoSource source) = 0;                          //  9  18004d160
    virtual HRESULT STDMETHODCALLTYPE GetSize(VideoSource source, SIZE *size) = 0;              // 10  18004d280
    virtual HRESULT STDMETHODCALLTYPE GetSurfaceName(VideoSource source, HSTRING *name) = 0;    // 11  18004d350
    virtual BOOL STDMETHODCALLTYPE IsOnHold() = 0;                                              // 12  18004d490
    virtual BOOL STDMETHODCALLTYPE IsMuted() = 0;                                               // 13  18004d4f0
    virtual BOOL STDMETHODCALLTYPE IsIncoming() = 0;                                            // 14  18004d550
    virtual BOOL STDMETHODCALLTYPE IsConnecting() = 0;                                          // 15  18004d5b0
    virtual BOOL STDMETHODCALLTYPE HasVideoCapability4() = 0;                                   // 16  18004d6b0
    virtual BOOL STDMETHODCALLTYPE HasVideoCapability2() = 0;                                   // 17  18004d770
    virtual BOOL STDMETHODCALLTYPE CanUseLocalVideo() = 0;                                      // 18  18004d830
    virtual BOOL STDMETHODCALLTYPE AreButtonsVisible() = 0;                                     // 19  18004d960
    virtual BOOL STDMETHODCALLTYPE CanTurnLocalVideoOn() = 0;                                   // 20  18004da50
    virtual BOOL STDMETHODCALLTYPE IsPictureVisible() = 0;                                      // 21  18004db40
    virtual HRESULT STDMETHODCALLTYPE GetPictureUri(HSTRING *uri) = 0;                          // 22  18004dc50
    virtual HRESULT STDMETHODCALLTYPE SetVisible(BOOL visible) = 0;                             // 23  18004de70
    virtual HRESULT STDMETHODCALLTYPE SetCamera(VideoCamera camera) = 0;                        // 24  18004dfc0
    virtual HRESULT STDMETHODCALLTYPE SetOrientation(DWORD orientation) = 0;                    // 25  18004e080
    virtual HRESULT STDMETHODCALLTYPE ResetVideoOff() = 0;                                      // 26  18004e6f0
    virtual HRESULT STDMETHODCALLTYPE SetPaused(BOOL pause, BOOL alsoVisibility) = 0;           // 27  18004e770
    virtual HRESULT STDMETHODCALLTYPE Shutdown() = 0;                                           // 28  18004c970
    virtual HRESULT STDMETHODCALLTYPE AddEvents(IVideoCallViewEvents *events) = 0;              // 29  18004e160
    virtual HRESULT STDMETHODCALLTYPE RemoveEvents(IVideoCallViewEvents *events) = 0;           // 30  18004e270
};

HRESULT CreateVideoCallPresenter(IPresenterDispatcher *dispatcher, IVideoCallPresenter **presenter); // 18004c4f0

//
// The second interface, with a new reference
//
HRESULT GetVideoCallView(IVideoCallPresenter *presenter, IVideoCallView **view);

//
// The same for those that keep only the first interface
//
HRESULT ShowVideoCall(IVideoCallPresenter *presenter, IVideoCallAgent *agent, ICallInfoItem *call);
BOOL IsVideoCallVisible(IVideoCallPresenter *presenter);                                        // slot 3
VideoCamera GetVideoCallCamera(IVideoCallPresenter *presenter);                                 // slot 6
HRESULT SetVideoCallActive(IVideoCallPresenter *presenter, BOOL active);                        // slot 23
HRESULT SetVideoCallCamera(IVideoCallPresenter *presenter, VideoCamera camera);                 // slot 24
HRESULT SetVideoCallOrientation(IVideoCallPresenter *presenter, DWORD orientation);             // slot 25
HRESULT PauseVideoCall(IVideoCallPresenter *presenter, BOOL pause, BOOL deactivate);            // slot 27
HRESULT ShutdownVideoCallPresenter(IVideoCallPresenter *presenter);                             // slot 28
