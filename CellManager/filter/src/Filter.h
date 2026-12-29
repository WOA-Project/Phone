/*++

Module Name:

    Filter.h

Abstract:

    A filter between the WWAN service and the driver of a modem. It sees the
    control requests (OIDs) and the answers of the driver, not the data. What
    the Cell Manager service asked for goes to it and not to the driver.

--*/

#pragma once

#include <ndis.h>
#include <windef.h>
#pragma warning(push)
#pragma warning(disable : 4201 4214)       // in the headers of the kit
#include <wwan.h>
#include <ndiswwan.h>
#pragma warning(pop)
#include <TraceLoggingProvider.h>

#include "..\inc\CellManagerFilterIo.h"

#define FILTER_TAG 'FlCM'

//
// The instance id in the INF, and the name the service has there.
//
#define FILTER_UNIQUE_NAME L"{8FFAB29D-9FE8-42F0-A933-11DFF4691905}"
#define FILTER_SERVICE_NAME L"CellManagerFilter"
#define FILTER_FRIENDLY_NAME L"Cell Manager Modem Filter"

//
// The filter on one adapter.
//
typedef struct _FILTER_ADAPTER
{
    LIST_ENTRY Link;                        // see Hold.c
    EX_RUNDOWN_REF Rundown;                 // held while the service indicates something
    NDIS_HANDLE FilterHandle;
    NET_IFINDEX InterfaceIndex;
    NET_LUID InterfaceLuid;
    BOOLEAN PhoneModem;                     // the driver has the extension for Windows Phone
    ULONG DriverMajor;                      // of the MBB interface, from OID_WWAN_DRIVER_CAPS
    ULONG DriverMinor;
    ULONG ClaimCount;                       // what the service answers, see Hold.c
    CMF_CLAIM Claims[CMF_MAX_CLAIMS];
    NDIS_SPIN_LOCK Lock;
    PNDIS_OID_REQUEST PendingRequest;       // the original, NDIS sends one at a time
} FILTER_ADAPTER, *PFILTER_ADAPTER;

//
// What a copy of a request belongs to, kept in its SourceReserved.
//
typedef struct _FILTER_REQUEST_CONTEXT
{
    PNDIS_OID_REQUEST Original;
} FILTER_REQUEST_CONTEXT, *PFILTER_REQUEST_CONTEXT;

extern NDIS_HANDLE g_FilterDriverHandle;
extern const GUID PhoneExtensionService;
extern const GUID CellManagerFilterDeviceClass;

//
// Driver.c
//
DRIVER_INITIALIZE DriverEntry;

//
// Adapter.c
//
FILTER_ATTACH FilterAttach;
FILTER_DETACH FilterDetach;
FILTER_RESTART FilterRestart;
FILTER_PAUSE FilterPause;

//
// Request.c
//
FILTER_OID_REQUEST FilterOidRequest;
FILTER_OID_REQUEST_COMPLETE FilterOidRequestComplete;
FILTER_CANCEL_OID_REQUEST FilterCancelOidRequest;
FILTER_STATUS FilterStatus;

//
// Hold.c
//
VOID HoldInitialize(VOID);
VOID HoldAddAdapter(_In_ PFILTER_ADAPTER Adapter);
VOID HoldFailAdapter(_In_ PFILTER_ADAPTER Adapter);
VOID HoldRemoveAdapter(_In_ PFILTER_ADAPTER Adapter);
BOOLEAN HoldRequest(_In_ PFILTER_ADAPTER Adapter, _In_ PNDIS_OID_REQUEST OidRequest);
BOOLEAN HoldCancel(_In_ PFILTER_ADAPTER Adapter, _In_ PVOID RequestId);
BOOLEAN HoldFilterIndication(_In_ PFILTER_ADAPTER Adapter, _In_ PNDIS_STATUS_INDICATION Indication);
NTSTATUS HoldConnect(VOID);
VOID HoldDisconnect(VOID);
NTSTATUS HoldSetClaims(_In_ const CMF_CLAIMS *Claims);
VOID HoldSeeResult(_In_ PFILTER_ADAPTER Adapter, _In_ PNDIS_OID_REQUEST OidRequest);
NTSTATUS HoldQueryAdapter(_Inout_ PCMF_ADAPTER Query);
BOOLEAN HoldHasRequest(VOID);
BOOLEAN HoldNextRequest(_Out_ PCMF_REQUEST Buffer);
NTSTATUS HoldIndicate(_In_ PCMF_STATUS Status);

//
// Control.c
//
NTSTATUS ControlStart(VOID);
VOID ControlStop(VOID);
VOID ControlRequestReady(VOID);

//
// Trace.c
//
NTSTATUS TraceStart(VOID);
VOID TraceStop(VOID);
VOID TraceAttached(_In_ PFILTER_ADAPTER Adapter);
VOID TraceDetached(_In_ PFILTER_ADAPTER Adapter);
VOID TraceRequest(_In_ PFILTER_ADAPTER Adapter, _In_ PNDIS_OID_REQUEST Request);
VOID TraceRequestComplete(_In_ PFILTER_ADAPTER Adapter, _In_ PNDIS_OID_REQUEST Request, _In_ NDIS_STATUS Status);
VOID TraceStatus(_In_ PFILTER_ADAPTER Adapter, _In_ PNDIS_STATUS_INDICATION Indication);
