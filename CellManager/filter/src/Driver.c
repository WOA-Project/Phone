/*++

Module Name:

    Driver.c

Abstract:

    Start and end of the driver.

--*/

#include "Filter.h"

NDIS_HANDLE g_FilterDriverHandle;

//
// The device service of the extension, from wpmbbextensiondef.h.
//
const GUID PhoneExtensionService =
    { 0x84a3bfbf, 0xf1d8, 0x496e, { 0x9f, 0x05, 0xd3, 0xde, 0x70, 0x97, 0x31, 0x52 } };

const GUID CellManagerFilterDeviceClass =
    { 0x2c1ff2c5, 0x7b0a, 0x4d0e, { 0x8e, 0x0c, 0x5e, 0x6a, 0x3b, 0x91, 0xd4, 0x27 } };

static DRIVER_UNLOAD DriverUnload;

#pragma alloc_text(INIT, DriverEntry)
#pragma alloc_text(PAGE, DriverUnload)

_Use_decl_annotations_
NTSTATUS
DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath)
{
    NDIS_FILTER_DRIVER_CHARACTERISTICS characteristics;
    NDIS_STATUS status;

    UNREFERENCED_PARAMETER(RegistryPath);

    //
    // Without its trace the filter still has to let everything through.
    //
    (VOID)TraceStart();
    HoldInitialize();

    //
    // There are no functions for data, so NDIS leaves the filter out of its way.
    //
    NdisZeroMemory(&characteristics, sizeof(characteristics));
    characteristics.Header.Type = NDIS_OBJECT_TYPE_FILTER_DRIVER_CHARACTERISTICS;
    characteristics.Header.Revision = NDIS_FILTER_CHARACTERISTICS_REVISION_2;
    characteristics.Header.Size = NDIS_SIZEOF_FILTER_DRIVER_CHARACTERISTICS_REVISION_2;
    characteristics.MajorNdisVersion = NDIS_FILTER_MAJOR_VERSION;
    characteristics.MinorNdisVersion = NDIS_FILTER_MINOR_VERSION;
    characteristics.MajorDriverVersion = 1;
    characteristics.MinorDriverVersion = 0;
    RtlInitUnicodeString(&characteristics.FriendlyName, FILTER_FRIENDLY_NAME);
    RtlInitUnicodeString(&characteristics.UniqueName, FILTER_UNIQUE_NAME);
    RtlInitUnicodeString(&characteristics.ServiceName, FILTER_SERVICE_NAME);
    characteristics.AttachHandler = FilterAttach;
    characteristics.DetachHandler = FilterDetach;
    characteristics.RestartHandler = FilterRestart;
    characteristics.PauseHandler = FilterPause;
    characteristics.OidRequestHandler = FilterOidRequest;
    characteristics.OidRequestCompleteHandler = FilterOidRequestComplete;
    characteristics.CancelOidRequestHandler = FilterCancelOidRequest;
    characteristics.StatusHandler = FilterStatus;

    DriverObject->DriverUnload = DriverUnload;

    status = NdisFRegisterFilterDriver(DriverObject, NULL, &characteristics, &g_FilterDriverHandle);
    if (status != NDIS_STATUS_SUCCESS)
    {
        TraceStop();
        return status;
    }

    //
    // Without the device there is no service, and the driver answers everything.
    //
    (VOID)ControlStart();
    return STATUS_SUCCESS;
}

_Use_decl_annotations_
static VOID
DriverUnload(PDRIVER_OBJECT DriverObject)
{
    PAGED_CODE();
    UNREFERENCED_PARAMETER(DriverObject);

    ControlStop();
    NdisFDeregisterFilterDriver(g_FilterDriverHandle);
    TraceStop();
}
