/*++

Module Name:

    PageServices.h

Abstract:

    The subset of the ViewHosting contracts used by the 19041 calling pages.
    Addresses below are RVAs in CallingControls.dll. Slots that the pages
    never use retain their positions and return E_NOTIMPL.

--*/

#pragma once

#include <windows.h>
#include <inspectable.h>

namespace CallWindow
{
inline constexpr wchar_t FunctionsName[] =
    L"WindowsInternal.ComposableShell.Experiences.ViewHosting.CommonBindableFunctions";
inline constexpr wchar_t UtilsName[] =
    L"WindowsInternal.ComposableShell.Experiences.ViewHosting.Utils";
inline constexpr wchar_t ContainerName[] =
    L"WindowsInternal.ComposableShell.Experiences.ViewHosting.ProductShellServiceContainer";
inline constexpr wchar_t WrapperName[] =
    L"WindowsInternal.ComposableShell.Experiences.Calling.CallingShellPresenterStoreWrapper";

//
// 7B6C8 asks for this specific interface on the wrapper made by CallingControls.
// At 23F0 the page reads the store directly from the native wrapper. Never
// substitute a bare store or construct an object imitating the wrapper layout.
//
struct __declspec(uuid("17176790-7bfc-39b9-8f22-8ea5b8b9b040")) IStoreWrapper : IInspectable
{
};

struct __declspec(uuid("436c57c0-0c9c-4652-9902-2d9c10aadee0")) IContainer : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE Slot6() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE GetService(HSTRING name, IInspectable **service) = 0; // 7  85334
};

struct __declspec(uuid("da6d6ab4-2db2-3d9b-9d3a-e6f4db0656e7")) IContainerStatics : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE GetCurrent(IContainer **container) = 0;               // 6  13238
};

struct __declspec(uuid("1d6af3e1-53ac-318f-9819-24780209151a")) IDisplayController : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE SetCallView(boolean visible) = 0;                    // 6  7DAB8
};

struct GridLength
{
    double value;
    INT32 unit;
};
static_assert(sizeof(GridLength) == 16, "XAML GridLength");

struct __declspec(uuid("10c97aad-8b10-32ad-9573-7679720fa0ef")) IBindableFunctions : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE Slot6() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot7() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE NotToVisibility(boolean value, INT32 *visibility) = 0; // 8  12F650
    virtual HRESULT STDMETHODCALLTYPE Slot9() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot10() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot11() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot12() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot13() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot14() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot15() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE IsNotEmptyToVisibility(HSTRING text, INT32 *visibility) = 0; // 16  12F778
    virtual HRESULT STDMETHODCALLTYPE Slot17() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot18() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot19() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot20() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot21() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot22() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot23() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot24() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot25() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot26() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot27() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot28() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot29() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot30() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot31() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE ToGridLength(double value, GridLength *length) = 0;   // 32  12F8A4
};

struct __declspec(uuid("9ba02143-436f-32b4-a621-aa0131aaf2ff")) IUtils : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE Slot6() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot7() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot8() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot9() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot10() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot11() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot12() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot13() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot14() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot15() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot16() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot17() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot18() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot19() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot20() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot21() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot22() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot23() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot24() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot25() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot26() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot27() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot28() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot29() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot30() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot31() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot32() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot33() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot34() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE Slot35() { return E_NOTIMPL; }
    virtual HRESULT STDMETHODCALLTYPE GetHostView(IInspectable *element, IInspectable **view) = 0; // 36  6F134
};
}
