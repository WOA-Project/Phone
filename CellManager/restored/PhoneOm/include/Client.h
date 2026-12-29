/*++

Module Name:

    Client.h

Abstract:

    How PhoneOm.dll gets its answers: from the PhoneOm.dll of Windows for everything that one still
    has, and otherwise from LineFactoryShim.dll in the phone service (rpc\PhoneFront.idl).

Environment:

    User mode, ARM64

--*/

#pragma once
#include "PhoneFunctions.h"
#include "PhoneFrontTypes.h"
#include "PhoneFront_h.h"
#include "PhoneFrontPublic_h.h"

const HRESULT NotInitialized = HRESULT_FROM_WIN32(ERROR_NOT_READY);
const HRESULT NotPossible = HRESULT_FROM_WIN32(ERROR_INVALID_OPERATION);
const HRESULT NotFound = HRESULT_FROM_WIN32(ERROR_NOT_FOUND);

bool IsInitialized();

//
// Windows.cpp. Null: it does not have the function.
//
FARPROC FindWindowsFunction(PCSTR name);

template <class Function>
Function WindowsFunction(PCSTR name)
{
    return reinterpret_cast<Function>(reinterpret_cast<void *>(FindWindowsFunction(name)));
}

//
// Leaves the function that uses it with the answer of Windows, if it can give one.
//
#define RETURN_IF_WINDOWS_HAS(name, ...)                                                                               \
    static const auto windowsFunction = WindowsFunction<decltype(&name)>(#name);                                       \
    if (windowsFunction != nullptr)                                                                                    \
    {                                                                                                                  \
        return windowsFunction(__VA_ARGS__);                                                                           \
    }

//
// Server.cpp. Each package of lines can have a server, and a line or call belongs to one of them.
//
const UINT ServerCount = 2;
extern PSID g_serverAccount; // null: LOCAL SERVICE, as the phone service

HRESULT ConnectServer(UINT server, RPC_IF_HANDLE interfaceSpec, handle_t *binding);
bool IsServerGone(HRESULT hr);
bool ShouldAskNext(HRESULT hr);

//
// An exception of the RPC runtime becomes its error code.
//
template <class... Parameters, class... Arguments>
HRESULT CallRemote(HRESULT (*function)(Parameters...), Arguments... arguments)
{
    HRESULT hr;
    __try
    {
        hr = function(arguments...);
    }
    __except (RpcExceptionFilter(GetExceptionCode()))
    {
        hr = HRESULT_FROM_WIN32(GetExceptionCode());
    }
    return hr;
}

template <class... Parameters, class... Arguments>
HRESULT AskServer(UINT server, RPC_IF_HANDLE interfaceSpec, HRESULT (*function)(handle_t, Parameters...),
                  Arguments... arguments)
{
    handle_t binding = nullptr;
    HRESULT hr = ConnectServer(server, interfaceSpec, &binding);
    if (SUCCEEDED(hr))
    {
        hr = CallRemote(function, binding, static_cast<Parameters>(arguments)...);
        RpcBindingFree(&binding);
    }
    return hr;
}

//
// Asks one server after the other until one knows the line or call. If none does, the first error
// of a server that is there is the answer.
//
template <class... Parameters, class... Arguments>
HRESULT Ask(RPC_IF_HANDLE interfaceSpec, HRESULT (*function)(handle_t, Parameters...), Arguments... arguments)
{
    HRESULT answer = S_OK;
    for (UINT server = 0; server < ServerCount; server++)
    {
        const HRESULT hr = AskServer(server, interfaceSpec, function, arguments...);
        if (!ShouldAskNext(hr))
        {
            return hr;
        }
        if ((server == 0) || IsServerGone(answer))
        {
            answer = hr;
        }
    }
    return answer;
}

template <class... Parameters, class... Arguments>
HRESULT AskInternal(HRESULT (*function)(handle_t, Parameters...), Arguments... arguments)
{
    return Ask(PhoneFrontInternal_v1_0_c_ifspec, function, arguments...);
}

template <class... Parameters, class... Arguments>
HRESULT AskPublic(HRESULT (*function)(handle_t, Parameters...), Arguments... arguments)
{
    return Ask(PhoneFrontPublic_v1_0_c_ifspec, function, arguments...);
}

//
// Lines.cpp. A null pointer is the line that calls go out on.
//
HRESULT FindLine(const GUID *line, GUID *found);
