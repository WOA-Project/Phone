/*++

Module Name:

    ProximitySensor.cpp

Abstract:

    The proximity sensor. If a device has several, the one that a property of its driver marks is used.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <cfgmgr32.h>
#include <devpropdef.h>
#include <roapi.h>
#include <winstring.h>
#include <windows.devices.enumeration.h>
#include <windows.devices.sensors.h>
#include <windows.foundation.h>
#include <windows.foundation.collections.h>
#include <wrl/client.h>
#include <wrl/event.h>
#include <wrl/wrappers/corewrappers.h>
#include "EventSinks.h"
#include "PresenterObject.h"
#include "ProximitySensor.h"

using namespace ABI::Windows::Devices::Enumeration;
using namespace ABI::Windows::Foundation;
using namespace Microsoft::WRL;
using Microsoft::WRL::Wrappers::Event;
using Microsoft::WRL::Wrappers::HString;
using Microsoft::WRL::Wrappers::HStringReference;

namespace Sensors = ABI::Windows::Devices::Sensors;

namespace
{
typedef Collections::IVectorView<DeviceInformation*> DeviceList;
typedef IAsyncOperation<DeviceInformationCollection*> FindDevicesOperation;
typedef IAsyncOperationCompletedHandler<DeviceInformationCollection*> FindDevicesHandler;
typedef ITypedEventHandler<Sensors::ProximitySensor*, Sensors::ProximitySensorReadingChangedEventArgs*> ReadingHandler;

const DEVPROPKEY InstanceIdKey = {
    {0x78c34fc8, 0x104a, 0x4aca, {0x9e, 0xa4, 0x52, 0x4d, 0x52, 0x99, 0x6e, 0x57}}, 256};

//
// 1 on the sensor that belongs to the screen
//
const DEVPROPKEY SensorPlaceKey = {
    {0x8dbc9c86, 0x97a9, 0x4bff, {0x9b, 0xc6, 0xbf, 0xe9, 0x5d, 0x3e, 0x6d, 0xad}}, 3};
const DWORD SensorPlaceScreen = 1;

HRESULT FromConfigResult(CONFIGRET result)
{
    return HRESULT_FROM_WIN32(CM_MapCrToWin32Err(result, ERROR_INVALID_DATA));
}

HRESULT GetSensorPlace(PCWSTR interfaceId, DWORD *place)
{
    WCHAR instanceId[MAX_DEVICE_ID_LEN] = {};
    DEVPROPTYPE type = DEVPROP_TYPE_EMPTY;
    ULONG size = sizeof(instanceId);
    HRESULT hr = FromConfigResult(CM_Get_Device_Interface_PropertyW(interfaceId, &InstanceIdKey, &type,
                                                                    reinterpret_cast<BYTE*>(instanceId), &size, 0));
    if (FAILED(hr))
    {
        return hr;
    }

    DEVINST device = 0;
    hr = FromConfigResult(CM_Locate_DevNodeW(&device, instanceId, CM_LOCATE_DEVNODE_NORMAL));
    if (FAILED(hr))
    {
        return hr;
    }

    type = DEVPROP_TYPE_EMPTY;
    size = sizeof(*place);
    hr = FromConfigResult(CM_Get_DevNode_PropertyW(device, &SensorPlaceKey, &type, reinterpret_cast<BYTE*>(place),
                                                   &size, 0));
    if (FAILED(hr))
    {
        return hr;
    }
    return type == DEVPROP_TYPE_UINT32 ? S_OK : HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}

//
// Waits for the end of the operation. In a single-threaded apartment calls go on meanwhile.
//
HRESULT WaitForDevices(FindDevicesOperation *operation, DeviceList **devices)
{
    Event completed(CreateEventExW(nullptr, nullptr, 0, EVENT_ALL_ACCESS));
    if (!completed.IsValid())
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    ComPtr<FindDevicesHandler> handler = Callback<FindDevicesHandler>(
        [&completed](FindDevicesOperation*, AsyncStatus) -> HRESULT
        {
            SetEvent(completed.Get());
            return S_OK;
        });
    if (handler == nullptr)
    {
        return E_OUTOFMEMORY;
    }

    HRESULT hr = operation->put_Completed(handler.Get());
    if (FAILED(hr))
    {
        return hr;
    }

    HANDLE event = completed.Get();
    DWORD index = 0;
    Expect(CoWaitForMultipleObjects(COWAIT_WAITALL, INFINITE, 1, &event, &index) == S_OK);

    return operation->GetResults(devices);
}

//
// The last sensor with the mark wins. Like in the original an earlier one would be lost then.
//
HRESULT FindMarkedSensor(DeviceList *devices, Sensors::IProximitySensorStatics *sensors,
                         Sensors::IProximitySensor **sensor)
{
    *sensor = nullptr;

    unsigned count = 0;
    HRESULT hr = devices->get_Size(&count);
    if (FAILED(hr))
    {
        return hr;
    }

    bool isFound = false;
    for (unsigned index = 0; index < count; index++)
    {
        ComPtr<IDeviceInformation> device;
        HString id;
        DWORD place = 0;
        if (FAILED(hr = devices->GetAt(index, &device)) ||
            FAILED(hr = device->get_Id(id.GetAddressOf())) ||
            FAILED(hr = GetSensorPlace(id.GetRawBuffer(nullptr), &place)))
        {
            return hr;
        }
        if (place == SensorPlaceScreen)
        {
            hr = sensors->FromId(id.Get(), sensor);
            if (FAILED(hr))
            {
                return hr;
            }
            isFound = true;
        }
    }
    return isFound ? S_OK : HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}

HRESULT FindSensor(Sensors::IProximitySensor **sensor)
{
    *sensor = nullptr;

    ComPtr<Sensors::IProximitySensorStatics> sensors;
    HRESULT hr = RoGetActivationFactory(
        HStringReference(RuntimeClass_Windows_Devices_Sensors_ProximitySensor).Get(), IID_PPV_ARGS(&sensors));
    if (FAILED(hr))
    {
        return hr;
    }

    HString selector;
    hr = sensors->GetDeviceSelector(selector.GetAddressOf());
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<IDeviceInformationStatics> information;
    hr = RoGetActivationFactory(
        HStringReference(RuntimeClass_Windows_Devices_Enumeration_DeviceInformation).Get(), IID_PPV_ARGS(&information));
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<FindDevicesOperation> operation;
    ComPtr<DeviceList> devices;
    unsigned count = 0;
    if (FAILED(hr = information->FindAllAsyncAqsFilter(selector.Get(), &operation)) ||
        FAILED(hr = WaitForDevices(operation.Get(), &devices)) ||
        FAILED(hr = devices->get_Size(&count)))
    {
        return hr;
    }

    if (count == 1)
    {
        ComPtr<IDeviceInformation> device;
        HString id;
        if (FAILED(hr = devices->GetAt(0, &device)) ||
            FAILED(hr = device->get_Id(id.GetAddressOf())) ||
            FAILED(hr = sensors->FromId(id.Get(), sensor)))
        {
            return hr;
        }
    }
    else if (count > 1)
    {
        FindMarkedSensor(devices.Get(), sensors.Get(), sensor);
    }
    return S_OK;
}

class ProximitySensor : public PresenterObject<IProximitySensor>
{
public:
    ProximitySensor() = default;
    ~ProximitySensor();

    IFACEMETHODIMP Advise(IProximitySensorEvents *events) override;
    IFACEMETHODIMP Unadvise(IProximitySensorEvents *events) override;
    IFACEMETHODIMP IsNear(DWORD *isNear) override;

private:
    HRESULT Start();
    void Stop();
    HRESULT OnReadingChanged();

    CriticalSection m_lock;
    ComPtr<Sensors::IProximitySensor> m_sensor;
    EventSinks<IProximitySensorEvents> m_sinks;
    EventRegistrationToken m_token = {};
    BOOL m_isStarted = FALSE;
};

ProximitySensor::~ProximitySensor()
{
    Stop();
}

HRESULT ProximitySensor::Advise(IProximitySensorEvents *events)
{
    ScopedLock lock(m_lock);
    if (m_sensor == nullptr)
    {
        HRESULT hr = FindSensor(&m_sensor);
        if (FAILED(hr))
        {
            return hr;
        }
    }

    //
    // Without events of the sensor the caller stays in the list all the same
    //
    Start();
    return m_sinks.Add(events);
}

HRESULT ProximitySensor::Unadvise(IProximitySensorEvents *events)
{
    ScopedLock lock(m_lock);
    HRESULT hr = m_sinks.Remove(events);
    if (SUCCEEDED(hr) && m_sinks.IsEmpty())
    {
        Stop();
    }
    return hr;
}

HRESULT ProximitySensor::IsNear(DWORD *isNear)
{
    *isNear = FALSE;
    if (m_sensor == nullptr)
    {
        return S_OK;
    }

    ComPtr<Sensors::IProximitySensorReading> reading;
    HRESULT hr = m_sensor->GetCurrentReading(&reading);
    if (FAILED(hr))
    {
        return hr;
    }
    boolean isDetected = FALSE;
    hr = reading->get_IsDetected(&isDetected);
    if (FAILED(hr))
    {
        return hr;
    }
    *isNear = isDetected;
    return S_OK;
}

HRESULT ProximitySensor::Start()
{
    if (m_isStarted || m_sensor == nullptr)
    {
        return S_OK;
    }

    ComPtr<ReadingHandler> handler = Callback<ReadingHandler>(
        [this](Sensors::IProximitySensor*, Sensors::IProximitySensorReadingChangedEventArgs*) -> HRESULT
        {
            return OnReadingChanged();
        });
    HRESULT hr = m_sensor->add_ReadingChanged(handler.Get(), &m_token);
    if (FAILED(hr))
    {
        return hr;
    }
    m_isStarted = TRUE;
    return S_OK;
}

void ProximitySensor::Stop()
{
    if (m_isStarted)
    {
        m_sensor->remove_ReadingChanged(m_token);
        m_isStarted = FALSE;
    }
}

HRESULT ProximitySensor::OnReadingChanged()
{
    ScopedLock lock(m_lock);
    EventSinks<IProximitySensorEvents>::List sinks;
    HRESULT hr = m_sinks.Copy(&sinks);
    lock.Leave();
    if (FAILED(hr))
    {
        return hr;
    }

    //
    // The listeners must not be called under the lock
    //
    Expect(m_lock.Get()->OwningThread != ULongToHandle(GetCurrentThreadId()));
    for (const ComPtr<IProximitySensorEvents> &sink : sinks)
    {
        sink->OnReadingChanged(this);
    }
    return S_OK;
}
}

HRESULT CreateProximitySensor(IProximitySensor **sensor)
{
    *sensor = nullptr;
    ComPtr<ProximitySensor> made = MakePresenter<ProximitySensor>();
    if (made == nullptr)
    {
        return E_OUTOFMEMORY;
    }
    *sensor = made.Detach();
    return S_OK;
}
