/*++

Module Name:

    Hold.c

Abstract:

    Requests the Cell Manager service answers in place of the driver. The WWAN
    service gets "indication required" at once, as from the driver, and the
    answer later as an indication with the id of its request.

--*/

#include "Filter.h"

//
// The requests the service may answer, with the indication that belongs to
// each. If the service goes away, the size and revision make a failed answer.
//
typedef struct _HOLD_RULE
{
    ULONG Oid;
    NDIS_STATUS StatusCode;
    USHORT Size;
    UCHAR Revision;
} HOLD_RULE;

static const HOLD_RULE Rules[] =
{
    { OID_WWAN_PIN, NDIS_STATUS_WWAN_PIN_INFO, sizeof(NDIS_WWAN_PIN_INFO), NDIS_WWAN_PIN_INFO_REVISION_1 },
    { OID_WWAN_PIN_EX, NDIS_STATUS_WWAN_PIN_INFO, sizeof(NDIS_WWAN_PIN_INFO), NDIS_WWAN_PIN_INFO_REVISION_1 },
    { OID_WWAN_PIN_LIST, NDIS_STATUS_WWAN_PIN_LIST, sizeof(NDIS_WWAN_PIN_LIST), NDIS_WWAN_PIN_LIST_REVISION_1 },
    { OID_WWAN_RADIO_STATE, NDIS_STATUS_WWAN_RADIO_STATE, sizeof(NDIS_WWAN_RADIO_STATE),
        NDIS_WWAN_RADIO_STATE_REVISION_1 },
    { OID_WWAN_VISIBLE_PROVIDERS, NDIS_STATUS_WWAN_VISIBLE_PROVIDERS, sizeof(NDIS_WWAN_VISIBLE_PROVIDERS),
        NDIS_WWAN_VISIBLE_PROVIDERS_REVISION_1 },
    { OID_WWAN_REGISTER_STATE, NDIS_STATUS_WWAN_REGISTER_STATE, sizeof(NDIS_WWAN_REGISTRATION_STATE),
        NDIS_WWAN_REGISTRATION_STATE_REVISION_2 },
    { OID_WWAN_HOME_PROVIDER, NDIS_STATUS_WWAN_HOME_PROVIDER, sizeof(NDIS_WWAN_HOME_PROVIDER),
        NDIS_WWAN_HOME_PROVIDER_REVISION_1 },
    { OID_WWAN_SIGNAL_STATE, NDIS_STATUS_WWAN_SIGNAL_STATE, sizeof(NDIS_WWAN_SIGNAL_STATE),
        NDIS_WWAN_SIGNAL_STATE_REVISION_1 },
    { OID_WWAN_PACKET_SERVICE, NDIS_STATUS_WWAN_PACKET_SERVICE, sizeof(NDIS_WWAN_PACKET_SERVICE_STATE),
        NDIS_WWAN_PACKET_SERVICE_STATE_REVISION_1 },
};

#define LONGEST_FAILURE 256

typedef struct _HELD_REQUEST
{
    LIST_ENTRY Link;
    PFILTER_ADAPTER Adapter;
    const HOLD_RULE *Rule;
    PVOID RequestId;
    NDIS_HANDLE RequestHandle;
    NDIS_PORT_NUMBER PortNumber;
    CMF_REQUEST Request;
} HELD_REQUEST, *PHELD_REQUEST;

//
// All of it under g_Lock. A request is in g_NewRequests until a wait takes it,
// and in g_SentRequests until its answer. Copies of indications, which have no
// id, are only in g_NewRequests.
//
static KSPIN_LOCK g_Lock;
static BOOLEAN g_Connected;
static ULONGLONG g_LastId;
static LIST_ENTRY g_Adapters;
static LIST_ENTRY g_NewRequests;
static LIST_ENTRY g_SentRequests;

static const HOLD_RULE *
FindRule(_In_ ULONG Oid)
{
    for (ULONG i = 0; i < ARRAYSIZE(Rules); i++)
    {
        if (Rules[i].Oid == Oid)
        {
            return &Rules[i];
        }
    }
    return NULL;
}

//
// A request may have a PIN in it.
//
static VOID
FreeRequest(_In_ PHELD_REQUEST Request)
{
    RtlSecureZeroMemory(Request, sizeof(*Request));
    ExFreePoolWithTag(Request, FILTER_TAG);
}

