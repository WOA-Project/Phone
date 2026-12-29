/*++

Module Name:

    DeviceInfoContainer.h

Abstract:

    Serial numbers and versions of the modem.

--*/

#pragma once

class CDeviceInfoContainer : public ICanInfoCompletion
{
public:
    //
    // Asks for one item after the other, then calls OnGetDeviceInfoDone with the context.
    //
    static HRESULT _GetDeviceInfo(ICan *can, IGetDeviceInfoDone *done, void *context);

    virtual HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **object) override;
    virtual ULONG STDMETHODCALLTYPE AddRef() override;
    virtual ULONG STDMETHODCALLTYPE Release() override;

    virtual HRESULT STDMETHODCALLTYPE OnGetInfoCompletion(HRESULT result, PCWSTR text, LONG64 context) override;

private:
    enum State : ULONG
    {
        StateStart = 0,
        StateManufacturer = 1,
        StateModel = 2,
        StateRevision = 3,
        StateSerialNumberGw = 4,
        StateSerialNumberCdma = 5,
        StateDone = 6
    };

    CDeviceInfoContainer(ICan *can, IGetDeviceInfoDone *done, void *context) :
        m_state(StateStart), m_can(can), m_done(done), m_refCount(1), m_context(context)
    {
    }

    ~CDeviceInfoContainer() = default;

    static HRESULT StoreItem(PWSTR item, size_t itemLength, PCWSTR text);

    WNF_CELL_DEVICE_INFO_TYPE m_deviceInfo;     // 0x008
    ULONG m_state;                              // 0x0F8
    CComPtr<ICan> m_can;                        // 0x100
    CComPtr<IGetDeviceInfoDone> m_done;         // 0x108
    volatile LONG m_refCount;                   // 0x110
    void *m_context;                            // 0x118
};
