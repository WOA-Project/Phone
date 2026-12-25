/*++

Module Name:

    AudioInternal.h

Abstract:

    What the audio sources share.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#pragma once

#include "Adapter.h"
#include <winioctl.h>
#include <cfgmgr32.h>
#include <ks.h>
#include <ksmedia.h>
#include <mmdeviceapi.h>
#include <devicetopology.h>

const UINT maxExecutors = 4;

//
// The filters with telephony properties. Asking every filter takes a while, so the answer is kept
// until one of them fails to open or the wanted one is not there.
//
struct TelephonyFilters
{
    std::vector<std::wstring> Control, Topology;
};

//
// The policy interface of AudioSes.dll. Slots 27 to 30 are the same in 26100.1000, 26100.10248,
// 28000.1516, 28000.3086 and 29712. Only the interface id of the first one differs.
//
struct PolicyConfig : IUnknown
{
    virtual void STDMETHODCALLTYPE
    Unused3() = 0;
    virtual void STDMETHODCALLTYPE
    Unused4() = 0;
    virtual void STDMETHODCALLTYPE
    Unused5() = 0;
    virtual void STDMETHODCALLTYPE
    Unused6() = 0;
    virtual void STDMETHODCALLTYPE
    Unused7() = 0;
    virtual void STDMETHODCALLTYPE
    Unused8() = 0;
    virtual void STDMETHODCALLTYPE
    Unused9() = 0;
    virtual void STDMETHODCALLTYPE
    Unused10() = 0;
    virtual void STDMETHODCALLTYPE
    Unused11() = 0;
    virtual void STDMETHODCALLTYPE
    Unused12() = 0;
    virtual void STDMETHODCALLTYPE
    Unused13() = 0;
    virtual void STDMETHODCALLTYPE
    Unused14() = 0;
    virtual void STDMETHODCALLTYPE
    Unused15() = 0;
    virtual void STDMETHODCALLTYPE
    Unused16() = 0;
    virtual void STDMETHODCALLTYPE
    Unused17() = 0;
    virtual void STDMETHODCALLTYPE
    Unused18() = 0;
    virtual void STDMETHODCALLTYPE
    Unused19() = 0;
    virtual void STDMETHODCALLTYPE
    Unused20() = 0;
    virtual void STDMETHODCALLTYPE
    Unused21() = 0;
    virtual void STDMETHODCALLTYPE
    Unused22() = 0;
    virtual void STDMETHODCALLTYPE
    Unused23() = 0;
    virtual void STDMETHODCALLTYPE
    Unused24() = 0;
    virtual void STDMETHODCALLTYPE
    Unused25() = 0;
    virtual void STDMETHODCALLTYPE
    Unused26() = 0;
    STDMETHOD(AddDynamicRoutingRule)(DynamicRoutingRule *rule,
                                     INT64 *cookie) = 0;
    STDMETHOD(UpdateDynamicRoutingRule)(INT64 cookie,
                                        DynamicRoutingRule *rule) = 0;
    STDMETHOD(RemoveDynamicRoutingRule)(INT64 cookie) = 0;
    STDMETHOD(GetDynamicRoutingRule)(INT64 cookie,
                                     DynamicRoutingRule *rule) = 0;
};

DWORD
SystemProperty(HANDLE filter,
               void *property,
               DWORD propertySize,
               void *value,
               DWORD valueSize,
               DWORD *returned);

DWORD
Property(HANDLE filter,
         void *property,
         DWORD propertySize,
         void *value,
         DWORD valueSize,
         DWORD *returned = nullptr);

DWORD
Property(HANDLE filter,
         const GUID &set,
         ULONG id,
         ULONG flags,
         void *value,
         DWORD size,
         DWORD *returned = nullptr);

HANDLE
SystemOpenFilter(const std::wstring &path);

HANDLE
OpenFilter(const std::wstring &path);

std::wstring
DeviceOf(const std::wstring &path);

std::vector<std::wstring>
SystemListFilters();

std::vector<std::wstring>
ListFilters();

TelephonyFilters
FindTelephonyFilters(bool again);

HANDLE
OpenExecutor(UINT executor);

DWORD
SetExecutor(UINT executor,
            ULONG id,
            void *value,
            DWORD size);

bool
CallType(UINT type,
         TELEPHONY_CALLTYPE &result);

DWORD
CallControl(UINT executor,
            UINT type,
            bool enable);

DWORD
SetFlag(UINT executor,
        ULONG id,
        BOOL value);

Endpoint
DescribeEndpoint(const std::wstring &device,
                 const KSTOPOLOGY_ENDPOINTID &id,
                 const std::vector<std::wstring> &filters);

std::vector<KSTOPOLOGY_ENDPOINTIDPAIR>
ReadPairs(HANDLE filter);

HRESULT
ReadDefaultPair(KSTOPOLOGY_ENDPOINTIDPAIR &pair);

bool
SelectEndpoint(CallEndpoint policy);

void
SetVolume(float level);

void
ResetExecutor(UINT executor);

HRESULT
CreatePolicyConfig(PolicyConfig **policy);

HRESULT
SystemAddRule(DynamicRoutingRule *rule,
              INT64 *cookie);

HRESULT
SystemRemoveRule(INT64 cookie);

extern AudioSystem g_audioSystem;