_Requires_lock_held_(g_Lock)
static ULONG
FindClaim(_In_ PFILTER_ADAPTER Adapter, _In_ ULONG Oid)
{
    for (ULONG i = 0; g_Connected && (i < Adapter->ClaimCount); i++)
    {
        if (Adapter->Claims[i].Oid == Oid)
        {
            return Adapter->Claims[i].Flags;
        }
    }
    return 0;
}

_Requires_lock_held_(g_Lock)
static PFILTER_ADAPTER
FindAdapter(_In_ ULONGLONG InterfaceLuid)
{
    for (PLIST_ENTRY link = g_Adapters.Flink; link != &g_Adapters; link = link->Flink)
    {
        PFILTER_ADAPTER adapter = CONTAINING_RECORD(link, FILTER_ADAPTER, Link);

        if (adapter->InterfaceLuid.Value == InterfaceLuid)
        {
            return adapter;
        }
    }
    return NULL;
}

_Requires_lock_held_(g_Lock)
static VOID
ClearClaims(VOID)
{
    for (PLIST_ENTRY link = g_Adapters.Flink; link != &g_Adapters; link = link->Flink)
    {
        CONTAINING_RECORD(link, FILTER_ADAPTER, Link)->ClaimCount = 0;
    }
}

static VOID
Indicate(
    _In_ PFILTER_ADAPTER Adapter,
    _In_opt_ PHELD_REQUEST Request,
    _In_ NDIS_STATUS StatusCode,
    _In_reads_bytes_(Length) PVOID Data,
    _In_ ULONG Length)
{
    NDIS_STATUS_INDICATION indication;

    NdisZeroMemory(&indication, sizeof(indication));
    indication.Header.Type = NDIS_OBJECT_TYPE_STATUS_INDICATION;
    indication.Header.Revision = NDIS_STATUS_INDICATION_REVISION_1;
    indication.Header.Size = NDIS_SIZEOF_STATUS_INDICATION_REVISION_1;
    indication.SourceHandle = Adapter->FilterHandle;
    indication.StatusCode = StatusCode;
    indication.StatusBuffer = Data;
    indication.StatusBufferSize = Length;
    if (Request != NULL)
    {
        indication.PortNumber = Request->PortNumber;
        indication.DestinationHandle = Request->RequestHandle;
        indication.RequestId = Request->RequestId;
    }

    TraceStatus(Adapter, &indication);
    NdisFIndicateStatus(Adapter->FilterHandle, &indication);
}

//
// The start of every answer is a header and the result.
//
static VOID
FailRequest(_In_ PHELD_REQUEST Request)
{
    union
    {
        struct
        {
            NDIS_OBJECT_HEADER Header;
            WWAN_STATUS Status;
        } Start;
        UCHAR Bytes[LONGEST_FAILURE];
    } answer;

    C_ASSERT(sizeof(NDIS_WWAN_REGISTRATION_STATE) <= LONGEST_FAILURE);
    C_ASSERT(sizeof(NDIS_WWAN_PIN_LIST) <= LONGEST_FAILURE);

    NdisZeroMemory(&answer, sizeof(answer));
    answer.Start.Header.Type = NDIS_OBJECT_TYPE_DEFAULT;
    answer.Start.Header.Revision = Request->Rule->Revision;
    answer.Start.Header.Size = Request->Rule->Size;
    answer.Start.Status = WWAN_STATUS_FAILURE;
    Indicate(Request->Adapter, Request, Request->Rule->StatusCode, &answer, Request->Rule->Size);
}

//
// Fails what is left in a list that nobody else has.
//
static VOID
FailRequests(_In_ PLIST_ENTRY List)
{
    while (!IsListEmpty(List))
    {
        PHELD_REQUEST request = CONTAINING_RECORD(RemoveHeadList(List), HELD_REQUEST, Link);
        PFILTER_ADAPTER adapter = request->Adapter;

        if (request->Request.Id != 0)
        {
            FailRequest(request);
        }
        FreeRequest(request);
        ExReleaseRundownProtection(&adapter->Rundown);
    }
}

//
// Takes the requests of an adapter, or all, out of a list. The ones without an
// adapter to indicate on are freed.
//
_Requires_lock_held_(g_Lock)
static VOID
TakeRequests(_In_ PLIST_ENTRY From, _In_opt_ PFILTER_ADAPTER Adapter, _Inout_ PLIST_ENTRY To)
{
    PLIST_ENTRY link = From->Flink;

    while (link != From)
    {
        PHELD_REQUEST request = CONTAINING_RECORD(link, HELD_REQUEST, Link);

        link = link->Flink;
        if ((Adapter != NULL) && (request->Adapter != Adapter))
        {
            continue;
        }

        RemoveEntryList(&request->Link);
        if (ExAcquireRundownProtection(&request->Adapter->Rundown))
        {
            InsertTailList(To, &request->Link);
        }
        else
        {
            FreeRequest(request);
        }
    }
}

