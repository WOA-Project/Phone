/*++

Module Name:

    CellManagerFilterIo.h

Abstract:

    What the Cell Manager service and the filter say to each other.

    The service opens the device, tells which requests it answers itself, and
    keeps a few waits with the filter. Each wait ends with one request of the
    WWAN service, or with a copy of an indication of the driver. The answer to a
    request is the indication the driver would have made. When the service closes
    the device, all requests go to the driver again.

--*/

#pragma once

#define CMF_DEVICE_PATH L"\\\\.\\CellManagerFilter"
#define CMF_VERSION 2

//
// Longer requests and answers are not for the service. A list of operators is
// the longest answer.
//
#define CMF_MAX_REQUEST 1024
#define CMF_MAX_STATUS 0x10000
#define CMF_MAX_CLAIMS 32

//
// CMF_CLAIMS in. Replaces what was there for this adapter. Each adapter has its
// own, so that a modem the service does not look after stays with its driver.
//
#define IOCTL_CMF_CLAIM CTL_CODE(FILE_DEVICE_NETWORK, 0x800, METHOD_BUFFERED, FILE_READ_ACCESS | FILE_WRITE_ACCESS)

//
// CMF_REQUEST out. Waits.
//
#define IOCTL_CMF_WAIT CTL_CODE(FILE_DEVICE_NETWORK, 0x801, METHOD_BUFFERED, FILE_READ_ACCESS | FILE_WRITE_ACCESS)

//
// CMF_STATUS in. With an id it is the answer to that request, with zero an
// indication nobody asked for.
//
#define IOCTL_CMF_INDICATE CTL_CODE(FILE_DEVICE_NETWORK, 0x802, METHOD_BUFFERED, FILE_READ_ACCESS | FILE_WRITE_ACCESS)

//
// CMF_ADAPTER in and out: the service sets InterfaceLuid, the filter the rest.
//
#define IOCTL_CMF_QUERY_ADAPTER \
    CTL_CODE(FILE_DEVICE_NETWORK, 0x803, METHOD_BUFFERED, FILE_READ_ACCESS | FILE_WRITE_ACCESS)

#define CMF_CLAIM_QUERY 0x1
#define CMF_CLAIM_SET 0x2
#define CMF_CLAIM_INDICATIONS 0x4       // those of the driver that nobody asked for are dropped
#define CMF_CLAIM_COPY 0x8              // the service gets a copy of those of the driver

typedef struct _CMF_CLAIM
{
    ULONG Oid;
    ULONG Flags;
} CMF_CLAIM, *PCMF_CLAIM;

typedef struct _CMF_CLAIMS
{
    ULONG Version;
    ULONG Count;
    ULONGLONG InterfaceLuid;            // NET_LUID
    CMF_CLAIM Claims[CMF_MAX_CLAIMS];
} CMF_CLAIMS, *PCMF_CLAIMS;

typedef struct _CMF_ADAPTER
{
    ULONGLONG InterfaceLuid;            // NET_LUID
    ULONG PhoneModem;                   // the driver has the extension for Windows Phone
    ULONG DriverMajor;                  // version of the MBB interface, zero if Windows has not asked yet
    ULONG DriverMinor;
    ULONG ClaimCount;                   // zero again after the adapter was restarted
} CMF_ADAPTER, *PCMF_ADAPTER;

//
// An id of zero is a copy of an indication. It has the OID that belongs to it,
// and only the last one of each kind is kept.
//
typedef struct _CMF_REQUEST
{
    ULONGLONG Id;
    ULONGLONG InterfaceLuid;            // NET_LUID
    ULONG Oid;
    ULONG Set;
    ULONG DataLength;
    ULONG Reserved;
    UCHAR Data[CMF_MAX_REQUEST];        // with the NDIS_OBJECT_HEADER
} CMF_REQUEST, *PCMF_REQUEST;

typedef struct _CMF_STATUS
{
    ULONGLONG Id;
    ULONGLONG InterfaceLuid;            // only without an id
    ULONG StatusCode;                   // NDIS_STATUS_WWAN_...
    ULONG DataLength;
    UCHAR Data[ANYSIZE_ARRAY];
} CMF_STATUS, *PCMF_STATUS;

C_ASSERT(FIELD_OFFSET(CMF_REQUEST, Data) == 0x20);
C_ASSERT(FIELD_OFFSET(CMF_STATUS, Data) == 0x18);
