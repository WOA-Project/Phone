/*++

Module Name:

    ResourceText.h

Abstract:

    The texts of the presenters by the name of their resource ("IDS_..."). The object that finds
    them belongs to slice 4-video-dialog, which implements these.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <hstring.h>
#include "Text.h"

HRESULT LoadResourceText(PCWSTR name, Text *text);      // 1800516b8
HRESULT LoadResourceText(PCWSTR name, HSTRING *text);   // 180051610