VOID
HoldInitialize(VOID)
{
    KeInitializeSpinLock(&g_Lock);
    InitializeListHead(&g_Adapters);
    InitializeListHead(&g_NewRequests);
    InitializeListHead(&g_SentRequests);
}

VOID
HoldAddAdapter(_In_ PFILTER_ADAPTER Adapter)
{
    KIRQL irql;

    ExInitializeRundownProtection(&Adapter->Rundown);
    KeAcquireSpinLock(&g_Lock, &irql);
    InsertTailList(&g_Adapters, &Adapter->Link);
    KeReleaseSpinLock(&g_Lock, irql);
}

//
// The adapter stops: whoever waits for an answer gets one before that.
//
VOID
HoldFailAdapter(_In_ PFILTER_ADAPTER Adapter)
{
    LIST_ENTRY requests;
    KIRQL irql;

    InitializeListHead(&requests);
    KeAcquireSpinLock(&g_Lock, &irql);
    TakeRequests(&g_NewRequests, Adapter, &requests);
    TakeRequests(&g_SentRequests, Adapter, &requests);
    KeReleaseSpinLock(&g_Lock, irql);

    FailRequests(&requests);
}

VOID
HoldRemoveAdapter(_In_ PFILTER_ADAPTER Adapter)
{
    KIRQL irql;

    KeAcquireSpinLock(&g_Lock, &irql);
    RemoveEntryList(&Adapter->Link);
    KeReleaseSpinLock(&g_Lock, irql);

    HoldFailAdapter(Adapter);
    ExWaitForRundownProtectionRelease(&Adapter->Rundown);
}

//
// Returns FALSE when the request is for the driver.
//
BOOLEAN
HoldRequest(_In_ PFILTER_ADAPTER Adapter, _In_ PNDIS_OID_REQUEST OidRequest)
{
    BOOLEAN set = (OidRequest->RequestType == NdisRequestSetInformation);
    PHELD_REQUEST request;
    const HOLD_RULE *rule;
    BOOLEAN held = FALSE;
    PVOID buffer;
    ULONG length;
    ULONG oid;
    KIRQL irql;

    if (!Adapter->PhoneModem || (!set && (OidRequest->RequestType != NdisRequestQueryInformation)))
    {
        return FALSE;
    }

    oid = set ? OidRequest->DATA.SET_INFORMATION.Oid : OidRequest->DATA.QUERY_INFORMATION.Oid;
    buffer = set ? OidRequest->DATA.SET_INFORMATION.InformationBuffer :
        OidRequest->DATA.QUERY_INFORMATION.InformationBuffer;
    length = set ? OidRequest->DATA.SET_INFORMATION.InformationBufferLength :
        OidRequest->DATA.QUERY_INFORMATION.InformationBufferLength;

    rule = FindRule(oid);
    if ((rule == NULL) || (length > CMF_MAX_REQUEST) || ((buffer == NULL) && (length != 0)))
    {
        return FALSE;
    }

    request = ExAllocatePoolWithTag(NonPagedPoolNx, sizeof(*request), FILTER_TAG);
    if (request == NULL)
    {
        return FALSE;
    }

    NdisZeroMemory(request, sizeof(*request));
    request->Adapter = Adapter;
    request->Rule = rule;
    request->RequestId = OidRequest->RequestId;
    request->RequestHandle = OidRequest->RequestHandle;
    request->PortNumber = OidRequest->PortNumber;
    request->Request.InterfaceLuid = Adapter->InterfaceLuid.Value;
    request->Request.Oid = oid;
    request->Request.Set = set;
    request->Request.DataLength = length;
    if (length != 0)
    {
        NdisMoveMemory(request->Request.Data, buffer, length);
    }

    KeAcquireSpinLock(&g_Lock, &irql);
    if ((FindClaim(Adapter, oid) & (set ? CMF_CLAIM_SET : CMF_CLAIM_QUERY)) != 0)
    {
        request->Request.Id = ++g_LastId;
        InsertTailList(&g_NewRequests, &request->Link);
        held = TRUE;
    }
    KeReleaseSpinLock(&g_Lock, irql);

    if (!held)
    {
        FreeRequest(request);
        return FALSE;
    }

    if (set)
    {
        OidRequest->DATA.SET_INFORMATION.BytesRead = length;
    }
    ControlRequestReady();
    return TRUE;
}

