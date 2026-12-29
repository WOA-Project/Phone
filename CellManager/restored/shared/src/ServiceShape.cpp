/*++

Module Name:

    ServiceShape.cpp

Abstract:

    Finds out what the running phone service expects of a line.

    The build number is enough up to 23595. After that monthly updates changed the service
    within one build, so the service itself is examined: it names its functions in its trace
    data. Checked with 49 public versions from 19041 to 28000, and with 29617 to 29712.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "PhoneWnfPublisher.h"
#include "LineShim.h"

namespace
{
ULONG GetBuildNumber()
{
    OSVERSIONINFOW version = {sizeof(version)};
    const auto rtlGetVersion = reinterpret_cast<LONG(WINAPI *)(OSVERSIONINFOW *)>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    return ((rtlGetVersion != nullptr) && (rtlGetVersion(&version) == 0)) ? version.dwBuildNumber : 0;
}

bool ContainsBytes(HMODULE module, const char *text, size_t size)
{
    const BYTE *base = reinterpret_cast<const BYTE *>(module);
    const auto headers = reinterpret_cast<const IMAGE_NT_HEADERS *>(
        base + reinterpret_cast<const IMAGE_DOS_HEADER *>(base)->e_lfanew);
    const IMAGE_SECTION_HEADER *section = IMAGE_FIRST_SECTION(headers);

    for (WORD i = 0; i < headers->FileHeader.NumberOfSections; i++, section++)
    {
        if ((strncmp(reinterpret_cast<const char *>(section->Name), ".rdata", sizeof(section->Name)) != 0) ||
            (section->Misc.VirtualSize < size))
        {
            continue;
        }

        const BYTE *position = base + section->VirtualAddress;
        const BYTE *last = position + section->Misc.VirtualSize - size;
        while ((position <= last) &&
               ((position = static_cast<const BYTE *>(memchr(position, text[0], last - position + 1))) != nullptr))
        {
            if (memcmp(position, text, size) == 0)
            {
                return true;
            }
            position++;
        }
    }
    return false;
}

bool ContainsText(HMODULE module, const char *text)
{
    return ContainsBytes(module, text, strlen(text) + 1);
}
}

//
// Builds 25300 to 26052 do not, 26080 and later do.
//
bool ServicePublishesCallStatus()
{
    const HMODULE service = GetModuleHandleW(L"PhoneService.dll");
    return (service == nullptr) ||
           ContainsBytes(service, reinterpret_cast<const char *>(&WNF_PHN_CALL_STATUS), sizeof(WNF_PHN_CALL_STATUS));
}

ServiceShape GetServiceShape()
{
    const ULONG build = GetBuildNumber();
    if (build == 0)
    {
        return ServiceUnknown;
    }
    if (build < 20150)
    {
        return ServiceOld;
    }

    const HMODULE service = GetModuleHandleW(L"PhoneService.dll");
    if ((service == nullptr) || !ContainsText(service, "PhoneController::AcceptIncoming"))
    {
        return ServiceUnknown;
    }
    if (ContainsText(service, "PhoneController::GetSpecialNumberList"))
    {
        return ContainsText(service, "PhoneController::ActivateVisualVoicemail") ? ServiceExtended : ServiceNoMailbox;
    }
    if (!ContainsText(service, "PhoneController::Conference"))
    {
        return ServiceReduced;
    }
    if (ContainsText(service, "PhoneTonesPlayer::PlayDtmf"))
    {
        return ServiceNoCodes;
    }
    return ContainsText(service, "PhoneController::_OnAssociatedDevicesChanged") ? ServiceMiddle : ServiceEarlyMiddle;
}
