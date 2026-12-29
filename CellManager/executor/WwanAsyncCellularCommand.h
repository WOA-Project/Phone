/*++

Module Name:

    WwanAsyncCellularCommand.h

Abstract:

    A command for the modem that CWwanExecutorRil sends through CellManager.

--*/

#pragma once

#include "AsyncCellularCommand.h"

//
// The command as the WWAN service sends it: the answer becomes a notification
// for the interface that asked.
//
class WwanAsyncCellularCommand : public AsyncCellularCommand
{
public:
    WwanAsyncCellularCommand(
        ASYNCCELLULARCMDTYPE type, const void *input, ULONG64 inputSize, ULONG requestId, REFGUID interfaceId);
    ~WwanAsyncCellularCommand() override;

    void Failed(HRESULT hr) override;
    void Succeeded(void * const data, ULONG64 dataSize) override;

private:
    void FillCellInfo(const RILPOSITIONINFOGSM& serving, std::vector<_WWAN_CELL_INFO>& cells);
    void FillCellInfo(const RILPOSITIONINFOUMTS& serving, std::vector<_WWAN_CELL_INFO>& cells);
    void FillCellInfo(const RILPOSITIONINFOTDSCDMA& serving, std::vector<_WWAN_CELL_INFO>& cells);
    void FillCellInfo(const RILPOSITIONINFOLTE& serving, std::vector<_WWAN_CELL_INFO>& cells);
    void FillCellInfo(const RILGSMNMR * const neighbors, ULONG count, std::vector<_WWAN_CELL_INFO>& cells);
    void FillCellInfo(const RILUMTSMRL * const neighbors, ULONG count, std::vector<_WWAN_CELL_INFO>& cells);
    void FillCellInfo(const RILTDSCDMAMRL * const neighbors, ULONG count, std::vector<_WWAN_CELL_INFO>& cells);
    void FillCellInfo(const RILEUTRAMRL * const neighbors, ULONG count, std::vector<_WWAN_CELL_INFO>& cells);
    void FillCellInfo(const RILC2KMRL * const neighbors, ULONG count, std::vector<_WWAN_CELL_INFO>& cells);
    void FillProviderId(ULONG mobileCountryCode, ULONG mobileNetworkCode, _WWAN_CELL_INFO& cell);

    void SendResult(ULONG notification, const void *header, ULONG headerSize, const void *data, ULONG dataSize) const;
    void WriteUiccEvent(const EVENT_DESCRIPTOR& descriptor) const;

    static const BYTE NetworkCodeLengthTable[125];

    ULONG m_reserved;                               // 0x20: never set
    ULONG m_requestId;                              // 0x24
    GUID m_interfaceId;                             // 0x28
    ULONG m_modemIndex;                             // 0x38
    ULONG m_executorIndex;                          // 0x3C
};