//
// The WWAN service does not wait any more. Nothing answers a request that was
// given up; the id does not match one when the service tries.
//
BOOLEAN
HoldCancel(_In_ PFILTER_ADAPTER Adapter, _In_ PVOID RequestId)
{
    PLIST_ENTRY lists[] = { &g_NewRequests, &g_SentRequests };
    PHELD_REQUEST found = NULL;
    KIRQL irql;

    KeAcquireSpinLock(&g_Lock, &irql);
    for (ULONG i = 0; (i < ARRAYSIZE(lists)) && (found == NULL); i++)
    {
        for (PLIST_ENTRY link = lists[i]->Flink; link != lists[i]; link = link->Flink)
        {
            PHELD_REQUEST request = CONTAINING_RECORD(link, HELD_REQUEST, Link);

            if ((request->Adapter == Adapter) && (request->Request.Id != 0) && (request->RequestId == RequestId))
            {
                RemoveEntryList(&request->Link);
                found = request;
                break;
            }
        }
    }
    KeReleaseSpinLock(&g_Lock, irql);

    if (found == NULL)
    {
        return FALSE;
    }
    FreeRequest(found);
    return TRUE;
}

//
// Phone drivers have different versions, and an INF can change it. The version
// decides what the service has to do itself.
//
VOID
HoldSeeResult(_In_ PFILTER_ADAPTER Adapter, _In_ PNDIS_OID_REQUEST OidRequest)
{
    const NDIS_WWAN_DRIVER_CAPS *caps;
    KIRQL irql;

    if ((OidRequest->RequestType != NdisRequestQueryInformation) ||
        (OidRequest->DATA.QUERY_INFORMATION.Oid != OID_WWAN_DRIVER_CAPS) ||
        (OidRequest->DATA.QUERY_INFORMATION.BytesWritten < sizeof(*caps)))
    {
        return;
    }

    caps = OidRequest->DATA.QUERY_INFORMATION.InformationBuffer;
    KeAcquireSpinLock(&g_Lock, &irql);
    Adapter->DriverMajor = caps->DriverCaps.ulMajorVersion;
    Adapter->DriverMinor = caps->DriverCaps.ulMinorVersion;
    KeReleaseSpinLock(&g_Lock, irql);
}

//
// Gives the service a copy of an indication, in place of one of the same kind
// that it has not taken yet.
//
static VOID
CopyIndication(_In_ PFILTER_ADAPTER Adapter, _In_ const HOLD_RULE *Rule, _In_ PNDIS_STATUS_INDICATION Indication)
{
    PHELD_REQUEST replaced = NULL;
    BOOLEAN queued = FALSE;
    PHELD_REQUEST copy;
    KIRQL irql;

    if ((Indication->StatusBuffer == NULL) || (Indication->StatusBufferSize > CMF_MAX_REQUEST))
    {
        return;
    }

    copy = ExAllocatePoolWithTag(NonPagedPoolNx, sizeof(*copy), FILTER_TAG);
    if (copy == NULL)
    {
        return;
    }

    NdisZeroMemory(copy, sizeof(*copy));
    copy->Adapter = Adapter;
    copy->Rule = Rule;
    copy->Request.InterfaceLuid = Adapter->InterfaceLuid.Value;
    copy->Request.Oid = Rule->Oid;
    copy->Request.DataLength = Indication->StatusBufferSize;
    NdisMoveMemory(copy->Request.Data, Indication->StatusBuffer, Indication->StatusBufferSize);

    KeAcquireSpinLock(&g_Lock, &irql);
    if ((FindClaim(Adapter, Rule->Oid) & CMF_CLAIM_COPY) != 0)
    {
        for (PLIST_ENTRY link = g_NewRequests.Flink; link != &g_NewRequests; link = link->Flink)
        {
            PHELD_REQUEST request = CONTAINING_RECORD(link, HELD_REQUEST, Link);

            if ((request->Request.Id == 0) && (request->Adapter == Adapter) && (request->Rule == Rule))
            {
                RemoveEntryList(&request->Link);
                replaced = request;
                break;
            }
        }
        InsertTailList(&g_NewRequests, &copy->Link);
        queued = TRUE;
    }
    KeReleaseSpinLock(&g_Lock, irql);

    if (replaced != NULL)
    {
        FreeRequest(replaced);
    }
    if (queued)
    {
        ControlRequestReady();
    }
    else
    {
        FreeRequest(copy);
    }
}

