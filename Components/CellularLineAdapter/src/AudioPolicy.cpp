/*++

Module Name:

    AudioPolicy.cpp

Abstract:

    The dynamic routing rules of the audio service. During a call they send the sounds of other
    programs to the device of the call.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"
#include <initguid.h>
#include "AudioInternal.h"
#include <stdio.h>

namespace
{
const CLSID CLSID_PolicyConfigClient = {
    0x870af99c, 0x171d, 0x4f9e, {0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9}};

const IID policyInterfaces[] = {
    {0xe8478600, 0xa74b, 0x4b3a, {0xa9, 0x6b, 0x1f, 0xc3, 0xe7, 0x96, 0xfc, 0x46}},
    {0x4495581a, 0x01b9, 0x4a8f, {0xb0, 0x5c, 0x74, 0x1a, 0x6c, 0x98, 0x3d, 0x28}}, // 26100.1000
};

} // namespace

HRESULT
CreatePolicyConfig(PolicyConfig **policy)
{
    HRESULT hr = E_NOINTERFACE;
    *policy = nullptr;
    for (const IID &iid : policyInterfaces)
    {
        if (FAILED(hr))
        {
            hr = CoCreateInstance(CLSID_PolicyConfigClient, nullptr, CLSCTX_INPROC_SERVER, iid,
                                  reinterpret_cast<void **>(policy));
        }
    }
    return hr;
}

HRESULT
SystemAddRule(DynamicRoutingRule *rule,
              INT64 *cookie)
{
    PolicyConfig *policy;
    HRESULT hr = CreatePolicyConfig(&policy);
    if (SUCCEEDED(hr))
    {
        hr = policy->AddDynamicRoutingRule(rule, cookie);
        policy->Release();
    }
    return hr;
}

HRESULT
SystemRemoveRule(INT64 cookie)
{
    PolicyConfig *policy;
    HRESULT hr = CreatePolicyConfig(&policy);
    if (SUCCEEDED(hr))
    {
        hr = policy->RemoveDynamicRoutingRule(cookie);
        policy->Release();
    }
    return hr;
}
