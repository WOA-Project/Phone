/*++

Module Name:

    PhoneLineClass.cpp

Abstract:

    See PhoneLineClass.h. PhoneLine.FromIdAsync is the only way to a line, so everything starts there. Windows is always asked
    first; only what it does not do comes from LineFactoryShim.dll in the phone service.

Environment:

    User mode, ARM64

--*/

#include "PhoneLineClass.h"
#include "Client.h"
#include "MethodTable.h"
#include <map>
#include <new>

namespace
{
const HRESULT NotSupported = HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);

//
// The line of each PhoneVoicemail and PhoneLineConfiguration, which do not say it themselves. Every such object came from its line,
// so an address that is used again gets its new line first.
//
SRWLOCK g_lock = SRWLOCK_INIT;

std::map<void *, GUID>& Lines()
{
    static auto& lines = *new std::map<void *, GUID>;
    return lines;
}

HRESULT RememberLine(void *object, const GUID& line)
{
    HRESULT hr = S_OK;
    AcquireSRWLockExclusive(&g_lock);
    try
    {
        Lines()[object] = line;
    }
    catch (const std::bad_alloc&)
    {
        hr = E_OUTOFMEMORY;
    }
    ReleaseSRWLockExclusive(&g_lock);
    return hr;
}

bool FindLineOf(void *object, GUID *line)
{
    AcquireSRWLockShared(&g_lock);
    const auto entry = Lines().find(object);
    const bool found = (entry != Lines().end());
    if (found)
    {
        *line = entry->second;
    }
    ReleaseSRWLockShared(&g_lock);
    return found;
}

bool IsLeftOut(HRESULT hr)
{
    return (hr == E_NOTIMPL) || (hr == NotSupported);
}

template <class Function>
Function Original(void *object, UINT slot)
{
    return reinterpret_cast<Function>(WindowsMethod(object, slot));
}

HRESULT GetLineId(void *line, GUID *id)
{
    using Method = HRESULT(STDMETHODCALLTYPE *)(void *, GUID *);
    return reinterpret_cast<Method>((*static_cast<void ***>(line))[SlotLineId])(line, id);
}

HRESULT STDMETHODCALLTYPE DialVoicemailAsync(void *voicemail, ABI::Windows::Foundation::IAsyncAction **action)
{
    const HRESULT hr = Original<decltype(&DialVoicemailAsync)>(voicemail, SlotDialVoicemailAsync)(voicemail, action);
    GUID line;
    return (IsLeftOut(hr) && FindLineOf(voicemail, &line)) ? CreateVoicemailCall(line, action) : hr;
}

//
// Windows does not say that it left this out, the answer is just "no".
//
HRESULT STDMETHODCALLTYPE GetIsVideoCallingEnabled(void *configuration, boolean *enabled)
{
    const HRESULT hr =
        Original<decltype(&GetIsVideoCallingEnabled)>(configuration, SlotIsVideoCallingEnabled)(configuration, enabled);
    GUID line;
    if (FAILED(hr) || *enabled || !FindLineOf(configuration, &line))
    {
        return hr;
    }
    int answer = 0;
    const HRESULT asked = AskPublic(FrontIsVideoCallingEnabled, &line, &answer);
    *enabled = SUCCEEDED(asked) && (answer != 0);
    return hr;
}

HRESULT RestorePart(void *line, void *part, UINT slot, void *method)
{
    GUID id;
    HRESULT hr = GetLineId(line, &id);
    if (SUCCEEDED(hr))
    {
        hr = RememberLine(part, id);
    }
    return SUCCEEDED(hr) ? ReplaceMethod(part, slot, method) : hr;
}

HRESULT STDMETHODCALLTYPE GetVoicemail(void *line, void **voicemail)
{
    const HRESULT hr = Original<decltype(&GetVoicemail)>(line, SlotLineVoicemail)(line, voicemail);
    if (SUCCEEDED(hr) && (*voicemail != nullptr))
    {
        RestorePart(line, *voicemail, SlotDialVoicemailAsync, reinterpret_cast<void *>(&DialVoicemailAsync));
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE GetLineConfiguration(void *line, void **configuration)
{
    const HRESULT hr = Original<decltype(&GetLineConfiguration)>(line, SlotLineConfiguration)(line, configuration);
    if (SUCCEEDED(hr) && (*configuration != nullptr))
    {
        RestorePart(line, *configuration, SlotIsVideoCallingEnabled, reinterpret_cast<void *>(&GetIsVideoCallingEnabled));
    }
    return hr;
}

//
// The original gives E_NOTIMPL for lines that are not cellular. The phone service answers the same for them.
//
HRESULT STDMETHODCALLTYPE GetCellularDetails(void *line, IInspectable **details)
{
    const HRESULT hr = Original<decltype(&GetCellularDetails)>(line, SlotLineCellularDetails)(line, details);
    GUID id;
    FRONT_SIM_DETAILS sim;
    if ((hr != E_NOTIMPL) || FAILED(GetLineId(line, &id)) || FAILED(AskPublic(FrontGetSimDetails, &id, &sim)))
    {
        return hr;
    }
    return CreateCellularDetails(id, details);
}

HRESULT STDMETHODCALLTYPE GetResults(void *operation, IUnknown **line)
{
    const HRESULT hr = Original<decltype(&GetResults)>(operation, SlotGetResults)(operation, line);
    if (SUCCEEDED(hr) && (*line != nullptr))
    {
        RestoreLine(*line);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE FromIdAsync(void *factory, GUID id, IUnknown **operation)
{
    const HRESULT hr = Original<decltype(&FromIdAsync)>(factory, SlotFromIdAsync)(factory, id, operation);
    if (SUCCEEDED(hr) && (*operation != nullptr))
    {
        ReplaceMethod(*operation, SlotGetResults, reinterpret_cast<void *>(&GetResults));
    }
    return hr;
}
}

//
// line: its IPhoneLine. If one of these fails, the line works as Windows made it.
//
HRESULT RestoreLine(IUnknown *line)
{
    HRESULT hr = ReplaceMethod(line, SlotLineVoicemail, reinterpret_cast<void *>(&GetVoicemail));
    if (SUCCEEDED(hr))
    {
        hr = ReplaceMethod(line, SlotLineCellularDetails, reinterpret_cast<void *>(&GetCellularDetails));
    }
    return SUCCEEDED(hr)
               ? ReplaceMethod(line, SlotLineConfiguration, reinterpret_cast<void *>(&GetLineConfiguration))
               : hr;
}

HRESULT RestoreFactory(IUnknown *factory)
{
    IPhoneLineStatics *statics;
    HRESULT hr = factory->QueryInterface(__uuidof(IPhoneLineStatics), reinterpret_cast<void **>(&statics));
    if (SUCCEEDED(hr))
    {
        hr = ReplaceMethod(statics, SlotFromIdAsync, reinterpret_cast<void *>(&FromIdAsync));
        statics->Release();
    }
    return hr;
}
