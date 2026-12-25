/*++

Module Name:

    RcsPresence.h

Abstract:

    The WinRT class of the modem for presence (IR.94), as the 19564 service used it. For
    Presence.cpp and its test.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include <windows.h>
#include <inspectable.h>
#include <windows.foundation.h>

namespace
{
namespace Foundation = ABI::Windows::Foundation;
const WCHAR classService[] = L"Windows.Phone.Restricted.Cellular.RcsPresence.RcsPresenceService";
const WCHAR classAddress[] = L"Windows.Phone.Restricted.Cellular.RcsPresence.RcsAddress";
const WCHAR classDescription[] =
    L"Windows.Phone.Restricted.Cellular.RcsPresence.RcsServiceDescription";
const WCHAR callService[] = L"org.3gpp.urn:urn-7:3gpp-service.ims.icsi.mmtel";
const int mediaVoice = 1, mediaVideo = 2;

//
// The class of the modem
//

struct __declspec(uuid("416437de-e78b-44c9-990f-7ede1f2a0c91")) ServiceDescription : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE
    get_ServiceId(HSTRING *value) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    put_ServiceId(HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    get_Description(HSTRING *value) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    put_Description(HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    get_Version(HSTRING *value) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    put_Version(HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    get_MediaCapabilities(int *value) = 0; // 12
    virtual HRESULT STDMETHODCALLTYPE
    put_MediaCapabilities(int value) = 0;
};

struct __declspec(uuid("ce17a39b-2e8b-41af-b5a9-5cb072cc373c")) ServiceTuple : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE
    get_ServiceDescription(ServiceDescription **value) = 0; // 6
};

struct __declspec(uuid("6b336388-e48d-53ba-b01d-285a80837073")) TupleView : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE
    GetAt(unsigned index,
          ServiceTuple **item) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    get_Size(unsigned *size) = 0;
};

struct __declspec(uuid("024fd9e5-c187-4a69-9225-5774404ea1f3")) ReceivedArguments : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE
    get_Address(IInspectable **value) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    get_Tuples(TupleView **value) = 0;
};

struct __declspec(uuid("1f062f50-8973-4cb9-be29-dfa18ad1cac4")) RequestedArguments : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE
    get_Reason(int *value) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    get_NetworkType(int *value) = 0;
};

struct __declspec(uuid("ece4fa8c-c015-42d1-a77c-35171f4684e1")) Address : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE
    get_Uri(Foundation::IUriRuntimeClass **value) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    put_Uri(Foundation::IUriRuntimeClass *value) = 0;
};

struct __declspec(uuid("b7ebcf86-6640-4bb4-8192-feb1baa17872")) Response : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE
    get_Code(int *value) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    get_Phrase(HSTRING *value) = 0;
};

template <class T> struct Operation : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE
    put_Completed(IUnknown *handler) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    get_Completed(IUnknown **handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    GetResults(T *result) = 0;
};

struct __declspec(uuid("9394d478-7c0b-4493-9b99-3a1d9244981d")) PresenceService : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE
    PublishCapabilitiesAsync(HSTRING reserved,
                             IInspectable *descriptions,
                             Operation<Response *> **operation) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    add_PublishCapabilitiesRequested(IUnknown *handler,
                                     EventRegistrationToken *token) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    remove_PublishCapabilitiesRequested(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    RequestCapabilitiesAsync(Address *address,
                             Operation<Response *> **operation) = 0; // 9
    virtual HRESULT STDMETHODCALLTYPE
    add_CapabilitiesReceived(IUnknown *handler,
                             EventRegistrationToken *token) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    remove_CapabilitiesReceived(EventRegistrationToken token) = 0;
};

struct __declspec(uuid("b57094fd-74da-4273-9039-f489abc6ff8d")) RcsService : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE
    StartAsync(Operation<int> **operation) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    StopAsync(IInspectable **operation) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    get_Status(int *value) = 0; // 8, 1: runs
};

template <class T> struct EventHandler : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE
    Invoke(IInspectable *sender,
           T *arguments) = 0;
};

const GUID IID_ReceivedHandler = {
    0x2cd44b00, 0xb4a5, 0x5383, {0xb4, 0xf8, 0x4b, 0xbd, 0x09, 0x6d, 0x5f, 0x63}};
const GUID IID_RequestedHandler = {
    0x52b4d431, 0x173c, 0x5773, {0x84, 0x01, 0x22, 0x8b, 0x59, 0x1a, 0x57, 0x58}};
const GUID IID_DescriptionList = {
    0x694dd1cf, 0x0b7e, 0x5899, {0x8f, 0xa5, 0x4f, 0x04, 0x1d, 0xa4, 0x3f, 0xb3}};
const GUID IID_DescriptionCursor = {
    0xc54d38f1, 0xea0f, 0x52da, {0xad, 0x36, 0x9d, 0x11, 0xeb, 0x7f, 0x9d, 0x05}};

struct DescriptionCursor : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE
    get_Current(ServiceDescription **item) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE
    get_HasCurrent(boolean *has) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    MoveNext(boolean *has) = 0;
    virtual HRESULT STDMETHODCALLTYPE
    GetMany(unsigned capacity,
            ServiceDescription **items,
            unsigned *count) = 0;
};

struct DescriptionList : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE
    First(DescriptionCursor **cursor) = 0;
};
} // namespace
