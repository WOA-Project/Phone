/*++

Module Name:

    Trace.c

Abstract:

    The trace of the filter, TraceLogging provider "CellManager.Filter".

    It has names, lengths, results and the beginning of a few structures. What
    could tell who the user is, or a PIN or password, never gets into it.

--*/

#include "Filter.h"

TRACELOGGING_DEFINE_PROVIDER(
    g_TraceProvider,
    "CellManager.Filter",
    (0x112e5eff, 0xaedd, 0x48f3, 0xa6, 0xbc, 0x8d, 0xfc, 0x65, 0xf7, 0x07, 0x7c));

typedef struct _TRACE_NAME
{
    ULONG Value;
    PCSTR Name;
} TRACE_NAME;

//
// With numbers, because the kit only declares the newer ones for a driver that
// needs a newer NDIS.
//
static const TRACE_NAME RequestNames[] = {
    {0x0E010100, "OID_WWAN_DRIVER_CAPS"},
    {0x0E010101, "OID_WWAN_DEVICE_CAPS"},
    {0x0E010102, "OID_WWAN_READY_INFO"},
    {0x0E010103, "OID_WWAN_RADIO_STATE"},
    {0x0E010104, "OID_WWAN_PIN"},
    {0x0E010105, "OID_WWAN_PIN_LIST"},
    {0x0E010106, "OID_WWAN_HOME_PROVIDER"},
    {0x0E010107, "OID_WWAN_PREFERRED_PROVIDERS"},
    {0x0E010108, "OID_WWAN_VISIBLE_PROVIDERS"},
    {0x0E010109, "OID_WWAN_REGISTER_STATE"},
    {0x0E01010A, "OID_WWAN_PACKET_SERVICE"},
    {0x0E01010B, "OID_WWAN_SIGNAL_STATE"},
    {0x0E01010C, "OID_WWAN_CONNECT"},
    {0x0E01010D, "OID_WWAN_PROVISIONED_CONTEXTS"},
    {0x0E01010E, "OID_WWAN_SERVICE_ACTIVATION"},
    {0x0E01010F, "OID_WWAN_SMS_CONFIGURATION"},
    {0x0E010110, "OID_WWAN_SMS_READ"},
    {0x0E010111, "OID_WWAN_SMS_SEND"},
    {0x0E010112, "OID_WWAN_SMS_DELETE"},
    {0x0E010113, "OID_WWAN_SMS_STATUS"},
    {0x0E010114, "OID_WWAN_VENDOR_SPECIFIC"},
    {0x0E010115, "OID_WWAN_AUTH_CHALLENGE"},
    {0x0E010116, "OID_WWAN_ENUMERATE_DEVICE_SERVICES"},
    {0x0E010117, "OID_WWAN_SUBSCRIBE_DEVICE_SERVICE_EVENTS"},
    {0x0E010118, "OID_WWAN_DEVICE_SERVICE_COMMAND"},
    {0x0E010119, "OID_WWAN_USSD"},
    {0x0E010121, "OID_WWAN_PIN_EX"},
    {0x0E010122, "OID_WWAN_ENUMERATE_DEVICE_SERVICE_COMMANDS"},
    {0x0E010123, "OID_WWAN_DEVICE_SERVICE_SESSION"},
    {0x0E010124, "OID_WWAN_DEVICE_SERVICE_SESSION_WRITE"},
    {0x0E010125, "OID_WWAN_PREFERRED_MULTICARRIER_PROVIDERS"},
    {0x0E010126, "OID_WWAN_CREATE_MAC"},
    {0x0E010127, "OID_WWAN_DELETE_MAC"},
    {0x0E010128, "OID_WWAN_UICC_FILE_STATUS"},
    {0x0E010129, "OID_WWAN_UICC_ACCESS_BINARY"},
    {0x0E01012A, "OID_WWAN_UICC_ACCESS_RECORD"},
    {0x0E01012B, "OID_WWAN_PIN_EX2"},
    {0x0E01012C, "OID_WWAN_MBIM_VERSION"},
    {0x0E01012D, "OID_WWAN_SYS_CAPS"},
    {0x0E01012E, "OID_WWAN_DEVICE_CAPS_EX"},
    {0x0E01012F, "OID_WWAN_SYS_SLOTMAPPINGS"},
    {0x0E010130, "OID_WWAN_SLOT_INFO_STATUS"},
    {0x0E010131, "OID_WWAN_DEVICE_BINDINGS"},
    {0x0E010132, "OID_WWAN_REGISTER_STATE_EX"},
    {0x0E010133, "OID_WWAN_IMS_VOICE_STATE"},
    {0x0E010134, "OID_WWAN_SIGNAL_STATE_EX"},
    {0x0E010135, "OID_WWAN_LOCATION_STATE"},
    {0x0E010136, "OID_WWAN_NITZ"},
    {0x0E010137, "OID_WWAN_NETWORK_IDLE_HINT"},
    {0x0E010138, "OID_WWAN_PRESHUTDOWN"},
    {0x0E010139, "OID_WWAN_UICC_ATR"},
    {0x0E01013A, "OID_WWAN_UICC_OPEN_CHANNEL"},
    {0x0E01013B, "OID_WWAN_UICC_CLOSE_CHANNEL"},
    {0x0E01013C, "OID_WWAN_UICC_APDU"},
    {0x0E01013D, "OID_WWAN_UICC_TERMINAL_CAPABILITY"},
    {0x0E01013E, "OID_WWAN_PS_MEDIA_CONFIG"},
    {0x0E01013F, "OID_WWAN_SAR_CONFIG"},
    {0x0E010140, "OID_WWAN_SAR_TRANSMISSION_STATUS"},
    {0x0E010141, "OID_WWAN_NETWORK_BLACKLIST"},
    {0x0E010142, "OID_WWAN_LTE_ATTACH_CONFIG"},
    {0x0E010143, "OID_WWAN_LTE_ATTACH_STATUS"},
    {0x0E010144, "OID_WWAN_MODEM_CONFIG_INFO"},
    {0x0E010145, "OID_WWAN_PCO"},
    {0x0E010146, "OID_WWAN_UICC_RESET"},
    {0x0E010147, "OID_WWAN_DEVICE_RESET"},
    {0x0E010148, "OID_WWAN_BASE_STATIONS_INFO"},
};

