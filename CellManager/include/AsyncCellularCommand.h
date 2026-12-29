/*++

Module Name:

    AsyncCellularCommand.h

Abstract:

    Requests of the WWAN interface to the modem, and their answers.

--*/

#pragma once

#include "WwanTypes.h"

//
// A request that travels from an executor of the WWAN service to the modem
// container. The one who takes it calls Succeeded or Failed.
//
class AsyncCellularCommand
{
public:
    enum ASYNCCELLULARCMDTYPE : ULONG
    {
        GetVoiceDomain = 0,             // ULONG[0]
        GetImsCapabilities = 1,
        GetUiccCardInfo = 2,
        GetPositionInfo = 3,
        SetImsRoaming = 4,              // ULONG, sent as a BOOL
        ResetExecutorConfig = 5,
        ResetModem = 6,
        SoftSwap = 7,                   // ULONG, the slot
        VendorSpecific = 8,             // bytes for the modem
        ReloadMultivariantSettings = 9,
        GetUiccRecordStatus = 10,       // UICCFILEPATH_INPUT
        ReadUiccFile = 11,              // UICCFILEPATH_INPUT
        ReadUiccFileOfLine = 12,        // UICCFILE_OF_LINE_INPUT
        UnlockPin = 13,                 // UICC_PIN_INPUT
        EnablePin = 14,                 // UICC_PIN_INPUT
        DisablePin = 15,                // UICC_PIN_INPUT
        ChangePin = 16,                 // UICC_PIN_INPUT
        GetPinLockState = 17,           // UICC_PIN_INPUT
        ModemLogging = 18,
        EnableModemFilters = 19,
        DisableModemFilters = 20,
        StartModemLogs = 21,
        StopModemLogs = 22,
        DrainModemLogs = 23,
        DeactivatePerso = 24,           // MODEM_PERSO_INPUT
        PSRegistrationStatus = 25       // RILREGSTATUSINFO
    };

    //
    // The two structures with strings are copied into the command byte by byte;
    // see WwanAsyncCellularCommand.
    //
    struct UICC_PIN_INPUT
    {
        RILUICCKEYREF keyRef = RIL_UICCKEYREF_ALW;  // 0x00
        bool unblock = false;                       // 0x04: the PIN is a PUK
        BYTE lineId[43] = {};                       // 0x05
        std::string pin;                            // 0x30
        std::string newPin;                         // 0x50
    };

    struct MODEM_PERSO_INPUT
    {
        DWORD persoFeature = 0;                     // 0x00: RILPERSOFEATURE
        std::string code;                           // 0x08
    };

    struct UICCFILEPATH_INPUT
    {
        DWORD appType;                              // 0x00: RILUICCAPPTYPE
        DWORD filePathLength;                       // 0x04: number of words
        WORD filePath[8];                           // 0x08
        DWORD sizeOrRecord;                         // 0x18: how much to read, or the record
        DWORD iccIdLength;                          // 0x1C
        BYTE iccId[10];                             // 0x20
    };
    static_assert(sizeof(UICCFILEPATH_INPUT) == 0x2C, "UICCFILEPATH_INPUT");

    struct UICCFILE_OF_LINE_INPUT
    {
        UICCFILEPATH_INPUT file;                    // 0x00
        BYTE lineId[43];                            // 0x2C
    };
    static_assert(sizeof(UICCFILE_OF_LINE_INPUT) == 0x58, "UICCFILE_OF_LINE_INPUT");

    virtual ~AsyncCellularCommand() = default;
    virtual void Failed(HRESULT hr) = 0;
    virtual void Succeeded(void * const data, ULONG64 dataSize) = 0;

    ASYNCCELLULARCMDTYPE GetType() const { return m_type; }
    void *GetInput() const { return m_input; }
    ULONG64 GetInputSize() const { return m_inputSize; }

protected:
    explicit AsyncCellularCommand(ASYNCCELLULARCMDTYPE type) :
        m_type(type), m_input(nullptr), m_inputSize(0)
    {
    }

    ASYNCCELLULARCMDTYPE m_type;                    // 0x08
    void *m_input;                                  // 0x10
    ULONG64 m_inputSize;                            // 0x18
};

//
// The completions of the modem logs. Their interfaces are not part of
// CellularApi.h, only the methods are known from the class below.
//
struct IEnableModemFilterCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnEnableModemFiltersCompletion(HRESULT, LONG64) = 0;
};

struct IDisableModemFilterCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnDisableModemFiltersCompletion(HRESULT, LONG64) = 0;
};

