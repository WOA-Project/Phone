/*++

Module Name:

    WwanSimSecurity.h

Abstract:

    The app in which the user enters the PIN of the card. The WWAN service only
    starts it, through a platform extension of the shell. The interfaces are not
    in the SDK; their ids and the order of their functions come from wwansvc.dll
    of 18908.

--*/

#pragma once

#include <inspectable.h>
#include <windows.foundation.h>

enum SimPinExperienceStatus : INT32
{
    SimPinExperienceStatusLaunched = 2      // name ours; the only value the service looks at
};

struct ISimPinExperienceLaunchOperation;

//
// IAsyncOperationCompletedHandler<SimPinExperienceStatus>
//
MIDL_INTERFACE("959f349d-d309-5cad-b70f-788f6f9bfe51")
ISimPinExperienceLaunchCompletedHandler : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Invoke(
        ISimPinExperienceLaunchOperation *operation, ABI::Windows::Foundation::AsyncStatus status) = 0;
};

//
// IAsyncOperation<SimPinExperienceStatus>
//
MIDL_INTERFACE("1233d601-0891-5362-9e31-cc98e48eaf43")
ISimPinExperienceLaunchOperation : public IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE put_Completed(ISimPinExperienceLaunchCompletedHandler *handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Completed(ISimPinExperienceLaunchCompletedHandler **handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetResults(SimPinExperienceStatus *status) = 0;
};

//
// Windows.Internal.PlatformExtensions.SimPinExperience. Names of the functions
// ours.
//
MIDL_INTERFACE("4df75a5f-5107-4ffa-8318-15519307addf")
ISimPinExperience : public IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE LaunchAsync(
        HSTRING arguments, IInspectable *user, ISimPinExperienceLaunchOperation **operation) = 0;
    virtual HRESULT STDMETHODCALLTYPE Dismiss() = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Status(SimPinExperienceStatus *status) = 0;
};

//
// Activates the extension that is registered for an extension point. Success
// without an object: there is none.
//
HRESULT TryActivateContractExtension(HSTRING extensionPoint, ULONG windowId, ISimPinExperience **extension);
