/*++

Module Name:

    Control.c

Abstract:

    The device the Cell Manager service talks to. Only the system account may
    open it, and only once at a time.

--*/

#include "Filter.h"

#define DEVICE_NAME L"\\Device\\CellManagerFilter"
#define LINK_NAME L"\\DosDevices\\CellManagerFilter"

static NDIS_HANDLE g_DeviceHandle;

//
// The waits of the service, in a cancel-safe queue.
//
static IO_CSQ g_Waits;
static LIST_ENTRY g_WaitList;
static KSPIN_LOCK g_WaitLock;

static IO_CSQ_INSERT_IRP InsertWait;
static IO_CSQ_REMOVE_IRP RemoveWait;
static IO_CSQ_PEEK_NEXT_IRP PeekWait;
static IO_CSQ_ACQUIRE_LOCK AcquireWaits;
static IO_CSQ_RELEASE_LOCK ReleaseWaits;
static IO_CSQ_COMPLETE_CANCELED_IRP CompleteCanceledWait;

static DRIVER_DISPATCH DispatchCreate;
static DRIVER_DISPATCH DispatchCleanup;
static DRIVER_DISPATCH DispatchClose;
static DRIVER_DISPATCH DispatchControl;

_Use_decl_annotations_
static VOID
InsertWait(PIO_CSQ Csq, PIRP Irp)
{
    UNREFERENCED_PARAMETER(Csq);
    InsertTailList(&g_WaitList, &Irp->Tail.Overlay.ListEntry);
}

_Use_decl_annotations_
static VOID
RemoveWait(PIO_CSQ Csq, PIRP Irp)
{
    UNREFERENCED_PARAMETER(Csq);
    RemoveEntryList(&Irp->Tail.Overlay.ListEntry);
}

_Use_decl_annotations_
static PIRP
PeekWait(PIO_CSQ Csq, PIRP Irp, PVOID PeekContext)
{
    PLIST_ENTRY next = (Irp == NULL) ? g_WaitList.Flink : Irp->Tail.Overlay.ListEntry.Flink;

    UNREFERENCED_PARAMETER(Csq);
    UNREFERENCED_PARAMETER(PeekContext);
    return (next == &g_WaitList) ? NULL : CONTAINING_RECORD(next, IRP, Tail.Overlay.ListEntry);
}

_Use_decl_annotations_
static VOID
AcquireWaits(PIO_CSQ Csq, PKIRQL Irql)
{
    UNREFERENCED_PARAMETER(Csq);
    KeAcquireSpinLock(&g_WaitLock, Irql);
}

_Use_decl_annotations_
static VOID
ReleaseWaits(PIO_CSQ Csq, KIRQL Irql)
{
    UNREFERENCED_PARAMETER(Csq);
    KeReleaseSpinLock(&g_WaitLock, Irql);
}

static NTSTATUS
CompleteIrp(_In_ PIRP Irp, _In_ NTSTATUS Status, _In_ ULONG_PTR Information)
{
    Irp->IoStatus.Status = Status;
    Irp->IoStatus.Information = Information;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return Status;
}

_Use_decl_annotations_
static VOID
CompleteCanceledWait(PIO_CSQ Csq, PIRP Irp)
{
    UNREFERENCED_PARAMETER(Csq);
    (VOID)CompleteIrp(Irp, STATUS_CANCELLED, 0);
}

//
// Brings waits and requests together. A wait that comes too late for a request
// goes back into the queue; the loop then looks for a request once more, since
// one may have come in between.
//
VOID
ControlRequestReady(VOID)
{
    while (HoldHasRequest())
    {
        PIRP irp = IoCsqRemoveNextIrp(&g_Waits, NULL);

        if (irp == NULL)
        {
            return;
        }
        if (HoldNextRequest(irp->AssociatedIrp.SystemBuffer))
        {
            (VOID)CompleteIrp(irp, STATUS_SUCCESS, sizeof(CMF_REQUEST));
        }
        else
        {
            IoCsqInsertIrp(&g_Waits, irp, NULL);
        }
    }
}

_Use_decl_annotations_
static NTSTATUS
DispatchCreate(PDEVICE_OBJECT DeviceObject, PIRP Irp)
{
    UNREFERENCED_PARAMETER(DeviceObject);
    return CompleteIrp(Irp, HoldConnect(), 0);
}

_Use_decl_annotations_
static NTSTATUS
DispatchCleanup(PDEVICE_OBJECT DeviceObject, PIRP Irp)
{
    PIRP wait;

    UNREFERENCED_PARAMETER(DeviceObject);

    HoldDisconnect();
    while ((wait = IoCsqRemoveNextIrp(&g_Waits, NULL)) != NULL)
    {
        (VOID)CompleteIrp(wait, STATUS_CANCELLED, 0);
    }
    return CompleteIrp(Irp, STATUS_SUCCESS, 0);
}

