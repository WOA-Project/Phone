/*++

Module Name:

    StoreNeeds.h

Abstract:

    What the store and the incoming call window use from the other parts. Each block goes away when
    the header of its owner has these declarations.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>
#include <hstring.h>
#include "CallProgressPresenter.h"
#include "Controller.h"
#include "Launcher.h"
#include "ListModel.h"
#include "ListPicker.h"
#include "MinimizedCallPresenter.h"
#include "NoticePresenter.h"
#include "PhoneApi.h"
#include "ResourceText.h"
#include "Store.h"
#include "Text.h"
#include "VideoCallPresenter.h"

//
// Two parts that only the call progress window uses. The first is object 18004a598 (136 bytes, slot 9 of
// its second interface shuts it down), the second object 180019868 (176 bytes, slot 8).
//
struct __declspec(novtable) IProgressPart1 : IUnknown                                           // slice 4, see CameraPicker.h
{
};
HRESULT CreateProgressPart1(IProgressPart1 **part);                                             // 180049338
HRESULT ShutdownProgressPart1(IProgressPart1 *part);

HRESULT CreateProximitySensor(IProximitySensor **sensor);                                       // slice 2, 18001e970