//
// Looks at an indication of the driver. The list of its device services tells
// whether it is the driver of a phone. Returns TRUE to drop the indication.
//
BOOLEAN
HoldFilterIndication(_In_ PFILTER_ADAPTER Adapter, _In_ PNDIS_STATUS_INDICATION Indication)
{
    const HOLD_RULE *rule = NULL;
    ULONG claim = 0;
    KIRQL irql;

    if (Indication->StatusCode == NDIS_STATUS_WWAN_SUPPORTED_DEVICE_SERVICES)
    {
        const NDIS_WWAN_SUPPORTED_DEVICE_SERVICES *services = Indication->StatusBuffer;
        const WWAN_DEVICE_SERVICE_ENTRY *entries;
        ULONG room;

        if ((services == NULL) || (Indication->StatusBufferSize < sizeof(*services)) ||
            (services->uStatus != WWAN_STATUS_SUCCESS))
        {
            return FALSE;
        }

        entries = (const WWAN_DEVICE_SERVICE_ENTRY *)(services + 1);
        room = (Indication->StatusBufferSize - sizeof(*services)) / sizeof(*entries);
        for (ULONG i = 0; (i < services->DeviceServices.ListHeader.ElementCount) && (i < room); i++)
        {
            if (RtlEqualMemory(&entries[i].DeviceServiceGuid, &PhoneExtensionService, sizeof(GUID)))
            {
                Adapter->PhoneModem = TRUE;
                break;
            }
        }
        return FALSE;
    }

    if (!Adapter->PhoneModem)
    {
        return FALSE;
    }

    KeAcquireSpinLock(&g_Lock, &irql);
    for (ULONG i = 0; (i < ARRAYSIZE(Rules)) && (claim == 0); i++)
    {
        if (Rules[i].StatusCode == Indication->StatusCode)
        {
            rule = &Rules[i];
            claim = FindClaim(Adapter, rule->Oid) & (CMF_CLAIM_INDICATIONS | CMF_CLAIM_COPY);
        }
    }
    KeReleaseSpinLock(&g_Lock, irql);

    if ((claim & CMF_CLAIM_COPY) != 0)
    {
        CopyIndication(Adapter, rule, Indication);
    }
    return ((claim & CMF_CLAIM_INDICATIONS) != 0) && (Indication->RequestId == NULL);
}

//
// The rest is for the service, through Control.c.
//
NTSTATUS
HoldConnect(VOID)
{
    NTSTATUS status = STATUS_SUCCESS;
    KIRQL irql;

    KeAcquireSpinLock(&g_Lock, &irql);
    if (g_Connected)
    {
        status = STATUS_SHARING_VIOLATION;
    }
    else
    {
        g_Connected = TRUE;
        ClearClaims();
    }
    KeReleaseSpinLock(&g_Lock, irql);
    return status;
}

VOID
HoldDisconnect(VOID)
{
    LIST_ENTRY requests;
    KIRQL irql;

    InitializeListHead(&requests);
    KeAcquireSpinLock(&g_Lock, &irql);
    g_Connected = FALSE;
    ClearClaims();
    TakeRequests(&g_NewRequests, NULL, &requests);
    TakeRequests(&g_SentRequests, NULL, &requests);
    KeReleaseSpinLock(&g_Lock, irql);

    FailRequests(&requests);
}

NTSTATUS
HoldSetClaims(_In_ const CMF_CLAIMS *Claims)
{
    PFILTER_ADAPTER adapter;
    const ULONG allFlags = CMF_CLAIM_QUERY | CMF_CLAIM_SET | CMF_CLAIM_INDICATIONS | CMF_CLAIM_COPY;
    KIRQL irql;

    if (Claims->Version != CMF_VERSION)
    {
        return STATUS_REVISION_MISMATCH;
    }
    if (Claims->Count > CMF_MAX_CLAIMS)
    {
        return STATUS_INVALID_PARAMETER;
    }
    for (ULONG i = 0; i < Claims->Count; i++)
    {
        if ((FindRule(Claims->Claims[i].Oid) == NULL) || ((Claims->Claims[i].Flags & ~allFlags) != 0))
        {
            return STATUS_INVALID_PARAMETER;
        }
    }

    KeAcquireSpinLock(&g_Lock, &irql);
    adapter = FindAdapter(Claims->InterfaceLuid);
    if (adapter != NULL)
    {
        NdisMoveMemory(adapter->Claims, Claims->Claims, Claims->Count * sizeof(CMF_CLAIM));
        adapter->ClaimCount = Claims->Count;
    }
    KeReleaseSpinLock(&g_Lock, irql);
    return (adapter != NULL) ? STATUS_SUCCESS : STATUS_NOT_FOUND;
}

