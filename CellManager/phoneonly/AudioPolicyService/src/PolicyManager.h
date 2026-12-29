/*++

Module Name:

    PolicyManager.h

Abstract:

    Gives the policy manager of Windows the volume groups that it has on phones. The policy manager of a phone is the same
    one with a CVolumeManager, and all calls that lead to it still arrive on desktop, where they do nothing.

    This class is not from the phone, it only connects the two.

Environment:

    User mode, ARM64. Runs inside the Windows Audio service

--*/

#pragma once
#include "VolumeManager.h"
#include <map>
#include <wrl/client.h>

//
// Where things are, depending on the build. The interface ID of IAudioPolicyNotificationManager tells.
//
struct PolicyManagerLayout
{
    GUID NotificationManager;

    //
    // Slots of IAudioPolicyNotificationManager
    //
    ULONG NotifyVolumeGroupVolumeChange; // the next two are NotifyVolumeGroupMuteChange and NotifyBalanceGroupBalanceChange
    ULONG RefreshPolicyVolumes;          // 0: there is none

    //
    // Slots of IAudioPolicyManager
    //
    ULONG OnCellularCallStateChanged;
    ULONG Shutdown;

    ULONG GetVolumeStrip; // slot of IVolumeProvider
};

class PolicyManager final : private VolumeSystem, private IMMNotificationClient
{
    template <class Type>
    using ComPtr = Microsoft::WRL::ComPtr<Type>;

    //
    // The method table of one interface, exchanged for a copy
    //
    struct Interface
    {
        IUnknown *Object = nullptr;
        void **Original = nullptr;
        void **Copy = nullptr; // never freed, a call may still be on its way through it

        HRESULT Attach(IUnknown *object);
        void Replace(ULONG slot, void *function);
        void Commit();
        void Detach();
    };

    bool m_attached = false;
    const PolicyManagerLayout *m_layout = nullptr;
    Interface m_policyManager;
    Interface m_notificationManager;
    Interface m_sessionEvents;
    ComPtr<IUnknown> m_volumeProvider;
    ComPtr<IUnknown> m_telephonyControl;
    ComPtr<IMMDeviceEnumerator> m_enumerator;

    //
    // Everything that changes a volume runs here, one after another. So the volume manager needs no lock.
    //
    SerialWorkQueue m_queue;
    std::unique_ptr<VolumeManager> m_volumes;
    bool m_started = false;
    SRWLOCK m_startedLock = SRWLOCK_INIT; // so that Shutdown waits for others who use m_volumes

    std::map<std::wstring, int> m_cellularCalls; // for each endpoint
    CRITICAL_SECTION m_cellularCallsSection;

    //
    // Sessions that play, for builds whose policy manager does not keep them itself. Only touched on the queue.
    //
    std::map<ComPtr<IUnknown>, ULONG> m_playingSessions;

    PolicyManager();

    void Start();
    void RefreshPolicyVolumes();
    void HandleStreamStateChanged(IUnknown *session, IUnknown *stream, AudioStreamState state);
    HRESULT VolumeGroupVolumeChanged(PCWSTR endpoint, PCWSTR group, const GUID& context, float volume);
    HRESULT VolumeGroupMuteChanged(PCWSTR endpoint, PCWSTR group, bool mute);

    //
    // In the slots
    //
    static HRESULT STDMETHODCALLTYPE GetPolicyVolumeForStreamClass(IUnknown *self, IUnknown *client,
                                                                   StreamCategoryPolicyVolumes *volumes);
    static HRESULT STDMETHODCALLTYPE OnCellularCallStateChanged(IUnknown *self, IUnknown *process, ULONG flow,
                                                                PCWSTR endpoint, ULONG state);
    static ULONG_PTR STDMETHODCALLTYPE Shutdown(IUnknown *self);
    static HRESULT STDMETHODCALLTYPE NotifyVolumeGroupVolume(IUnknown *self, PCWSTR endpoint, PCWSTR group,
                                                             const GUID *context, float volume);
    static HRESULT STDMETHODCALLTYPE NotifyVolumeGroupMute(IUnknown *self, PCWSTR endpoint, PCWSTR group, bool mute);
    static HRESULT STDMETHODCALLTYPE NotifyBalanceGroupBalance(IUnknown *self, PCWSTR group, float balance);
    static HRESULT STDMETHODCALLTYPE OnStreamStateChanged(IUnknown *self, IUnknown *session, ULONG oldState, ULONG newState,
                                                          IUnknown *stream);

    //
    // VolumeSystem
    //
    HKEY MachineKey() override;
    IMMDeviceEnumerator *Enumerator() override;
    HRESULT GetVolumeStrip(PCWSTR endpoint, IUnknown **strip) override;
    bool IsCellularCallActive(PCWSTR endpoint) override;
    HRESULT SetCellularVolume(float volume) override;
    void PublishVolumeContext(const void *data, ULONG size) override;
    HRESULT NotifyVolumeGroupVolumeChange(PCWSTR endpoint, PCWSTR group, const GUID& context, float volume) override;
    HRESULT NotifyVolumeGroupMuteChange(PCWSTR endpoint, PCWSTR group, bool mute) override;
    HRESULT BeginGracePeriod(PCWSTR endpoint, PCWSTR group, DWORD milliseconds,
                             std::unique_ptr<SerialWorkQueue::Timer>& timer) override;

    //
    // IMMNotificationClient. There is only one of this class and it stays, so it does not count references.
    //
    IFACEMETHODIMP QueryInterface(REFIID id, void **object) override;
    IFACEMETHODIMP_(ULONG) AddRef() override;
    IFACEMETHODIMP_(ULONG) Release() override;
    IFACEMETHODIMP OnDeviceStateChanged(PCWSTR endpoint, DWORD state) override;
    IFACEMETHODIMP OnDeviceAdded(PCWSTR endpoint) override;
    IFACEMETHODIMP OnDeviceRemoved(PCWSTR endpoint) override;
    IFACEMETHODIMP OnDefaultDeviceChanged(EDataFlow flow, ERole role, PCWSTR endpoint) override;
    IFACEMETHODIMP OnPropertyValueChanged(PCWSTR endpoint, const PROPERTYKEY key) override;

public:
    static PolicyManager& Instance();

    //
    // policyManager: what ActivatePolicyManager of Windows made. telephonyControl may be null, newer builds have none.
    // After a failure everything is as Windows made it.
    //
    HRESULT Attach(IUnknown *policyManager, IUnknown *volumeProvider, IUnknown *telephonyControl);
};
