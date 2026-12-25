/*++

Module Name:

    Audio Syncing Controller.cpp

Abstract:

    TODO: abstract

Environment:

    User mode, ARM64

--*/

#include "Audio Syncing Controller.h"
#include "Topology Telephony Controller.h"
#include <endpointvolume.h>
#include <iostream>

HRESULT hr = S_OK;
IMMDeviceEnumerator *deviceEnumerator = NULL;

TelephonyController Telephony;

class CVolumeOtherNotification;
static CVolumeOtherNotification *g_TelephonyVolumeNotification = NULL;
static IAudioEndpointVolume *g_TelephonyEndpointVolume = NULL;

float
GetSystemVolume()
{
    HRESULT hr;

    IMMDeviceEnumerator *deviceEnumerator = NULL;
    IMMDevice *defaultDevice = NULL;
    IAudioEndpointVolume *endpointVolume = NULL;

    float currentVolume = 1.0f;

    hr = CoInitialize(NULL);

    hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), NULL, CLSCTX_INPROC_SERVER,
                          __uuidof(IMMDeviceEnumerator), (LPVOID *)&deviceEnumerator);

    if (SUCCEEDED(hr) && deviceEnumerator != NULL)
    {
        hr = deviceEnumerator->GetDefaultAudioEndpoint(eRender, eConsole, &defaultDevice);

        deviceEnumerator->Release();
        deviceEnumerator = NULL;
    }

    if (SUCCEEDED(hr) && defaultDevice != NULL)
    {
        hr = defaultDevice->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, NULL,
                                     (LPVOID *)&endpointVolume);

        defaultDevice->Release();
        defaultDevice = NULL;
    }

    if (SUCCEEDED(hr) && endpointVolume != NULL)
    {
        endpointVolume->GetMasterVolumeLevelScalar(&currentVolume);

        endpointVolume->Release();
        endpointVolume = NULL;
    }

    CoUninitialize();

    return currentVolume;
}

BOOL
GetIsMuted()
{
    HRESULT hr;

    IMMDeviceEnumerator *deviceEnumerator = NULL;
    IMMDevice *defaultDevice = NULL;
    IAudioEndpointVolume *endpointVolume = NULL;

    BOOL currentMute = FALSE;

    hr = CoInitialize(NULL);

    hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), NULL, CLSCTX_INPROC_SERVER,
                          __uuidof(IMMDeviceEnumerator), (LPVOID *)&deviceEnumerator);

    if (SUCCEEDED(hr) && deviceEnumerator != NULL)
    {
        hr = deviceEnumerator->GetDefaultAudioEndpoint(eRender, eConsole, &defaultDevice);

        deviceEnumerator->Release();
        deviceEnumerator = NULL;
    }

    if (SUCCEEDED(hr) && defaultDevice != NULL)
    {
        hr = defaultDevice->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, NULL,
                                     (LPVOID *)&endpointVolume);

        defaultDevice->Release();
        defaultDevice = NULL;
    }

    if (SUCCEEDED(hr) && endpointVolume != NULL)
    {
        endpointVolume->GetMute(&currentMute);

        endpointVolume->Release();
        endpointVolume = NULL;
    }

    CoUninitialize();

    return currentMute;
}

class CVolumeNotification : public IAudioEndpointVolumeCallback
{
    LONG m_RefCount;

    ~CVolumeNotification()
    {
    }

  public:
    CVolumeNotification() : m_RefCount(1)
    {
    }

    STDMETHODIMP_(ULONG) AddRef()
    {
        return InterlockedIncrement(&m_RefCount);
    }

    STDMETHODIMP_(ULONG) Release()
    {
        LONG ref = InterlockedDecrement(&m_RefCount);

        if (ref == 0)
        {
            delete this;
        }

        return ref;
    }

    STDMETHODIMP
    QueryInterface(REFIID IID,
                   void **ReturnValue)
    {
        if (ReturnValue == NULL)
        {
            return E_POINTER;
        }

        *ReturnValue = NULL;

        if (IID == IID_IUnknown || IID == __uuidof(IAudioEndpointVolumeCallback))
        {
            *ReturnValue = static_cast<IAudioEndpointVolumeCallback *>(this);

            AddRef();
            return S_OK;
        }

        return E_NOINTERFACE;
    }

    STDMETHODIMP
    OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA NotificationData)
    {
        if (NotificationData == NULL)
        {
            return E_POINTER;
        }

        const float DesiredVolume = NotificationData->fMasterVolume;

        const BOOL DesiredMute = NotificationData->bMuted;

        if (DesiredMute)
        {
            Telephony.SetTelephonyVolume(0);
        }
        else
        {
            Telephony.SetTelephonyVolume(DesiredVolume);
        }

        return S_OK;
    }
};

