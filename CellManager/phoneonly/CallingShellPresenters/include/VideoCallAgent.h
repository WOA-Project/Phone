/*++

Module Name:

    VideoCallAgent.h

Abstract:

    The pictures of a video call. The agent (180071bd0, 352 bytes, table 18007d7d0) creates the
    video call object of the system for a call and tells its listeners about size, rotation, state
    and quality of both pictures. The window with the pictures belongs to VideoCallPresenter.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include "Text.h"

enum VideoSource : int
{
    VideoSourceLocal = 0,
    VideoSourceRemote = 1,
};

enum VideoCamera : int
{
    VideoCamera0 = 0,
    VideoCamera1 = 1,
};

enum VideoCallChange : int
{
    VideoCallChangedVisibility = 0,
    VideoCallChangedLocalSize = 1,
    VideoCallChangedRemoteSize = 2,
    VideoCallChangedRemoteRotation = 3,
    VideoCallChangedLocalState = 4,
    VideoCallChangedRemoteState = 5,
    VideoCallChangedCamera = 6,
    VideoCallChangedRemoteQuality = 7,
};

//
// Called with the lock of the agent held
//
struct IVideoCallAgentListener : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnVideoCallChanged(VideoCallChange change) = 0;               //  3
};

struct __declspec(uuid("aedd6273-4ca0-4407-bbc3-1ccb8476fcc5")) __declspec(novtable) IVideoCallAgent : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE StartCall(DWORD call) = 0;                                    //  3  18006df80
    virtual HRESULT STDMETHODCALLTYPE StopCall() = 0;                                               //  4  18006eca0
    virtual BOOL STDMETHODCALLTYPE IsStarted() = 0;                                                 //  5  18006ef20
    virtual HRESULT STDMETHODCALLTYPE AddListener(IVideoCallAgentListener *listener) = 0;           //  6  18006ef80
    virtual HRESULT STDMETHODCALLTYPE RemoveListener(IVideoCallAgentListener *listener) = 0;        //  7  18006f080
    virtual DWORD STDMETHODCALLTYPE GetCallId() = 0;                                                //  8  18006f190

    //
    // The system does it later, see VideoCallChangedVisibility
    //
    virtual HRESULT STDMETHODCALLTYPE SetVisible(BOOL visible) = 0;                                 //  9  18006f410
    virtual BOOL STDMETHODCALLTYPE IsVisible() = 0;                                                 // 10  180009be0
    virtual HRESULT STDMETHODCALLTYPE SetStreamState(VideoSource source, DWORD state) = 0;          // 11  18006f8b0
    virtual DWORD STDMETHODCALLTYPE GetStreamState(VideoSource source) = 0;                         // 12  18006f9a0  0 to 4
    virtual HRESULT STDMETHODCALLTYPE SetSize(VideoSource source, SIZE size) = 0;                   // 13  18006fa10
    virtual HRESULT STDMETHODCALLTYPE GetSize(VideoSource source, SIZE *size) = 0;                  // 14  18006fb10
    virtual HRESULT STDMETHODCALLTYPE SetRemoteQuality(DWORD quality) = 0;                          // 15  18006fd50
    virtual DWORD STDMETHODCALLTYPE GetQuality(VideoSource source) = 0;                             // 16  18006fe60  0 not known, 1 to 3

    //
    // 1, 2 or 8: which way the phone is held (numbers of DisplayOrientations, others are ignored)
    //
    virtual HRESULT STDMETHODCALLTYPE SetDeviceOrientation(DWORD orientation) = 0;                  // 17  18006fed0
    virtual HRESULT STDMETHODCALLTYPE SetRemoteRotation(int degrees) = 0;                           // 18  18006fb90
    virtual int STDMETHODCALLTYPE GetRotation(VideoSource source) = 0;                              // 19  18006fce0
    virtual HRESULT STDMETHODCALLTYPE SwitchCamera(VideoCamera camera) = 0;                         // 20  18006ffb0
    virtual VideoCamera STDMETHODCALLTYPE GetCamera() = 0;                                          // 21  1800703f0

    //
    // The name under which the system and the window share the pictures. Made at the first call.
    //
    virtual HRESULT STDMETHODCALLTYPE GetSurfaceName(VideoSource source, Text *name) = 0;           // 22  18006f1a0

    //
    // A mark of the user of the agent: the speaker was turned on for this call
    //
    virtual BOOL STDMETHODCALLTYPE GetSpeakerMark() = 0;                                            // 23  18006f3f0
    virtual HRESULT STDMETHODCALLTYPE SetSpeakerMark(BOOL marked) = 0;                              // 24  18006f400
};

//
// 18006dc40: with call 0 the agent is not started
//
HRESULT CreateVideoCallAgent(DWORD call, IVideoCallAgent **agent);