static const TRACE_NAME StatusNames[] = {
    {0x40041000, "NDIS_STATUS_WWAN_DEVICE_CAPS"},
    {0x40041001, "NDIS_STATUS_WWAN_READY_INFO"},
    {0x40041002, "NDIS_STATUS_WWAN_RADIO_STATE"},
    {0x40041003, "NDIS_STATUS_WWAN_PIN_INFO"},
    {0x40041004, "NDIS_STATUS_WWAN_PIN_LIST"},
    {0x40041005, "NDIS_STATUS_WWAN_HOME_PROVIDER"},
    {0x40041006, "NDIS_STATUS_WWAN_PREFERRED_PROVIDERS"},
    {0x40041007, "NDIS_STATUS_WWAN_VISIBLE_PROVIDERS"},
    {0x40041008, "NDIS_STATUS_WWAN_REGISTER_STATE"},
    {0x40041009, "NDIS_STATUS_WWAN_PACKET_SERVICE"},
    {0x4004100A, "NDIS_STATUS_WWAN_SIGNAL_STATE"},
    {0x4004100B, "NDIS_STATUS_WWAN_CONTEXT_STATE"},
    {0x4004100C, "NDIS_STATUS_WWAN_PROVISIONED_CONTEXTS"},
    {0x4004100D, "NDIS_STATUS_WWAN_SERVICE_ACTIVATION"},
    {0x4004100E, "NDIS_STATUS_WWAN_SMS_CONFIGURATION"},
    {0x4004100F, "NDIS_STATUS_WWAN_SMS_RECEIVE"},
    {0x40041010, "NDIS_STATUS_WWAN_SMS_SEND"},
    {0x40041011, "NDIS_STATUS_WWAN_SMS_DELETE"},
    {0x40041012, "NDIS_STATUS_WWAN_SMS_STATUS"},
    {0x40041013, "NDIS_STATUS_WWAN_DNS_ADDRESS"},
    {0x40041014, "NDIS_STATUS_WWAN_SET_HOME_PROVIDER_COMPLETE"},
    {0x40041015, "NDIS_STATUS_WWAN_AUTH_RESPONSE"},
    {0x40041016, "NDIS_STATUS_WWAN_SUPPORTED_DEVICE_SERVICES"},
    {0x40041017, "NDIS_STATUS_WWAN_DEVICE_SERVICE_SUBSCRIPTION"},
    {0x40041018, "NDIS_STATUS_WWAN_DEVICE_SERVICE_RESPONSE"},
    {0x40041019, "NDIS_STATUS_WWAN_DEVICE_SERVICE_EVENT"},
    {0x40041020, "NDIS_STATUS_WWAN_USSD"},
    {0x40041021, "NDIS_STATUS_WWAN_DEVICE_SERVICE_SUPPORTED_COMMANDS"},
    {0x40041022, "NDIS_STATUS_WWAN_DEVICE_SERVICE_SESSION"},
    {0x40041023, "NDIS_STATUS_WWAN_DEVICE_SERVICE_SESSION_WRITE_COMPLETE"},
    {0x40041024, "NDIS_STATUS_WWAN_DEVICE_SERVICE_SESSION_READ"},
    {0x40041025, "NDIS_STATUS_WWAN_PREFERRED_MULTICARRIER_PROVIDERS"},
    {0x40041028, "NDIS_STATUS_WWAN_IP_ADDRESS_STATE"},
    {0x4004102A, "NDIS_STATUS_WWAN_UICC_FILE_STATUS"},
    {0x4004102B, "NDIS_STATUS_WWAN_UICC_RESPONSE"},
    {0x4004102C, "NDIS_STATUS_WWAN_SYS_CAPS_INFO"},
    {0x4004102D, "NDIS_STATUS_WWAN_DEVICE_SLOT_MAPPING_INFO"},
    {0x4004102E, "NDIS_STATUS_WWAN_SLOT_INFO"},
    {0x4004102F, "NDIS_STATUS_WWAN_DEVICE_BINDINGS_INFO"},
    {0x40041030, "NDIS_STATUS_WWAN_IMS_VOICE_STATE"},
    {0x40041031, "NDIS_STATUS_WWAN_LOCATION_STATE_INFO"},
    {0x40041032, "NDIS_STATUS_WWAN_NITZ_INFO"},
    {0x40041033, "NDIS_STATUS_WWAN_PRESHUTDOWN_STATE"},
    {0x40041034, "NDIS_STATUS_WWAN_ATR_INFO"},
    {0x40041035, "NDIS_STATUS_WWAN_UICC_OPEN_CHANNEL_INFO"},
    {0x40041036, "NDIS_STATUS_WWAN_UICC_CLOSE_CHANNEL_INFO"},
    {0x40041037, "NDIS_STATUS_WWAN_UICC_APDU_INFO"},
    {0x40041038, "NDIS_STATUS_WWAN_UICC_TERMINAL_CAPABILITY_INFO"},
    {0x40041039, "NDIS_STATUS_WWAN_PS_MEDIA_CONFIG_STATE"},
    {0x4004103A, "NDIS_STATUS_WWAN_SAR_CONFIG"},
    {0x4004103B, "NDIS_STATUS_WWAN_SAR_TRANSMISSION_STATUS"},
    {0x4004103C, "NDIS_STATUS_WWAN_NETWORK_BLACKLIST"},
    {0x4004103D, "NDIS_STATUS_WWAN_LTE_ATTACH_CONFIG"},
    {0x4004103E, "NDIS_STATUS_WWAN_LTE_ATTACH_STATUS"},
    {0x4004103F, "NDIS_STATUS_WWAN_DEVICE_CAPS_EX"},
    {0x40041040, "NDIS_STATUS_WWAN_MODEM_CONFIG_INFO"},
    {0x40041041, "NDIS_STATUS_WWAN_PCO_STATUS"},
    {0x40041042, "NDIS_STATUS_WWAN_UICC_RESET_INFO"},
    {0x40041043, "NDIS_STATUS_WWAN_DEVICE_RESET_STATUS"},
    {0x40041044, "NDIS_STATUS_WWAN_BASE_STATIONS_INFO"},
    {0x40043000, "NDIS_STATUS_WWAN_VENDOR_SPECIFIC"},
};