class CVolumeOtherNotification : public IAudioEndpointVolumeCallback
{
    LONG m_RefCount;

    ~CVolumeOtherNotification()
    {
    }

  public:
    CVolumeOtherNotification() : m_RefCount(1)
    {
    }

    STDMETHODIMP_(ULONG) AddRef()
    {
        return InterlockedIncrement(&m_RefCount);
    }

    STDMETHODIMP_(ULONG) Release()
    {
        LONG ref = InterlockedDecrement(&m_RefCount);

        if (ref == 0)
        {
            delete this;
        }

        return ref;
    }

    STDMETHODIMP
    QueryInterface(REFIID IID,
                   void **ReturnValue)
    {
        if (ReturnValue == NULL)
        {
            return E_POINTER;
        }

        *ReturnValue = NULL;

        if (IID == IID_IUnknown || IID == __uuidof(IAudioEndpointVolumeCallback))
        {
            *ReturnValue = static_cast<IAudioEndpointVolumeCallback *>(this);

            AddRef();
            return S_OK;
        }

        return E_NOINTERFACE;
    }

    STDMETHODIMP
    OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA NotificationData)
    {
        if (NotificationData == NULL)
        {
            return E_POINTER;
        }

        const float CurrentVolume = NotificationData->fMasterVolume;

        const BOOL CurrentMute = NotificationData->bMuted;

        const float DesiredVolume = GetSystemVolume();

        const BOOL DesiredMute = GetIsMuted();

        if (CurrentVolume != DesiredVolume || CurrentMute != DesiredMute)
        {
            if (DesiredMute)
            {
                Telephony.SetTelephonyVolume(0);
            }
            else
            {
                Telephony.SetTelephonyVolume(DesiredVolume);
            }
        }

        return S_OK;
    }
};

class CEndpointNotification : public IMMNotificationClient
{
    LONG m_RefCount;
    IAudioEndpointVolume *endpointVolume;
    CVolumeNotification *volumeNotification;

    ~CEndpointNotification()
    {
    }

  public:
    CEndpointNotification()
        : m_RefCount(1),
          endpointVolume(NULL),
          volumeNotification(NULL)
    {
        IMMDevice *defaultDevice = NULL;

        if (deviceEnumerator == NULL)
        {
            return;
        }

        hr = deviceEnumerator->GetDefaultAudioEndpoint(eRender, eConsole, &defaultDevice);

        if (FAILED(hr) || defaultDevice == NULL)
        {
            return;
        }

        hr = defaultDevice->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, NULL,
                                     (LPVOID *)&endpointVolume);

        defaultDevice->Release();
        defaultDevice = NULL;

        if (FAILED(hr) || endpointVolume == NULL)
        {
            return;
        }

        volumeNotification = new CVolumeNotification();

        if (volumeNotification != NULL)
        {
            endpointVolume->RegisterControlChangeNotify(volumeNotification);
        }
    }

    STDMETHODIMP_(ULONG) AddRef()
    {
        return InterlockedIncrement(&m_RefCount);
    }

    STDMETHODIMP_(ULONG) Release()
    {
        LONG ref = InterlockedDecrement(&m_RefCount);

        if (ref == 0)
        {
            if (endpointVolume != NULL)
            {
                if (volumeNotification != NULL)
                {
                    endpointVolume->UnregisterControlChangeNotify(volumeNotification);

                    volumeNotification->Release();
                    volumeNotification = NULL;
                }

                endpointVolume->Release();
                endpointVolume = NULL;
            }

            delete this;
        }

        return ref;
    }

    STDMETHODIMP
    QueryInterface(REFIID IID,
                   void **ReturnValue)
    {
        if (ReturnValue == NULL)
        {
            return E_POINTER;
        }

        *ReturnValue = NULL;

        if (IID == IID_IUnknown || IID == __uuidof(IMMNotificationClient))
        {
            *ReturnValue = static_cast<IMMNotificationClient *>(this);

            AddRef();
            return S_OK;
        }

        return E_NOINTERFACE;
    }

    STDMETHODIMP
    OnDefaultDeviceChanged(EDataFlow flow,
                           ERole role,
                           LPCWSTR pwstrDefaultDeviceId)
    {
        UNREFERENCED_PARAMETER(flow);
        UNREFERENCED_PARAMETER(role);
        UNREFERENCED_PARAMETER(pwstrDefaultDeviceId);

        if (endpointVolume != NULL)
        {
            if (volumeNotification != NULL)
            {
                endpointVolume->UnregisterControlChangeNotify(volumeNotification);

                volumeNotification->Release();
                volumeNotification = NULL;
            }

            endpointVolume->Release();
            endpointVolume = NULL;
        }

        IMMDevice *defaultDevice = NULL;

        if (deviceEnumerator == NULL)
        {
            return S_OK;
        }

        hr = deviceEnumerator->GetDefaultAudioEndpoint(eRender, eConsole, &defaultDevice);

        if (FAILED(hr) || defaultDevice == NULL)
        {
            return S_OK;
        }

        hr = defaultDevice->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, NULL,
                                     (LPVOID *)&endpointVolume);

        defaultDevice->Release();
        defaultDevice = NULL;

        if (FAILED(hr) || endpointVolume == NULL)
        {
            return S_OK;
        }

        volumeNotification = new CVolumeNotification();

        if (volumeNotification != NULL)
        {
            endpointVolume->RegisterControlChangeNotify(volumeNotification);
        }

        return S_OK;
    }

    STDMETHODIMP
    OnDeviceStateChanged(LPCWSTR,
                         DWORD)
    {
        return S_OK;
    }

    STDMETHODIMP
    OnDeviceAdded(LPCWSTR)
    {
        return S_OK;
    }

    STDMETHODIMP
    OnDeviceRemoved(LPCWSTR)
    {
        return S_OK;
    }

    STDMETHODIMP
    OnPropertyValueChanged(LPCWSTR,
                           const PROPERTYKEY)
    {
        return S_OK;
    }
};

