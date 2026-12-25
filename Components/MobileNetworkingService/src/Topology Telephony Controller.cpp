/*++

Module Name:

    Topology Telephony Controller.cpp

Abstract:

    TODO: abstract

Environment:

    User mode, ARM64

--*/

#include "Topology Telephony Controller.h"
#include <iostream>

HRESULT
TelephonyController::Initialize()
{
    CComPtr<IMMDeviceEnumerator> spEnumerator;
    CComPtr<IMMDeviceCollection> spMMDeviceCollection;

    UINT deviceCount = 0;
    BOOL fTelephonyBidiEndpointFound = FALSE;

    HRESULT hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);

    if (FAILED(hr))
    {
        return hr;
    }

    hr = spEnumerator.CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER);

    if (SUCCEEDED(hr))
    {
        hr = spEnumerator->EnumAudioEndpoints(eAll, DEVICE_STATE_ACTIVE | DEVICE_STATE_UNPLUGGED,
                                              &spMMDeviceCollection);
    }

    if (SUCCEEDED(hr))
    {
        hr = spMMDeviceCollection->GetCount(&deviceCount);
    }

    for (UINT i = 0; i < deviceCount; i++)
    {
        CComPtr<IMMDevice> spEndpoint;
        CComPtr<IPart> spTopologyFilterEndpointConnectorPart;
        CComPtr<IDeviceTopology> spEndpointTopology;
        CComPtr<IConnector> spEndpointConnector;
        CComPtr<IConnector> spTopologyFilterEndpointConnector;
        CComPtr<IDeviceTopology> spAdapterTopology;
        CComPtr<IKsControl> spWaveKsControl;
        CComHeapPtr<wchar_t> wszAdapterTopologyDeviceId;
        CComPtr<IMMDevice> spAdapterDevice;
        GUID guidEndpointClass = GUID_NULL;
        CComPtr<IConnector> spConnector;
        CComPtr<IConnector> spConConnectedTo;
        CComPtr<IPart> spConnectedPart;
        CComPtr<IDeviceTopology> spMiniportTopology;
        CComHeapPtr<wchar_t> wszPhoneTopologyDeviceId;
        CComPtr<IMMDevice> spWaveAdapterDevice;
        CComPtr<IPartsList> spPartsList;
        CComPtr<IPart> spPart;

        HRESULT endpointHr = S_OK;

        endpointHr = spMMDeviceCollection->Item(i, &spEndpoint);

        if (SUCCEEDED(endpointHr))
        {
            endpointHr = spEndpoint->Activate(__uuidof(IDeviceTopology), CLSCTX_ALL, NULL,
                                              (VOID **)&spEndpointTopology);
        }

        if (SUCCEEDED(endpointHr))
        {
            endpointHr = spEndpointTopology->GetConnector(0, &spEndpointConnector);
        }

        if (SUCCEEDED(endpointHr))
        {
            endpointHr = spEndpointConnector->GetConnectedTo(&spTopologyFilterEndpointConnector);
        }

        if (SUCCEEDED(endpointHr))
        {
            endpointHr = spTopologyFilterEndpointConnector.QueryInterface(
                &spTopologyFilterEndpointConnectorPart);
        }

        if (SUCCEEDED(endpointHr))
        {
            endpointHr = spTopologyFilterEndpointConnectorPart->GetSubType(&guidEndpointClass);
        }

        if (FAILED(endpointHr))
        {
            continue;
        }

        if (guidEndpointClass != KSNODETYPE_TELEPHONY_BIDI)
        {
            continue;
        }

        fTelephonyBidiEndpointFound = TRUE;

        m_MMDevice = spEndpoint;

        endpointHr = spTopologyFilterEndpointConnectorPart->GetTopologyObject(&spAdapterTopology);

        if (FAILED(endpointHr))
        {
            continue;
        }

        if (m_spTopologyKsControl == NULL)
        {
            endpointHr = spAdapterTopology->GetDeviceId(&wszAdapterTopologyDeviceId);

            if (SUCCEEDED(endpointHr))
            {
                endpointHr = spEnumerator->GetDevice(wszAdapterTopologyDeviceId, &spAdapterDevice);
            }

            if (SUCCEEDED(endpointHr))
            {
                endpointHr = spAdapterDevice->Activate(__uuidof(IKsControl), CLSCTX_ALL, NULL,
                                                       (VOID **)&m_spTopologyKsControl);
            }
        }

        if (SUCCEEDED(endpointHr))
        {
            endpointHr = spTopologyFilterEndpointConnectorPart->EnumPartsOutgoing(&spPartsList);
        }

        if (SUCCEEDED(endpointHr))
        {
            endpointHr = spPartsList->GetPart(0, &spPart);
        }

        if (SUCCEEDED(endpointHr))
        {
            endpointHr = spPart.QueryInterface(&spConnector);
        }

        if (SUCCEEDED(endpointHr))
        {
            endpointHr = spConnector->GetConnectedTo(&spConConnectedTo);
        }

        if (SUCCEEDED(endpointHr))
        {
            endpointHr = spConConnectedTo.QueryInterface(&spConnectedPart);
        }

        if (SUCCEEDED(endpointHr))
        {
            endpointHr = spConnectedPart->GetTopologyObject(&spMiniportTopology);
        }

        if (SUCCEEDED(endpointHr))
        {
            endpointHr = spMiniportTopology->GetDeviceId(&wszPhoneTopologyDeviceId);
        }

        if (SUCCEEDED(endpointHr))
        {
            endpointHr = spEnumerator->GetDevice(wszPhoneTopologyDeviceId, &spWaveAdapterDevice);
        }

        if (SUCCEEDED(endpointHr))
        {
            endpointHr = spWaveAdapterDevice->Activate(__uuidof(IKsControl), CLSCTX_ALL, NULL,
                                                       (VOID **)&spWaveKsControl);
        }

        if (SUCCEEDED(endpointHr))
        {
            m_spWaveKsControl = spWaveKsControl;
        }

        if (m_spTopologyKsControl != NULL && m_spWaveKsControl != NULL)
        {
            hr = S_OK;
            break;
        }
    }

    if (!fTelephonyBidiEndpointFound)
    {
        return E_NOTFOUND;
    }

    if (m_spTopologyKsControl == NULL)
    {
        return E_POINTER;
    }

    if (m_spWaveKsControl == NULL)
    {
        return E_POINTER;
    }

    return S_OK;
}

