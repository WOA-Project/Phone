/*++

Module Name:

    CallNotice.cpp

Abstract:

    See CallNotice.h.

Environment:

    User mode, ARM64

--*/

#include "CallNotice.h"
#include "Client.h"
#include "MethodTable.h"
#include <activation.h>

namespace
{
const UINT SlotCreateInstance = 3; // IClassFactory
const UINT SlotFormatText = 11;    // IncomingCallToastStatics::_FormatIncomingCallToastXml
const UINT MaximumText = 512;

using FormatMethod = HRESULT(STDMETHODCALLTYPE *)(void *notice, PCWSTR remoteId, PCWSTR name, PCWSTR logo, PCWSTR branding,
                                                  const void *call, PCWSTR picture, PCWSTR sound, PCWSTR actions, void *text);

//
// The original asked for logo and text once per notice, and went on without them if there were none.
//
HRESULT STDMETHODCALLTYPE FormatText(void *notice, PCWSTR remoteId, PCWSTR name, PCWSTR logo, PCWSTR branding,
                                     const void *call, PCWSTR picture, PCWSTR sound, PCWSTR actions, void *text)
{
    WCHAR ownLogo[MaximumText] = L"";
    WCHAR ownBranding[MaximumText] = L"";
    CallLine line;
    const bool isEmpty = ((logo == nullptr) || (*logo == L'\0')) && ((branding == nullptr) || (*branding == L'\0'));
    if (isEmpty && (call != nullptr) && FindCallLine(call, &line))
    {
        const UINT size = MaximumText;
        if (SUCCEEDED(AskPublic(FrontGetPlaceText, LinePlaceText | line.Kind, &line.Id, size, static_cast<PWSTR>(ownBranding))))
        {
            branding = ownBranding;
        }
        if (SUCCEEDED(AskPublic(FrontGetPlaceText, LinePlaceLogo | line.Kind, &line.Id, size, static_cast<PWSTR>(ownLogo))))
        {
            logo = ownLogo;
        }
    }
    return reinterpret_cast<FormatMethod>(WindowsMethod(notice, SlotFormatText))(notice, remoteId, name, logo, branding, call,
                                                                                 picture, sound, actions, text);
}

ULONG FindFunctionStart(const void *code)
{
    ULONG_PTR base;
    const RUNTIME_FUNCTION *entry = RtlLookupFunctionEntry(reinterpret_cast<ULONG_PTR>(code), &base, nullptr);
    return (entry != nullptr) ? entry->BeginAddress : 0;
}

//
// Whether the method is the expected one: it uses the text that the notice starts with. The address of a text is made by ADRP and
// ADD.
//
bool IsFormatMethod(const void *method)
{
    static const WCHAR Start[] = L"<toast scenario=\"incomingCall\"";
    const size_t MaximumCode = 0x400;

    HMODULE module;
    MEMORY_BASIC_INFORMATION memory;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            static_cast<PCWSTR>(method), &module) ||
        (VirtualQuery(method, &memory, sizeof(memory)) == 0))
    {
        return false;
    }
    const DWORD *code = static_cast<const DWORD *>(method);
    const ULONG start = FindFunctionStart(method);
    const DWORD *codeEnd =
        reinterpret_cast<const DWORD *>(static_cast<const BYTE *>(memory.BaseAddress) + memory.RegionSize) - 1;
    for (size_t i = 0; (i < MaximumCode) && (code + i < codeEnd) && (FindFunctionStart(code + i) == start); i++)
    {
        const DWORD adrp = code[i];
        const DWORD add = code[i + 1];
        if (((adrp & 0x9f000000) != 0x90000000) || ((add & 0xffc00000) != 0x91000000) || (((add >> 5) & 31) != (adrp & 31)))
        {
            continue;
        }
        const LONGLONG pages = static_cast<LONGLONG>(static_cast<ULONGLONG>(((adrp >> 3) & 0x1ffffc) | ((adrp >> 29) & 3)) << 43) >> 31;
        const BYTE *text = reinterpret_cast<const BYTE *>((reinterpret_cast<ULONG_PTR>(code + i) & ~0xfffull) + pages) +
                           ((add >> 10) & 0xfff);
        if ((VirtualQuery(text, &memory, sizeof(memory)) != 0) && (memory.AllocationBase == module) &&
            (memory.State == MEM_COMMIT) && ((memory.Protect & (PAGE_NOACCESS | PAGE_GUARD)) == 0) &&
            (text + sizeof(Start) <= static_cast<const BYTE *>(memory.BaseAddress) + memory.RegionSize) &&
            (memcmp(text, Start, sizeof(Start) - sizeof(WCHAR)) == 0))
        {
            return true;
        }
    }
    return false;
}

//
// The method belongs to the first part of the object, the one that is its own factory.
//
void RestoreObject(IUnknown *object)
{
    IActivationFactory *notice;
    if (SUCCEEDED(object->QueryInterface(__uuidof(IActivationFactory), reinterpret_cast<void **>(&notice))))
    {
        void **methods = *reinterpret_cast<void ***>(notice);
        if ((methods[SlotFormatText] == reinterpret_cast<void *>(&FormatText)) || IsFormatMethod(methods[SlotFormatText]))
        {
            ReplaceMethod(notice, SlotFormatText, reinterpret_cast<void *>(&FormatText));
        }
        notice->Release();
    }
}

HRESULT STDMETHODCALLTYPE CreateInstance(void *classFactory, IUnknown *outer, REFIID iid, void **object)
{
    using Method = HRESULT(STDMETHODCALLTYPE *)(void *, IUnknown *, REFIID, void **);
    const HRESULT hr =
        reinterpret_cast<Method>(WindowsMethod(classFactory, SlotCreateInstance))(classFactory, outer, iid, object);
    if (SUCCEEDED(hr) && (*object != nullptr))
    {
        RestoreObject(static_cast<IUnknown *>(*object));
    }
    return hr;
}
}

HRESULT RestoreNotice(IUnknown *classFactory)
{
    IClassFactory *factory;
    HRESULT hr = classFactory->QueryInterface(IID_PPV_ARGS(&factory));
    if (SUCCEEDED(hr))
    {
        hr = ReplaceMethod(factory, SlotCreateInstance, reinterpret_cast<void *>(&CreateInstance));
        factory->Release();
    }
    return hr;
}