_Use_decl_annotations_
static NTSTATUS
DispatchClose(PDEVICE_OBJECT DeviceObject, PIRP Irp)
{
    UNREFERENCED_PARAMETER(DeviceObject);
    return CompleteIrp(Irp, STATUS_SUCCESS, 0);
}

_Use_decl_annotations_
static NTSTATUS
DispatchControl(PDEVICE_OBJECT DeviceObject, PIRP Irp)
{
    PIO_STACK_LOCATION stack = IoGetCurrentIrpStackLocation(Irp);
    ULONG inputLength = stack->Parameters.DeviceIoControl.InputBufferLength;
    ULONG outputLength = stack->Parameters.DeviceIoControl.OutputBufferLength;
    PVOID buffer = Irp->AssociatedIrp.SystemBuffer;

    UNREFERENCED_PARAMETER(DeviceObject);

    switch (stack->Parameters.DeviceIoControl.IoControlCode)
    {
    case IOCTL_CMF_CLAIM:
        if (inputLength < sizeof(CMF_CLAIMS))
        {
            return CompleteIrp(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
        }
        return CompleteIrp(Irp, HoldSetClaims(buffer), 0);

    case IOCTL_CMF_QUERY_ADAPTER:
    {
        NTSTATUS status;

        if ((inputLength < sizeof(CMF_ADAPTER)) || (outputLength < sizeof(CMF_ADAPTER)))
        {
            return CompleteIrp(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
        }
        status = HoldQueryAdapter(buffer);
        return CompleteIrp(Irp, status, NT_SUCCESS(status) ? sizeof(CMF_ADAPTER) : 0);
    }

    case IOCTL_CMF_WAIT:
        if (outputLength < sizeof(CMF_REQUEST))
        {
            return CompleteIrp(Irp, STATUS_BUFFER_TOO_SMALL, 0);
        }
        IoCsqInsertIrp(&g_Waits, Irp, NULL);
        ControlRequestReady();
        return STATUS_PENDING;

    case IOCTL_CMF_INDICATE:
    {
        PCMF_STATUS status = buffer;

        if ((inputLength < (ULONG)FIELD_OFFSET(CMF_STATUS, Data)) || (status->DataLength > CMF_MAX_STATUS) ||
            (inputLength - (ULONG)FIELD_OFFSET(CMF_STATUS, Data) < status->DataLength))
        {
            return CompleteIrp(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
        }
        return CompleteIrp(Irp, HoldIndicate(status), 0);
    }

    default:
        return CompleteIrp(Irp, STATUS_INVALID_DEVICE_REQUEST, 0);
    }
}

NTSTATUS
ControlStart(VOID)
{
    PDRIVER_DISPATCH dispatch[IRP_MJ_MAXIMUM_FUNCTION + 1];
    NDIS_DEVICE_OBJECT_ATTRIBUTES attributes;
    PDEVICE_OBJECT deviceObject;
    UNICODE_STRING deviceName;
    UNICODE_STRING linkName;
    NTSTATUS status;

    DECLARE_CONST_UNICODE_STRING(security, L"D:P(A;;GA;;;SY)");

    InitializeListHead(&g_WaitList);
    KeInitializeSpinLock(&g_WaitLock);
    status = IoCsqInitialize(
        &g_Waits, InsertWait, RemoveWait, PeekWait, AcquireWaits, ReleaseWaits, CompleteCanceledWait);
    if (!NT_SUCCESS(status))
    {
        return status;
    }

    NdisZeroMemory(dispatch, sizeof(dispatch));
    dispatch[IRP_MJ_CREATE] = DispatchCreate;
    dispatch[IRP_MJ_CLEANUP] = DispatchCleanup;
    dispatch[IRP_MJ_CLOSE] = DispatchClose;
    dispatch[IRP_MJ_DEVICE_CONTROL] = DispatchControl;

    RtlInitUnicodeString(&deviceName, DEVICE_NAME);
    RtlInitUnicodeString(&linkName, LINK_NAME);

    NdisZeroMemory(&attributes, sizeof(attributes));
    attributes.Header.Type = NDIS_OBJECT_TYPE_DEVICE_OBJECT_ATTRIBUTES;
    attributes.Header.Revision = NDIS_DEVICE_OBJECT_ATTRIBUTES_REVISION_1;
    attributes.Header.Size = NDIS_SIZEOF_DEVICE_OBJECT_ATTRIBUTES_REVISION_1;
    attributes.DeviceName = &deviceName;
    attributes.SymbolicName = &linkName;
    attributes.MajorFunctions = dispatch;
    attributes.DefaultSDDLString = &security;
    attributes.DeviceClassGuid = &CellManagerFilterDeviceClass;

    return NdisRegisterDeviceEx(g_FilterDriverHandle, &attributes, &deviceObject, &g_DeviceHandle);
}

VOID
ControlStop(VOID)
{
    if (g_DeviceHandle != NULL)
    {
        NdisDeregisterDeviceEx(g_DeviceHandle);
        g_DeviceHandle = NULL;
    }
}
