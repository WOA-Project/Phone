/*++

Module Name:

    OlderPrograms.cpp

Abstract:

    What programs of the phone builds need on top of the recovered PhoneOm.dll
    (CellManager\restored\PhoneOm, compiled into this one without any change).

    They were built for the structures of 19041. Windows made these shorter, first in 26100 and
    then again in the monthly updates, and the recovered PhoneOm.dll hands out what Windows gives.
    Here they get back the form of 19041. What Windows does not say any more comes from the line
    packages, as far as those tell it, and is zero otherwise.

Environment:

    User mode, ARM64

--*/

#include "Client.h"
#include "CallVerbs.h"

// The recovered headers have a LineInfo of their own
#define LineInfo OlderLineInfo
#include "Layouts.h"
#undef LineInfo
#include <initializer_list>
#include <intrin.h>

namespace
{
const size_t ReducedCallInfoSize = 6124;
const size_t ReducedLineInfoSize = 1480;
const size_t MiddleLineInfoSize = 1616;
const size_t ReducedServiceInfoSize = 312;
const size_t CallCountsSize = 48;
const size_t ReducedCallCountsSize = 44;

const HRESULT UnknownLayout = HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);

template <class... Arguments>
HRESULT AskWindows(PCSTR name, Arguments... arguments)
{
    const auto function = WindowsFunction<HRESULT(STDAPICALLTYPE *)(Arguments...)>(name);
    return (function != nullptr) ? function(arguments...) : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
}

//
// Files of Windows itself that find this module by its name expect what the one of Windows does.
// The driver store is below System32, but what is there came with a driver package.
//
bool IsPartOfWindows(const void *address)
{
    HMODULE module;
    WCHAR path[MAX_PATH];
    WCHAR system[MAX_PATH];
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            static_cast<LPCWSTR>(address), &module))
    {
        return false;
    }
    const DWORD length = GetModuleFileNameW(module, path, ARRAYSIZE(path));
    const UINT folder = GetSystemDirectoryW(system, ARRAYSIZE(system));
    WCHAR *name = ((length != 0) && (length < ARRAYSIZE(path))) ? wcsrchr(path, L'\\') : nullptr;
    if ((name == nullptr) || (folder == 0) || (folder >= ARRAYSIZE(system)))
    {
        return false;
    }
    *name = 0;
    return _wcsicmp(path, system) == 0;
}

#define PASS_TO_WINDOWS(name, ...)                                                                                     \
    if (IsPartOfWindows(_ReturnAddress()))                                                                             \
    {                                                                                                                  \
        return AskWindows(name, __VA_ARGS__);                                                                          \
    }

HRESULT ConvertCall(const BYTE *source, size_t size, BYTE *call)
{
    if ((size == CallInfoSize) || (size == LongCallInfoSize))
    {
        memcpy(call, source, CallInfoSize);
        return S_OK;
    }
    if (size != ReducedCallInfoSize)
    {
        return UnknownLayout;
    }

    memset(call, 0, CallInfoSize);
    for (const FieldMove &move : CallInfoMoves)
    {
        memcpy(call + move.to, source + move.from, move.size);
    }

    PhoneRecords::RestoreCallVerbs(source, call);
    return S_OK;
}

//
// Replaces an array that Windows has allocated. Its size tells the layout.
//
HRESULT ConvertCalls(void **calls, UINT count)
{
    if ((*calls == nullptr) || (count == 0))
    {
        return S_OK;
    }
    const size_t size = LocalSize(*calls) / count;
    if (size == CallInfoSize)
    {
        return S_OK;
    }
    BYTE *converted = static_cast<BYTE *>(LocalAlloc(LMEM_FIXED, count * CallInfoSize));
    HRESULT hr = (converted != nullptr) ? S_OK : E_OUTOFMEMORY;
    for (UINT i = 0; SUCCEEDED(hr) && (i < count); i++)
    {
        hr = ConvertCall(static_cast<const BYTE *>(*calls) + i * size, size, converted + i * CallInfoSize);
    }
    LocalFree(*calls);
    *calls = SUCCEEDED(hr) ? converted : nullptr;
    if (FAILED(hr))
    {
        LocalFree(converted);
    }
    return hr;
}

