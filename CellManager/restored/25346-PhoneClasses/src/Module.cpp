/*++

Module Name:

    Module.cpp

Abstract:

    PhoneClasses.dll stands in front of PhoneOm.dll of Windows for the class Windows.ApplicationModel.Calls.PhoneLine. The factory
    is the one of Windows, see PhoneLineClass.cpp.

Environment:

    User mode, ARM64

--*/

#include "PhoneLineClass.h"
#include "MethodTable.h"
#include <activation.h>

STDAPI DllGetActivationFactory(HSTRING name, IActivationFactory **factory)
{
    static const auto windowsFunction = reinterpret_cast<decltype(&DllGetActivationFactory)>(
        GetProcAddress(LoadWindowsModule(L"PhoneOm.dll"), "DllGetActivationFactory"));
    if (windowsFunction == nullptr)
    {
        *factory = nullptr;
        return CLASS_E_CLASSNOTAVAILABLE;
    }
    const HRESULT hr = windowsFunction(name, factory);
    if (SUCCEEDED(hr) && SUCCEEDED(RestoreFactory(*factory)))
    {
        StayLoaded();
    }
    return hr;
}

STDAPI DllCanUnloadNow()
{
    return S_FALSE;
}