struct IStartModemLogsCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnStartModemLogsCompletion(HRESULT, LONG64) = 0;
};

struct IStopModemLogsCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnStopModemLogsCompletion(HRESULT, LONG64) = 0;
};

struct IDrainModemLogsCompletion : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE OnDrainModemLogsCompletion(HRESULT, LONG64) = 0;
};

//
// The object the driver of the modem answers to. It owns the command; if it
// goes away before an answer came, the command fails.
//
class AsyncCellularCommandResponse :
    public IRawRegistrationStateChange,
    public IGetDMProfileInfoCompletion,
    public ISetDMProfileInfoCompletion,
    public IModemOpaqueCommandCompletion,
    public ISimpleModemCompletion,
    public IReadRecordCompletion,
    public IGetRecordStatusCompletion,
    public IPositionInfoCompletion,
    public IUnlockPinCompletion,
    public IEnablePinCompletion,
    public IChangePinCompletion,
    public IPinLockStateCompletion,
    public IUnblockPinCompletion,
    public IEnableModemFilterCompletion,
    public IDisableModemFilterCompletion,
    public IStartModemLogsCompletion,
    public IStopModemLogsCompletion,
    public IDrainModemLogsCompletion,
    public IPersoDeactivationCompletion,
    public ISetExecutorConfigCompletion
{
public:
    //
    // Null without a command or without memory. In the second case the command
    // stays with the caller.
    //
    static AsyncCellularCommandResponse *CreateInstance(AsyncCellularCommand *command);

    AsyncCellularCommand *GetCommand() const { return m_command; }

    //
    // For the requests that the modem container answers itself.
    //
    void SetCompleted() { m_completed = TRUE; }

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID iid, void **object) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    STDMETHODIMP OnRawRegistrationStatusChange(RILREGSTATUSINFO *status, ULONG count) override;
    STDMETHODIMP OnGetDMProfileConfigCompletion(HRESULT hr, RILDMCONFIGINFOVALUE *value, LONG64 context) override;
    STDMETHODIMP OnSetDMProfileConfigCompletion(HRESULT hr, LONG64 context) override;
    STDMETHODIMP OnEnableModemFiltersCompletion(HRESULT hr, LONG64 context) override;
    STDMETHODIMP OnDisableModemFiltersCompletion(HRESULT hr, LONG64 context) override;
    STDMETHODIMP OnStartModemLogsCompletion(HRESULT hr, LONG64 context) override;
    STDMETHODIMP OnStopModemLogsCompletion(HRESULT hr, LONG64 context) override;
    STDMETHODIMP OnDrainModemLogsCompletion(HRESULT hr, LONG64 context) override;
    STDMETHODIMP OnModemOpaqueCommandCompletion(HRESULT hr, BYTE *data, ULONG size, LONG64 context) override;
    STDMETHODIMP OnFinished(HRESULT hr, LONG64 context) override;
    STDMETHODIMP OnReadRecordCompletion(HRESULT hr, BYTE *data, ULONG size, LONG64 context) override;
    STDMETHODIMP OnGetRecordStatusCompletion(HRESULT hr, RILUICCRECORDSTATUS *status, ULONG size, LONG64 context) override;
    STDMETHODIMP OnGetPositionInfoCompletion(HRESULT hr, RILPOSITIONINFO_V2 *position, LONG64 context) override;
    STDMETHODIMP OnUnlockPinCompletion(HRESULT hr, LONG64 context) override;
    STDMETHODIMP OnEnablePinCompletion(HRESULT hr, LONG64 context) override;
    STDMETHODIMP OnChangePinCompletion(HRESULT hr, LONG64 context) override;
    STDMETHODIMP OnGetPinLockStateCompletion(HRESULT hr, RILUICCLOCKSTATE *lockState, ULONG size, LONG64 context) override;
    STDMETHODIMP OnUnblockPinCompletion(HRESULT hr, LONG64 context) override;
    STDMETHODIMP OnPersoDeactivationCompletion(HRESULT hr, RILPERSODEACTIVATIONSTATE *state, LONG64 context) override;
    STDMETHODIMP OnSetExecutorConfigCompletion(ULONG status, RILEXECUTORCONFIG *config, LONG64 context) override;

private:
    explicit AsyncCellularCommandResponse(AsyncCellularCommand *command);
    virtual ~AsyncCellularCommandResponse();

    BOOL m_completed;                               // 0xA0
    LONG m_refCount;                                // 0xA4
    AsyncCellularCommand *m_command;                // 0xA8
};
