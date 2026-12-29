/*++

Module Name:

    ProximitySensor.h

Abstract:

    The proximity sensor of the phone: says if something is close to the screen.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>
#include "Controller.h"

//
// Object 1800200d0, table 180079b00. Slots 6 and 7 start and stop the events of Windows, they are
// internal. IProximitySensorEvents is in Controller.h.
//
struct __declspec(uuid("d39815d7-d141-4636-9177-6be4725921ec")) __declspec(novtable) IProximitySensor : IUnknown
{
    //
    // The first one looks for the sensor. A device without one is no error, there are no events then.
    //
    virtual HRESULT STDMETHODCALLTYPE Advise(IProximitySensorEvents *events) = 0;       //  3  18001ea80

    //
    // The events of Windows stop with the last one
    //
    virtual HRESULT STDMETHODCALLTYPE Unadvise(IProximitySensorEvents *events) = 0;     //  4  18001ebd0
    virtual HRESULT STDMETHODCALLTYPE IsNear(DWORD *isNear) = 0;                        //  5  18001ed10
};

HRESULT CreateProximitySensor(IProximitySensor **sensor);                               // 18001e970