//
// How much of a structure goes into the trace. Everything starts with the
// header of NDIS. What is not listed has nothing after it that is of use here.
//
typedef struct _TRACE_LENGTH
{
    ULONG Value;
    ULONG Length;
} TRACE_LENGTH;

static const TRACE_LENGTH SetLengths[] = {
    {OID_WWAN_RADIO_STATE, sizeof(NDIS_OBJECT_HEADER) + sizeof(ULONG)},
    {OID_WWAN_DEVICE_SERVICE_COMMAND, FIELD_OFFSET(NDIS_WWAN_DEVICE_SERVICE_COMMAND, Command.uDataSize) + sizeof(ULONG)},
};

static const TRACE_LENGTH StatusLengths[] = {
    {NDIS_STATUS_WWAN_READY_INFO, FIELD_OFFSET(NDIS_WWAN_READY_INFO, ReadyInfo.SubscriberId)},
    {NDIS_STATUS_WWAN_RADIO_STATE, sizeof(NDIS_WWAN_RADIO_STATE)},
    {NDIS_STATUS_WWAN_REGISTER_STATE, FIELD_OFFSET(NDIS_WWAN_REGISTRATION_STATE, RegistrationState.RegisterMode)},
    {NDIS_STATUS_WWAN_PACKET_SERVICE, sizeof(NDIS_WWAN_PACKET_SERVICE_STATE)},
    {NDIS_STATUS_WWAN_PIN_INFO, sizeof(NDIS_WWAN_PIN_INFO)},
    {NDIS_STATUS_WWAN_DEVICE_SERVICE_RESPONSE,
     FIELD_OFFSET(NDIS_WWAN_DEVICE_SERVICE_RESPONSE, Response.uDataSize) + sizeof(ULONG)},
    {NDIS_STATUS_WWAN_DEVICE_SERVICE_EVENT,
     FIELD_OFFSET(NDIS_WWAN_DEVICE_SERVICE_EVENT, Event.uDataSize) + sizeof(ULONG)},
};

