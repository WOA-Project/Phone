/*++

Module Name:

    RcsPresence.h

Abstract:

    What contacts can do in a call, and what this phone tells others about itself (IR.94): the
    WinRT class of the modem for it, and the parts of the phone service that used the class.
    Windows lost them with 25346.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once
#include "LineShim.h"
#include <inspectable.h>
#include <windows.foundation.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#include <mutex>

//
// The class of the modem, Windows.Phone.Restricted.Cellular.RcsPresence. The maker of the modem
// brings it along.
//

enum RcsServiceStatus
{
    RcsServiceRunning = 1
};

enum RcsMediaCapabilities
{
    RcsMediaVoice = 1,
    RcsMediaVideo = 2
};

enum RcsPublishReason
{
    RcsPublishNetworkChanged = 1
};

struct __declspec(uuid("416437de-e78b-44c9-990f-7ede1f2a0c91")) IRcsServiceDescription : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE get_ServiceId(HSTRING *value) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE put_ServiceId(HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Description(HSTRING *value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Description(HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Version(HSTRING *value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Version(HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MediaCapabilities(int *value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_MediaCapabilities(int value) = 0; // 13
};

struct __declspec(uuid("ce17a39b-2e8b-41af-b5a9-5cb072cc373c")) IRcsServiceTuple : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE get_ServiceDescription(IRcsServiceDescription **value) = 0; // 6
};

struct __declspec(uuid("6b336388-e48d-53ba-b01d-285a80837073")) IRcsServiceTupleView : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE GetAt(unsigned index, IRcsServiceTuple **item) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE get_Size(unsigned *size) = 0;
};

struct __declspec(uuid("024fd9e5-c187-4a69-9225-5774404ea1f3")) IRcsCapabilitiesReceivedArgs : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE get_Address(IInspectable **value) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE get_ServiceTuples(IRcsServiceTupleView **value) = 0;
};

struct __declspec(uuid("1f062f50-8973-4cb9-be29-dfa18ad1cac4")) IRcsPublishCapabilitiesRequestedArgs : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE get_Reason(int *value) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE get_NetworkType(int *value) = 0;
};

struct __declspec(uuid("ece4fa8c-c015-42d1-a77c-35171f4684e1")) IRcsAddress : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE get_Uri(ABI::Windows::Foundation::IUriRuntimeClass **value) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE put_Uri(ABI::Windows::Foundation::IUriRuntimeClass *value) = 0;
};

struct __declspec(uuid("b7ebcf86-6640-4bb4-8192-feb1baa17872")) IRcsResponse : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE get_ResponseCode(int *value) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE get_ReasonPhrase(HSTRING *value) = 0;
};

//
// IAsyncOperation and its handler, for the two results that are used here
//
template <class Handler, class Result>
struct RcsOperation : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE put_Completed(Handler *handler) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE get_Completed(Handler **handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetResults(Result *result) = 0;
};

struct __declspec(uuid("591a4dbe-8f6d-5e03-ba9c-f319db8923cd")) IRcsResponseCompleted : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Invoke(IInspectable *operation, AsyncStatus status) = 0; // 3
};

struct __declspec(uuid("eb9e7be6-7508-50f6-ad32-243dc2a650e8")) IRcsStatusCompleted : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Invoke(IInspectable *operation, AsyncStatus status) = 0; // 3
};

typedef RcsOperation<IRcsResponseCompleted, IRcsResponse *> RcsResponseOperation;
typedef RcsOperation<IRcsStatusCompleted, int> RcsStatusOperation;

struct __declspec(uuid("c54d38f1-ea0f-52da-ad36-9d11eb7f9d05")) IRcsDescriptionIterator : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE get_Current(IRcsServiceDescription **item) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE get_HasCurrent(boolean *has) = 0;
    virtual HRESULT STDMETHODCALLTYPE MoveNext(boolean *has) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMany(unsigned capacity, IRcsServiceDescription **items,
                                              unsigned *count) = 0;
};

struct __declspec(uuid("694dd1cf-0b7e-5899-8fa5-4f041da43fb3")) IRcsDescriptionList : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE First(IRcsDescriptionIterator **iterator) = 0; // 6
};

struct __declspec(uuid("2cd44b00-b4a5-5383-b4f8-4bbd096d5f63")) IRcsCapabilitiesReceivedHandler : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Invoke(IInspectable *service, IRcsCapabilitiesReceivedArgs *args) = 0; // 3
};

struct __declspec(uuid("52b4d431-173c-5773-8401-228b591a5758")) IRcsPublishRequestedHandler : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Invoke(IInspectable *service,
                                             IRcsPublishCapabilitiesRequestedArgs *args) = 0; // 3
};

struct __declspec(uuid("9394d478-7c0b-4493-9b99-3a1d9244981d")) IRcsPresenceService : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE PublishCapabilitiesAsync(IInspectable *unused, IRcsDescriptionList *descriptions,
                                                               RcsResponseOperation **operation) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE add_PublishCapabilitiesRequested(IRcsPublishRequestedHandler *handler,
                                                                       EventRegistrationToken *token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PublishCapabilitiesRequested(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE RequestCapabilitiesAsync(IRcsAddress *address,
                                                               RcsResponseOperation **operation) = 0; // 9
    virtual HRESULT STDMETHODCALLTYPE add_CapabilitiesReceived(IRcsCapabilitiesReceivedHandler *handler,
                                                               EventRegistrationToken *token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_CapabilitiesReceived(EventRegistrationToken token) = 0; // 11
};

struct __declspec(uuid("b57094fd-74da-4273-9039-f489abc6ff8d")) IRcsService : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE StartAsync(RcsStatusOperation **operation) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE StopAsync(IInspectable **operation) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Status(int *value) = 0; // 8
};

//
// The phone service
//

enum VideoCapabilities
{
    VideoCapabilityNone = 0,
    VideoCapabilityCall = 1
};

struct __declspec(uuid("9f725c20-a3b4-4333-8553-739f44ae1791")) IRcsPresenceManager : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE RequestCapabilities(HSTRING uri, int *capabilities) = 0; // 6
    virtual HRESULT STDMETHODCALLTYPE PublishCapabilities(int capabilities) = 0;
};

struct __declspec(uuid("34defe20-1d89-404c-b5f7-1a651bf9fb69")) IRcsPresencePublisherStateChanged : IInspectable
{
    virtual void STDMETHODCALLTYPE OnNetworkSupportVideoChanged(int supported) = 0; // 6
    virtual void STDMETHODCALLTYPE OnPublishRequested() = 0;
};

HRESULT CreateRcsPresenceManager(bool requestOnly, IRcsPresenceManager **manager);

//
// Creates the objects of the class above. Tests put their own in its place.
//
typedef HRESULT(WINAPI *ActivateRcsClass)(HSTRING name, IInspectable **object);
extern ActivateRcsClass g_activateRcsClass;

//
// What the line of a SIM gets from the service. It passes no place for the actions.
//
struct IVideoCapabilityPublisher : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE PublishCapabilityAsync(PCWSTR number, int video,
                                                             ABI::Windows::Foundation::IAsyncAction **action) = 0; // 3
    virtual HRESULT STDMETHODCALLTYPE UpdateCapabilitySharingAsync(
        int sharing, ABI::Windows::Foundation::IAsyncAction **action) = 0; // 4
};

HRESULT CreateVideoCapabilityPublisher(IUnknown **publisher);