NTSTATUS
HoldQueryAdapter(_Inout_ PCMF_ADAPTER Query)
{
    PFILTER_ADAPTER adapter;
    KIRQL irql;

    KeAcquireSpinLock(&g_Lock, &irql);
    adapter = FindAdapter(Query->InterfaceLuid);
    if (adapter != NULL)
    {
        Query->PhoneModem = adapter->PhoneModem;
        Query->DriverMajor = adapter->DriverMajor;
        Query->DriverMinor = adapter->DriverMinor;
        Query->ClaimCount = adapter->ClaimCount;
    }
    KeReleaseSpinLock(&g_Lock, irql);
    return (adapter != NULL) ? STATUS_SUCCESS : STATUS_NOT_FOUND;
}

//
// Copies the next request into the buffer of a wait.
//
BOOLEAN
HoldNextRequest(_Out_ PCMF_REQUEST Buffer)
{
    PHELD_REQUEST copy = NULL;
    BOOLEAN found = FALSE;
    KIRQL irql;

    KeAcquireSpinLock(&g_Lock, &irql);
    if (!IsListEmpty(&g_NewRequests))
    {
        PHELD_REQUEST request = CONTAINING_RECORD(RemoveHeadList(&g_NewRequests), HELD_REQUEST, Link);

        *Buffer = request->Request;
        if (request->Request.Id != 0)
        {
            InsertTailList(&g_SentRequests, &request->Link);
        }
        else
        {
            copy = request;
        }
        found = TRUE;
    }
    KeReleaseSpinLock(&g_Lock, irql);

    if (copy != NULL)
    {
        FreeRequest(copy);
    }
    return found;
}

BOOLEAN
HoldHasRequest(VOID)
{
    BOOLEAN has;
    KIRQL irql;

    KeAcquireSpinLock(&g_Lock, &irql);
    has = !IsListEmpty(&g_NewRequests);
    KeReleaseSpinLock(&g_Lock, irql);
    return has;
}

NTSTATUS
HoldIndicate(_In_ PCMF_STATUS Status)
{
    PFILTER_ADAPTER adapter = NULL;
    PHELD_REQUEST request = NULL;
    BOOLEAN known = FALSE;
    KIRQL irql;

    for (ULONG i = 0; i < ARRAYSIZE(Rules); i++)
    {
        if ((ULONG)Rules[i].StatusCode == Status->StatusCode)
        {
            known = TRUE;
            break;
        }
    }
    if (!known || (Status->DataLength < sizeof(NDIS_OBJECT_HEADER) + sizeof(WWAN_STATUS)))
    {
        return STATUS_INVALID_PARAMETER;
    }

    KeAcquireSpinLock(&g_Lock, &irql);
    if (Status->Id != 0)
    {
        for (PLIST_ENTRY link = g_SentRequests.Flink; link != &g_SentRequests; link = link->Flink)
        {
            PHELD_REQUEST candidate = CONTAINING_RECORD(link, HELD_REQUEST, Link);

            if ((candidate->Request.Id == Status->Id) &&
                ((ULONG)candidate->Rule->StatusCode == Status->StatusCode))
            {
                RemoveEntryList(&candidate->Link);
                request = candidate;
                adapter = candidate->Adapter;
                break;
            }
        }
    }
    else
    {
        adapter = FindAdapter(Status->InterfaceLuid);
        if ((adapter != NULL) && !adapter->PhoneModem)
        {
            adapter = NULL;
        }
    }
    if ((adapter != NULL) && !ExAcquireRundownProtection(&adapter->Rundown))
    {
        adapter = NULL;
    }
    KeReleaseSpinLock(&g_Lock, irql);

    if (adapter != NULL)
    {
        Indicate(adapter, request, (NDIS_STATUS)Status->StatusCode, Status->Data, Status->DataLength);
        ExReleaseRundownProtection(&adapter->Rundown);
    }
    if (request != NULL)
    {
        FreeRequest(request);
    }
    return (adapter != NULL) ? STATUS_SUCCESS : STATUS_NOT_FOUND;
}
