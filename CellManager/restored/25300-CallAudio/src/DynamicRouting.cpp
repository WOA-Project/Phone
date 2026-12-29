/*++

Module Name:

    DynamicRouting.cpp

Abstract:

    Sends the sound of the system where a phone call goes. PhoneCallAudio of 23595 did it with
    two routing rules of the audio service:

    - normal sounds go to the device for communications
    - communications go to the earpiece, the speaker or Bluetooth, each a device role of its own

    The first rule still works. The roles of the second are gone, so this finds the device itself
    (DeviceRank.cpp) and tells Windows to avoid all others for communications. For programs the
    result is the same: the default device for communications changes, until the call ends.

    Windows drops the rule for a device when somebody picks that device by hand, so the choice of
    the user wins, as before. One difference: it is forgotten when a device comes or goes.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "PhoneCallAudio.h"

namespace
{
enum RuleType
{
    RuleAvoidEndpoint = 1,
    RuleCommunicationsRemap = 3
};

const ULONG RuleFlagUserCanChange = 1;

struct DynamicRoutingRule
{
    ULONG Role;
    ULONG Flow;
    ULONG Type;
    ULONG TargetRole;
    ULONG Flags;
    WCHAR Endpoint[128];
};
static_assert(sizeof(DynamicRoutingRule) == 276);

const CLSID CLSID_PolicyConfig = {0x870af99c, 0x171d, 0x4f9e, {0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9}};

//
// The id changes from time to time, the functions here have stayed the same.
//
const IID PolicyConfigIds[] = {
    {0xe8478600, 0xa74b, 0x4b3a, {0xa9, 0x6b, 0x1f, 0xc3, 0xe7, 0x96, 0xfc, 0x46}}, // later updates of 26100, 28000, 29712
    {0x4495581a, 0x01b9, 0x4a8f, {0xb0, 0x5c, 0x74, 0x1a, 0x6c, 0x98, 0x3d, 0x28}}, // 23595 to 26100
};

struct PolicyConfig : IUnknown
{
    virtual void STDMETHODCALLTYPE Reserved3() = 0;
    virtual void STDMETHODCALLTYPE Reserved4() = 0;
    virtual void STDMETHODCALLTYPE Reserved5() = 0;
    virtual void STDMETHODCALLTYPE Reserved6() = 0;
    virtual void STDMETHODCALLTYPE Reserved7() = 0;
    virtual void STDMETHODCALLTYPE Reserved8() = 0;
    virtual void STDMETHODCALLTYPE Reserved9() = 0;
    virtual void STDMETHODCALLTYPE Reserved10() = 0;
    virtual void STDMETHODCALLTYPE Reserved11() = 0;
    virtual void STDMETHODCALLTYPE Reserved12() = 0;
    virtual void STDMETHODCALLTYPE Reserved13() = 0;
    virtual void STDMETHODCALLTYPE Reserved14() = 0;
    virtual void STDMETHODCALLTYPE Reserved15() = 0;
    virtual void STDMETHODCALLTYPE Reserved16() = 0;
    virtual void STDMETHODCALLTYPE Reserved17() = 0;
    virtual void STDMETHODCALLTYPE Reserved18() = 0;
    virtual void STDMETHODCALLTYPE Reserved19() = 0;
    virtual void STDMETHODCALLTYPE Reserved20() = 0;
    virtual void STDMETHODCALLTYPE Reserved21() = 0;
    virtual void STDMETHODCALLTYPE Reserved22() = 0;
    virtual void STDMETHODCALLTYPE Reserved23() = 0;
    virtual void STDMETHODCALLTYPE Reserved24() = 0;
    virtual void STDMETHODCALLTYPE Reserved25() = 0;
    virtual void STDMETHODCALLTYPE Reserved26() = 0;
    virtual HRESULT STDMETHODCALLTYPE AddDynamicRoutingRule(DynamicRoutingRule *rule, LONGLONG *id) = 0;   // 27
    virtual HRESULT STDMETHODCALLTYPE UpdateDynamicRoutingRule(LONGLONG id, DynamicRoutingRule *rule) = 0; // 28
    virtual HRESULT STDMETHODCALLTYPE RemoveDynamicRoutingRule(LONGLONG id) = 0;                           // 29
    virtual HRESULT STDMETHODCALLTYPE GetDynamicRoutingRule(LONGLONG id, DynamicRoutingRule *rule) = 0;    // 30
};

PolicyConfig *Policy(const ComPtr<IUnknown>& object)
{
    return static_cast<PolicyConfig *>(object.Get());
}
}

DynamicRouting::~DynamicRouting()
{
    RemoveAll();
}

void DynamicRouting::Initialize()
{
    for (const IID& iid : PolicyConfigIds)
    {
        if (SUCCEEDED(CoCreateInstance(CLSID_PolicyConfig, nullptr, CLSCTX_INPROC_SERVER, iid,
                                       reinterpret_cast<void **>(m_policy.ReleaseAndGetAddressOf()))))
        {
            return;
        }
    }
}

void DynamicRouting::AddConsoleRule()
{
    if ((m_policy == nullptr) || (m_consoleRule != 0))
    {
        return;
    }
    DynamicRoutingRule rule = {eConsole, eAll, RuleCommunicationsRemap, eCommunications};
    if (FAILED(Policy(m_policy)->AddDynamicRoutingRule(&rule, &m_consoleRule)))
    {
        m_consoleRule = 0;
    }
}

void DynamicRouting::Avoid(ULONG flow, LPCWSTR endpoint)
{
    DynamicRoutingRule rule = {eCommunications, flow, RuleAvoidEndpoint, 0, RuleFlagUserCanChange};
    if (wcslen(endpoint) >= ARRAYSIZE(rule.Endpoint))
    {
        return;
    }
    wcscpy_s(rule.Endpoint, endpoint);

    for (AvoidRule *known = m_avoid; known != nullptr; known = known->Next)
    {
        DynamicRoutingRule current = {};
        if ((known->Flow == flow) && (_wcsicmp(known->Endpoint, endpoint) == 0) &&
            SUCCEEDED(Policy(m_policy)->GetDynamicRoutingRule(known->Rule, &current)))
        {
            known->Wanted = true;
            return;
        }
    }

    auto added = new (std::nothrow) AvoidRule{};
    if (added == nullptr)
    {
        return;
    }
    if (FAILED(Policy(m_policy)->AddDynamicRoutingRule(&rule, &added->Rule)))
    {
        delete added;
        return;
    }
    added->Flow = flow;
    wcscpy_s(added->Endpoint, endpoint);
    added->Wanted = true;
    added->Next = m_avoid;
    m_avoid = added;
}

void DynamicRouting::RemoveUnwanted()
{
    for (AvoidRule **link = &m_avoid; *link != nullptr;)
    {
        AvoidRule *rule = *link;
        if (rule->Wanted)
        {
            rule->Wanted = false;
            link = &rule->Next;
            continue;
        }
        Policy(m_policy)->RemoveDynamicRoutingRule(rule->Rule);
        *link = rule->Next;
        delete rule;
    }
}

//
// New rules come first, so that Windows does not switch back and forth in between.
//
void DynamicRouting::SetCommunicationsRole(IMMDeviceEnumerator *enumerator, ULONG role)
{
    if (m_policy == nullptr)
    {
        return;
    }
    for (EDataFlow flow : {eRender, eCapture})
    {
        ComPtr<IMMDevice> chosen;
        ComPtr<IMMDeviceCollection> devices;
        LPWSTR chosenId = nullptr;
        UINT count = 0;
        if ((role == eCommunications) || FAILED(FindEndpointForRole(enumerator, flow, role, &chosen)) ||
            !CanBeDefault(chosen.Get(), flow) || FAILED(chosen->GetId(&chosenId)))
        {
            continue;
        }
        if (SUCCEEDED(enumerator->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &devices)))
        {
            devices->GetCount(&count);
        }
        for (UINT i = 0; i < count; i++)
        {
            ComPtr<IMMDevice> device;
            LPWSTR id;
            if (SUCCEEDED(devices->Item(i, &device)) && SUCCEEDED(device->GetId(&id)))
            {
                if (_wcsicmp(id, chosenId) != 0)
                {
                    Avoid(flow, id);
                }
                CoTaskMemFree(id);
            }
        }
        CoTaskMemFree(chosenId);
    }
    RemoveUnwanted();
}

void DynamicRouting::RemoveAll()
{
    if (m_policy == nullptr)
    {
        return;
    }
    RemoveUnwanted();
    if (m_consoleRule != 0)
    {
        Policy(m_policy)->RemoveDynamicRoutingRule(m_consoleRule);
        m_consoleRule = 0;
    }
}

//
// A driver can say that a device is never to be the default one. Windows would then have none.
//
bool DynamicRouting::CanBeDefault(IMMDevice *device, EDataFlow flow)
{
    static const PROPERTYKEY keys[] = {
        {{0xf3e80bef, 0x1723, 0x4ff2, {0xbc, 0xc4, 0x7f, 0x83, 0xdc, 0x5e, 0x46, 0xd4}}, 3}, // NeverSetAsDefaultEndpoint
    };
    const ULONG forCommunications = 4;
    const ULONG forFlow = (flow == eRender) ? 0x100 : 0x200;

    ComPtr<IPropertyStore> store;
    if (FAILED(device->OpenPropertyStore(STGM_READ, &store)))
    {
        return false;
    }
    bool can = true;
    for (const PROPERTYKEY& key : keys)
    {
        PROPVARIANT value;
        if (SUCCEEDED(store->GetValue(key, &value)))
        {
            can = can && ((value.vt != VT_UI4) || ((value.ulVal & forCommunications) == 0) ||
                          ((value.ulVal & forFlow) == 0));
            PropVariantClear(&value);
        }
    }
    return can;
}
