/*++

Module Name:

    Adapter.c

Abstract:

    The filter comes to an adapter and leaves it.

--*/

#include "Filter.h"

_Use_decl_annotations_
NDIS_STATUS
FilterAttach(
    NDIS_HANDLE NdisFilterHandle, NDIS_HANDLE FilterDriverContext, PNDIS_FILTER_ATTACH_PARAMETERS AttachParameters)
{
    NDIS_FILTER_ATTRIBUTES attributes;
    PFILTER_ADAPTER adapter;
    NDIS_STATUS status;

    UNREFERENCED_PARAMETER(FilterDriverContext);

    if (AttachParameters->MiniportMediaType != NdisMediumWirelessWan)
    {
        return NDIS_STATUS_UNSUPPORTED_MEDIA;
    }

    adapter = NdisAllocateMemoryWithTagPriority(NdisFilterHandle, sizeof(*adapter), FILTER_TAG, NormalPoolPriority);
    if (adapter == NULL)
    {
        return NDIS_STATUS_RESOURCES;
    }

    NdisZeroMemory(adapter, sizeof(*adapter));
    adapter->FilterHandle = NdisFilterHandle;
    adapter->InterfaceIndex = AttachParameters->BaseMiniportIfIndex;
    adapter->InterfaceLuid = AttachParameters->BaseMiniportNetLuid;
    NdisAllocateSpinLock(&adapter->Lock);

    NdisZeroMemory(&attributes, sizeof(attributes));
    attributes.Header.Type = NDIS_OBJECT_TYPE_FILTER_ATTRIBUTES;
    attributes.Header.Revision = NDIS_FILTER_ATTRIBUTES_REVISION_1;
    attributes.Header.Size = NDIS_SIZEOF_FILTER_ATTRIBUTES_REVISION_1;

    status = NdisFSetAttributes(NdisFilterHandle, adapter, &attributes);
    if (status != NDIS_STATUS_SUCCESS)
    {
        NdisFreeSpinLock(&adapter->Lock);
        NdisFreeMemory(adapter, 0, 0);
        return status;
    }

    HoldAddAdapter(adapter);
    TraceAttached(adapter);
    return NDIS_STATUS_SUCCESS;
}

_Use_decl_annotations_
VOID
FilterDetach(NDIS_HANDLE FilterModuleContext)
{
    PFILTER_ADAPTER adapter = FilterModuleContext;

    HoldRemoveAdapter(adapter);
    TraceDetached(adapter);
    NdisFreeSpinLock(&adapter->Lock);
    NdisFreeMemory(adapter, 0, 0);
}

_Use_decl_annotations_
NDIS_STATUS
FilterRestart(NDIS_HANDLE FilterModuleContext, PNDIS_FILTER_RESTART_PARAMETERS RestartParameters)
{
    UNREFERENCED_PARAMETER(FilterModuleContext);
    UNREFERENCED_PARAMETER(RestartParameters);

    return NDIS_STATUS_SUCCESS;
}

_Use_decl_annotations_
NDIS_STATUS
FilterPause(NDIS_HANDLE FilterModuleContext, PNDIS_FILTER_PAUSE_PARAMETERS PauseParameters)
{
    UNREFERENCED_PARAMETER(PauseParameters);

    HoldFailAdapter(FilterModuleContext);

    return NDIS_STATUS_SUCCESS;
}
