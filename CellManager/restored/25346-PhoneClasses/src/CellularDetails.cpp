/*++

Module Name:

    CellularDetails.cpp

Abstract:

    PhoneLineCellularDetails, recovered from PhoneOm.dll of 22364. The original read the values from PhoneLinePublicInfo, which
    has lost them since. Here they come from the line itself.

    And the action that calls the voicemail.

Environment:

    User mode, ARM64

--*/

#include "PhoneLineClass.h"
#include "Client.h"
#include "MethodTable.h"
#include <wrl.h>
#include <wrl/async.h>
#include <windows.foundation.h>

using namespace Microsoft::WRL;
using ABI::Windows::Foundation::IAsyncAction;
using ABI::Windows::Foundation::IAsyncActionCompletedHandler;

namespace
{
const UINT MaximumText = 512;
const DWORD CellularLines = 0x80; // PhoneGetLinesEx

//
// The branding rules depend on the number of cellular lines. PhoneOm
// returns the enumeration error before it tries to choose a label.
//
HRESULT GetCellularLineCount(UINT *count)
{
    using GetLines = HRESULT(STDAPICALLTYPE *)(DWORD, GUID **, UINT *);

    static const auto getLines = reinterpret_cast<GetLines>(
        GetProcAddress(LoadWindowsModule(L"PhoneOm.dll"), "PhoneGetLinesEx"));

    if (getLines == nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }

    GUID *lines = nullptr;
    const HRESULT hr = getLines(CellularLines, &lines, count);
    if (lines != nullptr)
    {
        LocalFree(lines);
    }

    return hr;
}

class CellularDetails : public RuntimeClass<IPhoneLineCellularDetails, FtmBase>
{
    InspectableClass(L"Windows.ApplicationModel.Calls.PhoneLineCellularDetails", BaseTrust);

    GUID m_line = {};

    HRESULT Ask(FRONT_SIM_DETAILS *details) const
    {
        return AskPublic(FrontGetSimDetails, &m_line, details);
    }

public:
    HRESULT RuntimeClassInitialize(const GUID& line)
    {
        m_line = line;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_SimState(PhoneSimState *state) override
    {
        const PhoneSimState states[] = {SimUnknown,   SimPinNotRequired, SimNotInserted, SimInvalid,
                                        SimPinLocked, SimPukLocked,      SimPinUnlocked, SimDisabled};
        FRONT_SIM_DETAILS details = {};
        const HRESULT hr = Ask(&details);
        const UINT value = static_cast<UINT>(details.SimState);
        *state = (value < ARRAYSIZE(states)) ? states[value] : SimUnknown;
        return hr;
    }

    HRESULT STDMETHODCALLTYPE get_SimSlotIndex(int *slot) override
    {
        FRONT_SIM_DETAILS details = {};
        const HRESULT hr = Ask(&details);
        *slot = details.SimSlot;
        return hr;
    }

    HRESULT STDMETHODCALLTYPE get_IsModemOn(boolean *on) override
    {
        FRONT_SIM_DETAILS details = {};
        const HRESULT hr = Ask(&details);
        *on = details.ModemOn != 0;
        return hr;
    }

    HRESULT STDMETHODCALLTYPE get_RegistrationRejectCode(int *code) override
    {
        FRONT_SIM_DETAILS details = {};
        const HRESULT hr = Ask(&details);
        *code = details.RejectCode;
        return hr;
    }

    HRESULT STDMETHODCALLTYPE GetNetworkOperatorDisplayText(OperatorTextLocation location, HSTRING *text) override
    {
        *text = nullptr;

        UINT count = 0;
        const HRESULT hr = GetCellularLineCount(&count);
        if (FAILED(hr))
        {
            return hr;
        }

        DWORD place = 0;
        switch (location)
        {
        case OperatorTextTile:
            place = 4;
            break;
        case OperatorTextDialer:
            place = 2;
            break;
        case OperatorTextInCallUI:
            place = 1;
            break;
        }

        WCHAR buffer[MaximumText] = L"";
        const DWORD flags = LinePlaceText | place | (count > 1 ? LinePlaceSeveral : 0);
        const HRESULT result = AskPublic(FrontGetPlaceText, flags, &m_line, MaximumText, static_cast<PWSTR>(buffer));
        if (FAILED(result))
        {
            return result;
        }

        return WindowsCreateString(buffer, static_cast<UINT>(wcslen(buffer)), text);
    }
};

class VoicemailCall : public RuntimeClass<RuntimeClassFlags<WinRt>, IAsyncAction,
                                          AsyncBase<IAsyncActionCompletedHandler>, FtmBase>
{
    InspectableClass(L"Windows.Foundation.IAsyncAction", BaseTrust);

    GUID m_line = {};

    static void CALLBACK Run(PTP_CALLBACK_INSTANCE, void *context)
    {
        ComPtr<VoicemailCall> self;
        self.Attach(static_cast<VoicemailCall *>(context));
        const HRESULT hr = AskPublic(FrontCallVoicemail, &self->m_line);
        if (FAILED(hr))
        {
            self->TryTransitionToError(hr);
        }
        else
        {
            self->TryTransitionToCompleted();
        }
        self->FireCompletion();
    }

protected:
    HRESULT OnStart() override
    {
        AddRef(); // for Run
        if (TrySubmitThreadpoolCallback(&Run, this, nullptr))
        {
            return S_OK;
        }
        const DWORD error = GetLastError();
        Release();
        return HRESULT_FROM_WIN32(error);
    }

    void OnClose() override
    {
    }

    void OnCancel() override
    {
    }

public:
    HRESULT RuntimeClassInitialize(const GUID& line)
    {
        m_line = line;
        return Start();
    }

    HRESULT STDMETHODCALLTYPE put_Completed(IAsyncActionCompletedHandler *handler) override
    {
        return PutOnComplete(handler);
    }

    HRESULT STDMETHODCALLTYPE get_Completed(IAsyncActionCompletedHandler **handler) override
    {
        return GetOnComplete(handler);
    }

    HRESULT STDMETHODCALLTYPE GetResults() override
    {
        return CheckValidStateForResultsCall();
    }
};
}

HRESULT CreateCellularDetails(const GUID& line, IInspectable **details)
{
    ComPtr<CellularDetails> object;
    const HRESULT hr = MakeAndInitialize<CellularDetails>(&object, line);
    *details = SUCCEEDED(hr) ? static_cast<IPhoneLineCellularDetails *>(object.Detach()) : nullptr;
    return hr;
}

HRESULT CreateVoicemailCall(const GUID& line, IAsyncAction **action)
{
    ComPtr<VoicemailCall> object;
    const HRESULT hr = MakeAndInitialize<VoicemailCall>(&object, line);
    *action = SUCCEEDED(hr) ? static_cast<IAsyncAction *>(object.Detach()) : nullptr;
    return hr;
}