static PCSTR
FindName(_In_reads_(Count) const TRACE_NAME *Names, _In_ ULONG Count, _In_ ULONG Value)
{
    ULONG i;

    for (i = 0; i < Count; i++)
    {
        if (Names[i].Value == Value)
        {
            return Names[i].Name;
        }
    }
    return "";
}

static UINT16
FindLength(
    _In_reads_(Count) const TRACE_LENGTH *Lengths,
    _In_ ULONG Count,
    _In_ ULONG Value,
    _In_opt_ const VOID *Buffer,
    _In_ ULONG BufferLength)
{
    ULONG i;

    if (Buffer == NULL)
    {
        return 0;
    }
    for (i = 0; i < Count; i++)
    {
        if (Lengths[i].Value == Value)
        {
            return (UINT16)min(Lengths[i].Length, BufferLength);
        }
    }
    return (UINT16)min((ULONG)sizeof(NDIS_OBJECT_HEADER), BufferLength);
}

NTSTATUS
TraceStart(VOID)
{
    return TraceLoggingRegister(g_TraceProvider);
}

VOID
TraceStop(VOID)
{
    TraceLoggingUnregister(g_TraceProvider);
}

VOID
TraceAttached(_In_ PFILTER_ADAPTER Adapter)
{
    TraceLoggingWrite(g_TraceProvider, "Attached", TraceLoggingUInt32(Adapter->InterfaceIndex, "Interface"));
}

