/*++

Module Name:

    VideoTelephony.h

Abstract:

    Windows.Phone.Restricted.Cellular.VideoTelephony as far as the agent uses it. The metadata of
    these classes is not at hand: the slots and IIDs are from the calls, the names are chosen here.
    Interfaces without an IID are never asked for by it. Slots 3 to 5 are those of IInspectable.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <inspectable.h>
#include <windows.foundation.h>

const WCHAR VideoCallClassName[] = L"Windows.Phone.Restricted.Cellular.VideoTelephony.VideoCall";
const WCHAR VideoCallParametersClassName[] =
    L"Windows.Phone.Restricted.Cellular.VideoTelephony.VideoCallInitializationParameters";

enum VideoStreamDirection : int
{
    VideoStreamLocal = 0,       // everything else counts as remote
};

struct VideoStreamSize
{
    float Width;
    float Height;
};

//
// The setters come before the getters here
//
MIDL_INTERFACE("a166b7f6-a433-4326-85b1-0f532180e6d4")
IVideoCallParameters : public IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE put_CallId(DWORD value) = 0;                                  //  6
    virtual HRESULT STDMETHODCALLTYPE get_CallId(DWORD *value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Value8(int value) = 0;                                    //  8
    virtual HRESULT STDMETHODCALLTYPE get_Value8(int *value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Value10(int value) = 0;                                   // 10
    virtual HRESULT STDMETHODCALLTYPE get_Value10(int *value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_LocalSurfaceName(HSTRING value) = 0;                      // 12
    virtual HRESULT STDMETHODCALLTYPE get_LocalSurfaceName(HSTRING *value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RemoteSurfaceName(HSTRING value) = 0;                     // 14
    virtual HRESULT STDMETHODCALLTYPE get_RemoteSurfaceName(HSTRING *value) = 0;
};

//
// What the events bring. The state goes from 0 to 4, the quality from 0 to 2.
//
struct IVideoStreamStateArgs : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE get_State(int *value) = 0;                                    //  6
};

struct IVideoStreamSizeArgs : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE get_Size(VideoStreamSize *value) = 0;                         //  6
};

struct IRemoteVideoRotationArgs : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE get_Degrees(int *value) = 0;                                  //  6
};

struct IRemoteVideoQualityArgs : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE get_Quality(int *value) = 0;                                  //  6
};

struct IVideoStream;

MIDL_INTERFACE("8957cc9a-a959-5706-8d1f-aa2281b7fd2e")
IVideoStreamStateHandler : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Invoke(IVideoStream *sender, IVideoStreamStateArgs *args) = 0; // 3
};

MIDL_INTERFACE("89be92a7-be21-5f45-a03f-6ecd7fd37d2e")
IVideoStreamSizeHandler : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Invoke(IVideoStream *sender, IVideoStreamSizeArgs *args) = 0; //  3
};

MIDL_INTERFACE("b4758f55-75f0-53c2-b199-5d9590f1be42")
IRemoteVideoRotationHandler : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Invoke(IInspectable *sender, IRemoteVideoRotationArgs *args) = 0; // 3
};

MIDL_INTERFACE("ca109493-57a8-5118-9be5-b139acbfe98e")
IRemoteVideoQualityHandler : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Invoke(IInspectable *sender, IRemoteVideoQualityArgs *args) = 0; // 3
};

MIDL_INTERFACE("71867226-5936-4d2f-837e-a902ea3b4213")
IVideoStream : public IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE get_Direction(VideoStreamDirection *value) = 0;               //  6
    virtual HRESULT STDMETHODCALLTYPE Slot7() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot8() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot9() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot10() = 0;
    virtual HRESULT STDMETHODCALLTYPE add_SizeChanged(IVideoStreamSizeHandler *handler,
                                                      EventRegistrationToken *token) = 0;           // 11
    virtual HRESULT STDMETHODCALLTYPE remove_SizeChanged(EventRegistrationToken token) = 0;         // 12
    virtual HRESULT STDMETHODCALLTYPE add_StateChanged(IVideoStreamStateHandler *handler,
                                                       EventRegistrationToken *token) = 0;          // 13
    virtual HRESULT STDMETHODCALLTYPE remove_StateChanged(EventRegistrationToken token) = 0;        // 14
};

struct ILocalVideoStream : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE put_DeviceOrientation(int value) = 0;                         //  6
};

struct IRemoteVideoStream : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE Slot6() = 0;
    virtual HRESULT STDMETHODCALLTYPE add_RotationChanged(IRemoteVideoRotationHandler *handler,
                                                          EventRegistrationToken *token) = 0;       //  7
    virtual HRESULT STDMETHODCALLTYPE remove_RotationChanged(EventRegistrationToken token) = 0;     //  8
    virtual HRESULT STDMETHODCALLTYPE Slot9() = 0;
    virtual HRESULT STDMETHODCALLTYPE add_QualityChanged(IRemoteVideoQualityHandler *handler,
                                                         EventRegistrationToken *token) = 0;        // 10
    virtual HRESULT STDMETHODCALLTYPE remove_QualityChanged(EventRegistrationToken token) = 0;      // 11
};

struct IVideoCall : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE Slot6() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot7() = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RemoteStream(IRemoteVideoStream **stream) = 0;            //  8
    virtual HRESULT STDMETHODCALLTYPE get_LocalStream(ILocalVideoStream **stream) = 0;              //  9
    virtual HRESULT STDMETHODCALLTYPE Slot10() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetVisibleAsync(boolean visible,
                                                      ABI::Windows::Foundation::IAsyncAction **action) = 0; // 11
    virtual HRESULT STDMETHODCALLTYPE SwitchCameraAsync(int camera,
                                                        ABI::Windows::Foundation::IAsyncAction **action) = 0; // 12
};

MIDL_INTERFACE("8e7c1701-821a-4ccc-9cb8-889bc3cc8468")
IVideoCallFactory : public IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE CreateVideoCall(IVideoCallParameters *parameters, IVideoCall **call) = 0; // 6
};