//
// The fields that a shorter structure of Windows does not have
//
void TakeFromLine(BYTE *info, const BYTE *known, size_t offset, size_t size)
{
    memcpy(info + offset, known + offset, size);
}
}

extern "C"
{
DECLSPEC_NOINLINE HRESULT STDAPICALLTYPE OlderGetCallInfo(const int *id, void *info)
{
    PASS_TO_WINDOWS("PhoneGetCallInfo", id, info);
    if ((id == nullptr) || (info == nullptr))
    {
        return E_POINTER;
    }
    OutputBuffer buffer;
    const HRESULT hr = AskWindows("PhoneGetCallInfo", id, static_cast<void *>(buffer.bytes));
    if (FAILED(hr))
    {
        return hr;
    }
    for (const size_t size : {LongCallInfoSize, CallInfoSize, ReducedCallInfoSize})
    {
        if (buffer.EndsAt(size))
        {
            return ConvertCall(buffer.bytes, size, static_cast<BYTE *>(info));
        }
    }
    return UnknownLayout;
}

DECLSPEC_NOINLINE HRESULT STDAPICALLTYPE OlderGetCallCounts(void *counts)
{
    PASS_TO_WINDOWS("PhoneGetCallCounts", counts);
    if (counts == nullptr)
    {
        return E_POINTER;
    }
    OutputBuffer buffer;
    const HRESULT hr = AskWindows("PhoneGetCallCounts", static_cast<void *>(buffer.bytes));
    return FAILED(hr) ? hr : ConvertLayout(buffer, counts, CallCountsSize, ReducedCallCountsSize, CallCountMoves);
}

//
// The counts can be missing. The caller frees the array with PhoneFreeCallInfo.
//
DECLSPEC_NOINLINE HRESULT STDAPICALLTYPE OlderGetState(void **calls, UINT *count, void *counts)
{
    PASS_TO_WINDOWS("PhoneGetState", calls, count, counts);
    if ((calls == nullptr) || (count == nullptr))
    {
        return E_POINTER;
    }
    *calls = nullptr;
    *count = 0;
    OutputBuffer buffer;
    HRESULT hr = AskWindows("PhoneGetState", calls, count, static_cast<void *>(buffer.bytes));
    if (SUCCEEDED(hr))
    {
        hr = ConvertCalls(calls, *count);
    }
    if (SUCCEEDED(hr) && (counts != nullptr))
    {
        hr = ConvertLayout(buffer, counts, CallCountsSize, ReducedCallCountsSize, CallCountMoves);
    }
    if (FAILED(hr))
    {
        LocalFree(*calls);
        *calls = nullptr;
        *count = 0;
    }
    return hr;
}

void STDAPICALLTYPE OlderFreeCallInfo(void *calls, UINT)
{
    LocalFree(calls);
}

DECLSPEC_NOINLINE HRESULT STDAPICALLTYPE OlderGetProviderLineInfo(const GUID *line, void *info)
{
    PASS_TO_WINDOWS("PhoneGetProviderLineInfo", line, info);
    if (info == nullptr)
    {
        return E_POINTER;
    }
    OutputBuffer buffer;
    HRESULT hr = AskWindows("PhoneGetProviderLineInfo", line, static_cast<void *>(buffer.bytes));
    if (FAILED(hr))
    {
        return hr;
    }
    const bool middle = ConvertNewLayout(buffer, info, LineInfoSize, MiddleLineInfoSize, MiddleLineInfoMoves);
    if (!middle)
    {
        hr = ConvertLayout(buffer, info, LineInfoSize, ReducedLineInfoSize, LineInfoMoves);
        if (FAILED(hr) || buffer.EndsAt(LineInfoSize))
        {
            return hr;
        }
    }

    BYTE *const bytes = static_cast<BYTE *>(info);
    alignas(8) BYTE known[LineInfoSize];
    GUID id;
    if (SUCCEEDED(FindLine(line, &id)) && SUCCEEDED(AskInternal(FrontGetLineInfo, &id, known)))
    {
        TakeFromLine(bytes, known, 128, 128); // number of the voicemail
        TakeFromLine(bytes, known, 272, 4);   // messages waiting
        TakeFromLine(bytes, known, 408, 8);   // visual voicemail
        if (!middle)
        {
            TakeFromLine(bytes, known, 276, 132); // call forwarding
            TakeFromLine(bytes, known, 1736, 20);
        }
        return S_OK;
    }

    //
    // A line of an app: what the service of 19564 starts with
    //
    const int notConnected = 4;
    const int notSet = -1;
    memcpy(bytes + 412, &notConnected, sizeof(notConnected));
    if (!middle)
    {
        memcpy(bytes + 1736, &notSet, sizeof(notSet));
    }
    return S_OK;
}

DECLSPEC_NOINLINE HRESULT STDAPICALLTYPE OlderGetProviderLineServiceInfo(const GUID *line, void *info)
{
    PASS_TO_WINDOWS("PhoneGetProviderLineServiceInfo", line, info);
    if (info == nullptr)
    {
        return E_POINTER;
    }
    OutputBuffer buffer;
    HRESULT hr = AskWindows("PhoneGetProviderLineServiceInfo", line, static_cast<void *>(buffer.bytes));
    if (SUCCEEDED(hr))
    {
        hr = ConvertLayout(buffer, info, ServiceInfoSize, ReducedServiceInfoSize, ServiceInfoMoves);
    }
    if (FAILED(hr) || buffer.EndsAt(ServiceInfoSize))
    {
        return hr;
    }

    //
    // Bit 2 of the value before says that the line supports call forwarding. CallsSettings.dll then
    // asks for its state, and gives up on every setting of the SIM if that fails.
    //
    BYTE *const bytes = static_cast<BYTE *>(info);
    alignas(8) BYTE known[ServiceInfoSize];
    GUID id;
    if (SUCCEEDED(FindLine(line, &id)) && SUCCEEDED(AskInternal(FrontGetLineServiceInfo, &id, known)))
    {
        TakeFromLine(bytes, known, 288, 4);
    }
    else
    {
        *reinterpret_cast<DWORD *>(bytes + 284) &= ~4u;
    }
    return S_OK;
}

//
// The reduced service numbers the actions in another way and knows fewer.
//
DECLSPEC_NOINLINE HRESULT STDAPICALLTYPE OlderGetAvailableActions(const int *id, int *actions, UINT *count)
{
    PASS_TO_WINDOWS("PhoneGetAvailableActions", id, actions, count);
    const UINT ActionCount = 39;
    static const BYTE Reduced[] = {0,  1,  2,  3,  4,  5,  6,  7,  8,  11,  12,
                                   13, 14, 15, 16, 17, 18, 19, 37, 38, 0xFF};
    if ((id == nullptr) || (actions == nullptr) || (count == nullptr))
    {
        return E_POINTER;
    }
    int found[ActionCount] = {};
    int all[ActionCount] = {};
    UINT known = ActionCount;
    const HRESULT hr = AskWindows("PhoneGetAvailableActions", id, static_cast<int *>(found), &known);
    if (FAILED(hr))
    {
        return hr;
    }
    if (known == ActionCount)
    {
        memcpy(all, found, sizeof(all));
    }
    else if (known == ARRAYSIZE(Reduced))
    {
        for (UINT i = 0; i < known; i++)
        {
            if (Reduced[i] < ActionCount)
            {
                all[Reduced[i]] = found[i];
            }
        }
    }
    else
    {
        return UnknownLayout;
    }
    *count = min(*count, ActionCount);
    memcpy(actions, all, *count * sizeof(int));
    return S_OK;
}

//
// The recovered function looks for the id of a call at the start of its record, where the name of the
// caller is. PhoneOm.dll of 19041 compares the value at 3044, so without the function of Windows the
// recovered one never finds a call. It is left as it is, and this does the same with the right place.
//
HRESULT STDAPICALLTYPE OlderGetCallsInConference(const DWORD *conference, void **calls, UINT *count)
{
    const size_t CallIdOffset = 3044;
    if ((conference == nullptr) || (calls == nullptr) || (count == nullptr))
    {
        return E_POINTER;
    }
    if (FindWindowsFunction("PhoneGetCallsInConference") != nullptr)
    {
        const HRESULT hr = AskWindows("PhoneGetCallsInConference", conference, calls, count);
        return SUCCEEDED(hr) ? ConvertCalls(calls, *count) : hr;
    }

    void *all = nullptr;
    UINT allCount = 0;
    HRESULT hr = AskWindows("PhoneGetState", &all, &allCount, static_cast<void *>(nullptr));
    if (SUCCEEDED(hr))
    {
        hr = ConvertCalls(&all, allCount);
    }
    if (FAILED(hr))
    {
        LocalFree(all);
        return hr;
    }

    DWORD members[ServerCount][16] = {};
    DWORD memberCounts[ServerCount] = {};
    for (UINT server = 0; server < ServerCount; server++)
    {
        const HRESULT asked = AskServer(server, PhoneFrontInternal_v1_0_c_ifspec, FrontGetConferenceCalls,
                                        *conference, &memberCounts[server], members[server]);
        memberCounts[server] = SUCCEEDED(asked) ? min(memberCounts[server], ARRAYSIZE(members[server])) : 0;
    }

    BYTE *const records = static_cast<BYTE *>(all);
    UINT found = 0;
    for (UINT i = 0; i < allCount; i++)
    {
        const BYTE *const record = records + i * CallInfoSize;
        DWORD id;
        memcpy(&id, record + CallIdOffset, sizeof(id));
        bool isMember = false;
        for (UINT server = 0; server < ServerCount; server++)
        {
            for (DWORD member = 0; member < memberCounts[server]; member++)
            {
                isMember = isMember || (members[server][member] == id);
            }
        }
        if (isMember)
        {
            memmove(records + found * CallInfoSize, record, CallInfoSize);
            found++;
        }
    }
    if (found == 0)
    {
        LocalFree(all);
        return E_FAIL;
    }
    *calls = all;
    *count = found;
    return S_OK;
}

//
// The parameters grew by a text at 16, which the callers of the old functions do not have.
//
HRESULT AcceptWith(PCSTR name, const void *parameters)
{
    alignas(8) BYTE longer[2048] = {};
    if (parameters == nullptr)
    {
        return E_POINTER;
    }
    memcpy(longer, parameters, 16);
    return AskWindows(name, static_cast<const void *>(longer));
}

DECLSPEC_NOINLINE HRESULT STDAPICALLTYPE OlderAcceptIncomingEx(const void *parameters)
{
    PASS_TO_WINDOWS("PhoneAcceptIncomingEx", parameters);
    return AcceptWith("PhoneAcceptIncomingEx", parameters);
}

DECLSPEC_NOINLINE HRESULT STDAPICALLTYPE OlderDropAcceptEx(const void *parameters)
{
    PASS_TO_WINDOWS("PhoneDropAcceptEx", parameters);
    return AcceptWith("PhoneDropAcceptEx", parameters);
}

//
// Only phones had these two. The PIN2 went from the app that asks for it to the SIM contacts through
// the phone service, and no build at hand shows how. The callers give up on the fixed dialling
// numbers and carry on.
//
HRESULT STDAPICALLTYPE PhoneSimGetPin2(void *, const GUID *, BOOL, WCHAR *pin2, UINT size)
{
    if ((pin2 != nullptr) && (size != 0))
    {
        *pin2 = 0;
    }
    return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
}

HRESULT STDAPICALLTYPE PhoneSimNotifyPin2Available(const GUID *, UINT, const WCHAR *)
{
    return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
}
}