CComPtr<IMMDevice>
TelephonyController::GetMMDevice()
{
    return m_MMDevice;
}

HRESULT
TelephonyController::SetTelephonyVolume(_In_ float volume)
{
    LONG properVolume = 0;

    HRESULT hr = S_OK;

    KSPROPERTY volumeProp = {};
    ULONG ulBytesReturned = 0;

    KSPROPERTY_DESCRIPTION desc = {};
    KSPROPERTY_DESCRIPTION *pdesc = NULL;

    PKSPROPERTY_MEMBERSHEADER pKsPropMembHead = NULL;
    PKSPROPERTY_STEPPING_LONG pKsPropStepLong = NULL;

    if (m_spTopologyKsControl == NULL)
    {
        return E_POINTER;
    }

    KSPROPERTY volumeSupportProp = {};
    ULONG cbSupportProp = 0;

    volumeSupportProp.Set = KSPROPSETID_TelephonyTopology;
    volumeSupportProp.Id = KSPROPERTY_TELEPHONY_VOLUME;
    volumeSupportProp.Flags = KSPROPERTY_TYPE_BASICSUPPORT;

    hr = m_spTopologyKsControl->KsProperty((PKSPROPERTY)&volumeSupportProp,
                                           sizeof(volumeSupportProp), &desc, sizeof(desc),
                                           &cbSupportProp);

    if (FAILED(hr))
    {
        return hr;
    }

    if (desc.DescriptionSize <= sizeof(desc))
    {
        return E_INVALIDARG;
    }

    pdesc = static_cast<KSPROPERTY_DESCRIPTION *>(CoTaskMemAlloc(desc.DescriptionSize));

    if (pdesc == NULL)
    {
        return E_OUTOFMEMORY;
    }

    hr = m_spTopologyKsControl->KsProperty((PKSPROPERTY)&volumeSupportProp,
                                           sizeof(volumeSupportProp), pdesc, desc.DescriptionSize,
                                           &cbSupportProp);

    if (FAILED(hr))
    {
        CoTaskMemFree(pdesc);
        return hr;
    }

    if (pdesc->PropTypeSet.Set != KSPROPTYPESETID_General || pdesc->PropTypeSet.Id != VT_I4 ||
        pdesc->PropTypeSet.Flags != 0 || pdesc->MembersListCount < 1 || pdesc->Reserved != 0 ||
        pdesc->DescriptionSize <
            (sizeof(KSPROPERTY_DESCRIPTION) + sizeof(KSPROPERTY_MEMBERSHEADER) +
             sizeof(KSPROPERTY_STEPPING_LONG)))
    {
        CoTaskMemFree(pdesc);
        return E_INVALIDARG;
    }

    pKsPropMembHead = reinterpret_cast<PKSPROPERTY_MEMBERSHEADER>(pdesc + 1);

    ULONG flags = pKsPropMembHead->Flags & (KSPROPERTY_MEMBER_FLAG_BASICSUPPORT_MULTICHANNEL |
                                            KSPROPERTY_MEMBER_FLAG_BASICSUPPORT_UNIFORM);

    if (pKsPropMembHead->MembersFlags != KSPROPERTY_MEMBER_STEPPEDRANGES ||
        pKsPropMembHead->MembersSize < sizeof(KSPROPERTY_STEPPING_LONG) ||
        pKsPropMembHead->MembersCount < 1 ||
        (flags != (KSPROPERTY_MEMBER_FLAG_BASICSUPPORT_MULTICHANNEL |
                   KSPROPERTY_MEMBER_FLAG_BASICSUPPORT_UNIFORM) &&
         flags != 0))
    {
        CoTaskMemFree(pdesc);
        return E_INVALIDARG;
    }

    pKsPropStepLong = reinterpret_cast<PKSPROPERTY_STEPPING_LONG>(pKsPropMembHead + 1);

    volume =
        pKsPropStepLong->Bounds.SignedMinimum +
        volume * (pKsPropStepLong->Bounds.SignedMaximum - pKsPropStepLong->Bounds.SignedMinimum);

    properVolume = static_cast<LONG>(volume);

    properVolume = VALUE_NORMALIZE_IN_RANGE_EX(properVolume, pKsPropStepLong->Bounds.SignedMinimum,
                                               pKsPropStepLong->Bounds.SignedMaximum,
                                               static_cast<LONG>(pKsPropStepLong->SteppingDelta));

    CoTaskMemFree(pdesc);

    volumeProp.Set = KSPROPSETID_TelephonyTopology;
    volumeProp.Id = KSPROPERTY_TELEPHONY_VOLUME;
    volumeProp.Flags = KSPROPERTY_TYPE_SET;

    return m_spTopologyKsControl->KsProperty((PKSPROPERTY)&volumeProp, sizeof(volumeProp),
                                             &properVolume, sizeof(LONG), &ulBytesReturned);
}