CEndpointNotification *endpointNotification = NULL;

HRESULT
AudioSyncingController::Initialize()
{
    float currentVolume = 0.0f;
    BOOL currentMute = FALSE;

    CComPtr<IAudioEndpointVolume> endpointVolume;
    CComPtr<IMMDevice> defaultDevice;

    CComPtr<CVolumeOtherNotification> volumeNotification;

    std::cout << "AudioSyncingController::Initialize -> Telephony.Initialize" << std::endl;

    const auto TopologyTelInitialiseResult = Telephony.Initialize();

    std::cout << "AudioSyncingController::Initialize -> GetSystemVolume" << std::endl;
    currentVolume = GetSystemVolume();

    std::cout << "AudioSyncingController::Initialize -> GetIsMuted" << std::endl;
    currentMute = GetIsMuted();

    if (currentMute)
    {
        std::cout << "AudioSyncingController::Initialize -> SetTelephonyVolume(0)" << std::endl;
        Telephony.SetTelephonyVolume(0);
    }
    else
    {
        std::cout << "AudioSyncingController::Initialize -> SetTelephonyVolume" << std::endl;
        Telephony.SetTelephonyVolume(currentVolume);
    }

    hr = CoInitialize(NULL);

    hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), NULL, CLSCTX_INPROC_SERVER,
                          __uuidof(IMMDeviceEnumerator), (LPVOID *)&deviceEnumerator);

    if (SUCCEEDED(hr) && deviceEnumerator != NULL)
    {
        endpointNotification = new CEndpointNotification();

        if (endpointNotification != NULL)
        {
            deviceEnumerator->RegisterEndpointNotificationCallback(endpointNotification);
        }
    }

    volumeNotification.Attach(new CVolumeOtherNotification());

    defaultDevice = Telephony.GetMMDevice();

    if (defaultDevice != NULL && volumeNotification != NULL)
    {
        hr = defaultDevice->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, NULL,
                                     (VOID **)&endpointVolume);

        if (SUCCEEDED(hr) && endpointVolume != NULL)
        {
            endpointVolume->RegisterControlChangeNotify(volumeNotification);

            g_TelephonyEndpointVolume = endpointVolume.Detach();

            g_TelephonyVolumeNotification = volumeNotification.Detach();
        }
    }

    return ERROR_SUCCESS;
}

HRESULT
AudioSyncingController::DeInitialize()
{
    if (g_TelephonyEndpointVolume != NULL)
    {
        if (g_TelephonyVolumeNotification != NULL)
        {
            g_TelephonyEndpointVolume->UnregisterControlChangeNotify(g_TelephonyVolumeNotification);

            g_TelephonyVolumeNotification->Release();
            g_TelephonyVolumeNotification = NULL;
        }

        g_TelephonyEndpointVolume->Release();
        g_TelephonyEndpointVolume = NULL;
    }

    if (deviceEnumerator != NULL)
    {
        if (endpointNotification != NULL)
        {
            deviceEnumerator->UnregisterEndpointNotificationCallback(endpointNotification);

            endpointNotification->Release();
            endpointNotification = NULL;
        }

        deviceEnumerator->Release();
        deviceEnumerator = NULL;
    }

    CoUninitialize();

    return ERROR_SUCCESS;
}