VOID
TraceDetached(_In_ PFILTER_ADAPTER Adapter)
{
    TraceLoggingWrite(g_TraceProvider, "Detached", TraceLoggingUInt32(Adapter->InterfaceIndex, "Interface"));
}

VOID
TraceRequest(_In_ PFILTER_ADAPTER Adapter, _In_ PNDIS_OID_REQUEST Request)
{
    BOOLEAN set = (Request->RequestType == NdisRequestSetInformation);
    ULONG oid = Request->DATA.QUERY_INFORMATION.Oid;
    const VOID *buffer = Request->DATA.QUERY_INFORMATION.InformationBuffer;
    ULONG length = Request->DATA.QUERY_INFORMATION.InformationBufferLength;
    UINT16 traceLength;

    if (!TraceLoggingProviderEnabled(g_TraceProvider, 0, 0))
    {
        return;
    }

    //
    // The buffer of a query has nothing in it yet, except for this one.
    //
    traceLength = (set || (oid == OID_WWAN_DEVICE_SERVICE_COMMAND)) ?
        FindLength(SetLengths, ARRAYSIZE(SetLengths), oid, buffer, length) : (UINT16)0;

    TraceLoggingWrite(
        g_TraceProvider,
        "Request",
        TraceLoggingUInt32(Adapter->InterfaceIndex, "Interface"),
        TraceLoggingString(FindName(RequestNames, ARRAYSIZE(RequestNames), oid), "Name"),
        TraceLoggingHexUInt32(oid, "Oid"),
        TraceLoggingUInt32((ULONG)Request->RequestType, "Type"),
        TraceLoggingPointer(Request->RequestId, "Id"),
        TraceLoggingUInt32(length, "Length"),
        TraceLoggingBinary(buffer, traceLength, "Start"));
}

VOID
TraceRequestComplete(_In_ PFILTER_ADAPTER Adapter, _In_ PNDIS_OID_REQUEST Request, _In_ NDIS_STATUS Status)
{
    ULONG oid = Request->DATA.QUERY_INFORMATION.Oid;

    TraceLoggingWrite(
        g_TraceProvider,
        "RequestComplete",
        TraceLoggingUInt32(Adapter->InterfaceIndex, "Interface"),
        TraceLoggingString(FindName(RequestNames, ARRAYSIZE(RequestNames), oid), "Name"),
        TraceLoggingHexUInt32(oid, "Oid"),
        TraceLoggingPointer(Request->RequestId, "Id"),
        TraceLoggingHexUInt32((ULONG)Status, "Status"));
}

VOID
TraceStatus(_In_ PFILTER_ADAPTER Adapter, _In_ PNDIS_STATUS_INDICATION Indication)
{
    ULONG code = (ULONG)Indication->StatusCode;
    UINT16 traceLength;

    if (!TraceLoggingProviderEnabled(g_TraceProvider, 0, 0))
    {
        return;
    }

    traceLength = FindLength(
        StatusLengths, ARRAYSIZE(StatusLengths), code, Indication->StatusBuffer, Indication->StatusBufferSize);

    TraceLoggingWrite(
        g_TraceProvider,
        "Indication",
        TraceLoggingUInt32(Adapter->InterfaceIndex, "Interface"),
        TraceLoggingString(FindName(StatusNames, ARRAYSIZE(StatusNames), code), "Name"),
        TraceLoggingHexUInt32(code, "Code"),
        TraceLoggingPointer(Indication->RequestId, "Id"),
        TraceLoggingUInt32(Indication->StatusBufferSize, "Length"),
        TraceLoggingBinary(Indication->StatusBuffer, traceLength, "Start"));
}
