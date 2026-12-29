/*++

Module Name:

    DiagnosisText.h

Abstract:

    The texts of the diagnostics. They come as XML, with a title and a description in it.

Environment:

    User mode, ARM64

--*/

#pragma once

#include <windows.h>
#include <string>

struct DiagnosisText
{
    std::wstring Title;
    std::wstring Description;
};

//
// Both texts are empty if the XML is not a complete one. Needs COM.
//
DiagnosisText ReadDiagnosisText(PCWSTR xml);
