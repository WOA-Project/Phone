/*++

Module Name:

    Request.c

Abstract:

    Requests that are not held go down to the driver as a copy, which NDIS wants, and the results
    go back into the original. Indications of the driver go up.

--*/

#include "Filter.h"

static PFILTER_REQUEST_CONTEXT
RequestContext(_In_ PNDIS_OID_REQUEST Request)
{
    C_ASSERT(sizeof(FILTER_REQUEST_CONTEXT) <= sizeof(Request->SourceReserved));
    return (PFILTER_REQUEST_CONTEXT)Request->SourceReserved;
}

static VOID
CopyResults(_Inout_ PNDIS_OID_REQUEST Original, _In_ PNDIS_OID_REQUEST Copy)
{
    switch (Original->RequestType)
    {
    case NdisRequestMethod:
        Original->DATA.METHOD_INFORMATION.OutputBufferLength = Copy->DATA.METHOD_INFORMATION.OutputBufferLength;
        Original->DATA.METHOD_INFORMATION.BytesRead = Copy->DATA.METHOD_INFORMATION.BytesRead;
        Original->DATA.METHOD_INFORMATION.BytesNeeded = Copy->DATA.METHOD_INFORMATION.BytesNeeded;
        Original->DATA.METHOD_INFORMATION.BytesWritten = Copy->DATA.METHOD_INFORMATION.BytesWritten;
        break;

    case NdisRequestSetInformation:
        Original->DATA.SET_INFORMATION.BytesRead = Copy->DATA.SET_INFORMATION.BytesRead;
        Original->DATA.SET_INFORMATION.BytesNeeded = Copy->DATA.SET_INFORMATION.BytesNeeded;
        break;

    case NdisRequestQueryInformation:
    case NdisRequestQueryStatistics:
    default:
        Original->DATA.QUERY_INFORMATION.BytesWritten = Copy->DATA.QUERY_INFORMATION.BytesWritten;
        Original->DATA.QUERY_INFORMATION.BytesNeeded = Copy->DATA.QUERY_INFORMATION.BytesNeeded;
        break;
    }
}

//
// Frees the copy and returns the original.
//
static PNDIS_OID_REQUEST
FinishRequest(_In_ PFILTER_ADAPTER Adapter, _In_ PNDIS_OID_REQUEST Copy, _In_ NDIS_STATUS Status)
{
    PNDIS_OID_REQUEST original = RequestContext(Copy)->Original;

    NdisAcquireSpinLock(&Adapter->Lock);
    Adapter->PendingRequest = NULL;
    NdisReleaseSpinLock(&Adapter->Lock);

    CopyResults(original, Copy);
    TraceRequestComplete(Adapter, original, Status);
    if (Status == NDIS_STATUS_SUCCESS)
    {
        HoldSeeResult(Adapter, original);
    }
    NdisFreeCloneOidRequest(Adapter->FilterHandle, Copy);
    return original;
}

_Use_decl_annotations_
NDIS_STATUS
FilterOidRequest(NDIS_HANDLE FilterModuleContext, PNDIS_OID_REQUEST OidRequest)
{
    PFILTER_ADAPTER adapter = FilterModuleContext;
    PNDIS_OID_REQUEST copy;
    NDIS_STATUS status;

    if (HoldRequest(adapter, OidRequest))
    {
        TraceRequest(adapter, OidRequest);
        TraceRequestComplete(adapter, OidRequest, NDIS_STATUS_INDICATION_REQUIRED);
        return NDIS_STATUS_INDICATION_REQUIRED;
    }

    status = NdisAllocateCloneOidRequest(adapter->FilterHandle, OidRequest, FILTER_TAG, &copy);
    if (status != NDIS_STATUS_SUCCESS)
    {
        return status;
    }

    //
    // The indication that answers a request has its id.
    //
    copy->RequestId = OidRequest->RequestId;
    RequestContext(copy)->Original = OidRequest;

    NdisAcquireSpinLock(&adapter->Lock);
    adapter->PendingRequest = copy;
    NdisReleaseSpinLock(&adapter->Lock);

    TraceRequest(adapter, OidRequest);

    status = NdisFOidRequest(adapter->FilterHandle, copy);
    if (status != NDIS_STATUS_PENDING)
    {
        (VOID)FinishRequest(adapter, copy, status);
    }
    return status;
}

_Use_decl_annotations_
VOID
FilterOidRequestComplete(NDIS_HANDLE FilterModuleContext, PNDIS_OID_REQUEST Request, NDIS_STATUS Status)
{
    PFILTER_ADAPTER adapter = FilterModuleContext;
    PNDIS_OID_REQUEST original = FinishRequest(adapter, Request, Status);

    NdisFOidRequestComplete(adapter->FilterHandle, original, Status);
}

_Use_decl_annotations_
VOID
FilterCancelOidRequest(NDIS_HANDLE FilterModuleContext, PVOID RequestId)
{
    PFILTER_ADAPTER adapter = FilterModuleContext;
    BOOLEAN cancel;

    if (HoldCancel(adapter, RequestId))
    {
        return;
    }

    NdisAcquireSpinLock(&adapter->Lock);
    cancel = (adapter->PendingRequest != NULL) && (adapter->PendingRequest->RequestId == RequestId);
    NdisReleaseSpinLock(&adapter->Lock);

    if (cancel)
    {
        NdisFCancelOidRequest(adapter->FilterHandle, RequestId);
    }
}

_Use_decl_annotations_
VOID
FilterStatus(NDIS_HANDLE FilterModuleContext, PNDIS_STATUS_INDICATION StatusIndication)
{
    PFILTER_ADAPTER adapter = FilterModuleContext;

    TraceStatus(adapter, StatusIndication);
    if (!HoldFilterIndication(adapter, StatusIndication))
    {
        NdisFIndicateStatus(adapter->FilterHandle, StatusIndication);
    }
}
