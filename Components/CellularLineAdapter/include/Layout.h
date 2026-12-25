/*++

Module Name:

    Layout.h

Abstract:

    Which of the three service layouts a PhoneService.dll has.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include <windows.h>
#include <string.h>

enum ServiceLayout
{
    LayoutUnknown,
    LayoutFull,
    LayoutMiddle,
    LayoutReduced
};

/*++

Routine Description:

    Updates changed the layout within one build number, so the loaded service itself is
    examined: it names its methods in its trace data. Checked against 49 public versions from
    19041 to 28000 and against 29712.

--*/

inline ServiceLayout
GetServiceLayout(HMODULE service)
{
    if (!service)
    {
        return LayoutUnknown;
    }
    BYTE *base = reinterpret_cast<BYTE *>(service);
    IMAGE_NT_HEADERS *headers = reinterpret_cast<IMAGE_NT_HEADERS *>(
        base + reinterpret_cast<IMAGE_DOS_HEADER *>(base)->e_lfanew);
    IMAGE_SECTION_HEADER *section = IMAGE_FIRST_SECTION(headers);
    auto contains = [&](const char *text)
    {
        size_t length = strlen(text) + 1;
        for (WORD i = 0; i < headers->FileHeader.NumberOfSections; i++)
        {
            if (strncmp(reinterpret_cast<char *>(section[i].Name), ".rdata", 8) ||
                section[i].Misc.VirtualSize < length)
            {
                continue;
            }
            const BYTE *p = base + section[i].VirtualAddress;
            const BYTE *end = p + section[i].Misc.VirtualSize - length;
            while (p <= end &&
                   (p = static_cast<const BYTE *>(memchr(p, text[0], end - p + 1))) != nullptr)
            {
                if (!memcmp(p, text, length))
                {
                    return true;
                }
                p++;
            }
        }
        return false;
    };
    //
    // Every layout has this name. Without it the module is not one this file knows about.
    //
    if (!contains("PhoneController::AcceptIncoming"))
    {
        return LayoutUnknown;
    }
    if (contains("PhoneController::GetSpecialNumberList"))
    {
        return LayoutFull;
    }
    if (contains("PhoneController::Conference"))
    {
        return LayoutMiddle;
    }
    return LayoutReduced;
}
