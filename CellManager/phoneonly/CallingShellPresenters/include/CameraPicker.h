/*++

Module Name:

    CameraPicker.h

Abstract:

    The list from which the user takes the camera of a video call. CallProgressNeeds.h of slice 3 has the
    same declarations until it includes this header; do not include both before.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>
#include "ListPicker.h"
#include "StoreNeeds.h"

enum CameraChoice : DWORD
{
    CameraChoiceFront = 0,
    CameraChoiceBack = 1,
    CameraChoiceOff = 2,            // this side sends no picture
};

struct __declspec(uuid("512f30ff-3bcb-4c0c-aa1f-de1d2f92f214")) __declspec(novtable) ICameraPickerEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnCameraSelected(CameraChoice choice) = 0;                //  3
};

//
// Object 18004a598, 136 bytes, table 18007b290. The store knows it as IProgressPart1 (StoreNeeds.h), which
// also has CreateProgressPart1 and ShutdownProgressPart1.
//
struct __declspec(uuid("e9005786-b96b-493d-b0e5-9c66c211b12a")) __declspec(novtable) ICameraPicker : IProgressPart1
{
    virtual HRESULT STDMETHODCALLTYPE Show(CameraChoice current) = 0;                           //  3  180049680
    virtual HRESULT STDMETHODCALLTYPE Hide() = 0;                                               //  4  180049750
    virtual BOOL STDMETHODCALLTYPE IsShown() = 0;                                               //  5  180009980
    virtual HRESULT STDMETHODCALLTYPE AddEvents(ICameraPickerEvents *events) = 0;               //  6  1800497e0
    virtual HRESULT STDMETHODCALLTYPE RemoveEvents(ICameraPickerEvents *events) = 0;            //  7  1800498f0
};

//
// OnPropertyChanged(0): shown or hidden
//
struct ICameraPickerPageEvents : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnPropertyChanged(DWORD property) = 0;                    //  3
};

//
// What the page binds to: offset 8 of the object, table 18007b330
//
struct __declspec(novtable) ICameraPickerPage : IUnknown
{
    virtual BOOL STDMETHODCALLTYPE IsVisible() = 0;                                             //  3  180009be0
    virtual HRESULT STDMETHODCALLTYPE GetItems(ITextSequence **items) = 0;                      //  4  180049a00
    virtual DWORD STDMETHODCALLTYPE GetSelected() = 0;                                          //  5  180049df0
    virtual HRESULT STDMETHODCALLTYPE Select(UINT index) = 0;                                   //  6  180049e00
    virtual HRESULT STDMETHODCALLTYPE AddEvents(ICameraPickerPageEvents *events) = 0;           //  7  180049f70
    virtual HRESULT STDMETHODCALLTYPE RemoveEvents(ICameraPickerPageEvents *events) = 0;        //  8  18004a080
    virtual HRESULT STDMETHODCALLTYPE Shutdown() = 0;                                           //  9  18000a1e0
};

//
// The second interface, without a new reference
//
ICameraPickerPage *GetCameraPickerPage(ICameraPicker *picker);
