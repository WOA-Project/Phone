/*++

Module Name:

    Module.cpp

Abstract:

    CallNotice.dll stands in front of TelephonyInteractiveUser.dll of Windows for the class of the notice for incoming calls.

Environment:

    User mode, ARM64

--*/

#include "CallNotice.h"
#include "MethodTable.h"

STDAPI DllGetClassObject(REFCLSID classId, REFIID iid, void **object)
{
    static const auto windowsFunction = reinterpret_cast<decltype(&DllGetClassObject)>(
        GetProcAddress(LoadWindowsModule(L"TelephonyInteractiveUser.dll"), "DllGetClassObject"));
    if (windowsFunction == nullptr)
    {
        *object = nullptr;
        return CLASS_E_CLASSNOTAVAILABLE;
    }
    const HRESULT hr = windowsFunction(classId, iid, object);
    if (SUCCEEDED(hr) && SUCCEEDED(RestoreNotice(static_cast<IUnknown *>(*object))))
    {
        StayLoaded();
    }
    return hr;
}

STDAPI DllCanUnloadNow()
{
    return S_FALSE;
}
