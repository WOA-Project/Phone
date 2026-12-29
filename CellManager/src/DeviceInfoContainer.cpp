/*++

Module Name:

    DeviceInfoContainer.cpp

Abstract:

    Collects the device information of an executor, one item after the other.

--*/

#include "pch.h"
#include "DeviceInfoContainer.h"

namespace
{
const IID IID_ICanInfoCompletion = {0xb5bb6a5e, 0x8d3f, 0x4203, {0xb5, 0x8b, 0x26, 0xc3, 0xd4, 0xe8, 0xee, 0xdc}};
}

HRESULT CDeviceInfoContainer::_GetDeviceInfo(ICan *can, IGetDeviceInfoDone *done, void *context)
{
    CDeviceInfoContainer *container = new (std::nothrow) CDeviceInfoContainer(can, done, context);
    if (container == nullptr)
    {
        CELL_ASSERT(false);
        return E_OUTOFMEMORY;
    }

    //
    // The container releases itself when it has called back.
    //
    return container->OnGetInfoCompletion(S_OK, L"", 0);
}

HRESULT CDeviceInfoContainer::StoreItem(PWSTR item, size_t itemLength, PCWSTR text)
{
    switch (wcsncpy_s(item, itemLength, text, _TRUNCATE))
    {
    case 0:
    case STRUNCATE:
        return S_OK;

    case EINVAL:
        return E_INVALIDARG;

    default:
        return E_FAIL;
    }
}

HRESULT CDeviceInfoContainer::OnGetInfoCompletion(HRESULT result, PCWSTR text, LONG64 context)
{
    HRESULT hr = result;

    //
    // An item the modem does not have stays empty.
    //
    if (hr == RIL_E_PHONEFAILURE)
    {
        hr = RIL_E_NOTFOUND;
    }
    if (hr == RIL_E_NOTFOUND)
    {
        hr = S_OK;
        text = L"";
    }

    if (SUCCEEDED(hr))
    {
        switch (m_state)
        {
        case StateStart:
            ZeroMemory(&m_deviceInfo, sizeof(m_deviceInfo));
            hr = m_can->GetInfo(RIL_DEVICEINFO_MANUFACTURER, this, context);
            m_state = StateManufacturer;
            break;

        case StateManufacturer:
            hr = StoreItem(m_deviceInfo.wszManufacturer, ARRAYSIZE(m_deviceInfo.wszManufacturer), text);
            if (SUCCEEDED(hr))
            {
                hr = m_can->GetInfo(RIL_DEVICEINFO_MODEL, this, context);
            }
            m_state = StateModel;
            break;

        case StateModel:
            hr = StoreItem(m_deviceInfo.wszModel, ARRAYSIZE(m_deviceInfo.wszModel), text);
            if (SUCCEEDED(hr))
            {
                hr = m_can->GetInfo(RIL_DEVICEINFO_REVISION, this, context);
            }
            m_state = StateRevision;
            break;

        case StateRevision:
            hr = StoreItem(m_deviceInfo.wszRevision, ARRAYSIZE(m_deviceInfo.wszRevision), text);
            if (SUCCEEDED(hr))
            {
                hr = m_can->GetInfo(RIL_DEVICEINFO_SERIALNUMBER_GW, this, context);
            }
            m_state = StateSerialNumberGw;
            break;

        case StateSerialNumberGw:
            hr = StoreItem(m_deviceInfo.wszSerialNumberGW, ARRAYSIZE(m_deviceInfo.wszSerialNumberGW), text);
            if (SUCCEEDED(hr))
            {
                hr = m_can->GetInfo(RIL_DEVICEINFO_SERIALNUMBER_CDMA, this, context);
            }
            m_state = StateSerialNumberCdma;
            break;

        case StateSerialNumberCdma:
            hr = StoreItem(m_deviceInfo.wszSerialNumberCdma, ARRAYSIZE(m_deviceInfo.wszSerialNumberCdma), text);
            m_state = StateDone;
            break;
        }
    }

    if (FAILED(hr) || (m_state == StateDone))
    {
        m_done->OnGetDeviceInfoDone(hr, &m_deviceInfo, m_context);
        Release();
    }
    return hr;
}

ULONG CDeviceInfoContainer::AddRef()
{
    return InterlockedIncrement(&m_refCount);
}

ULONG CDeviceInfoContainer::Release()
{
    ULONG refCount = InterlockedDecrement(&m_refCount);
    if (refCount == 0)
    {
        delete this;
    }
    return refCount;
}

HRESULT CDeviceInfoContainer::QueryInterface(REFIID iid, void **object)
{
    if (object == nullptr)
    {
        return E_NOINTERFACE;
    }
    *object = nullptr;
    if ((iid != IID_IUnknown) && (iid != IID_ICanInfoCompletion))
    {
        return E_NOINTERFACE;
    }
    *object = this;
    AddRef();
    return S_OK;
}
