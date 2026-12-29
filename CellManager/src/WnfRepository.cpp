/*++

Module Name:

    WnfRepository.cpp

Abstract:

    Creates, reads and publishes states of the system (WNF).

--*/

#include "pch.h"

namespace
{
struct WNF_QUERY_CONTEXT
{
    void *buffer;
    ULONG bufferSize;
    ULONG valueSize;
    NTSTATUS status;
};
}

ULONG WnfRepository::s_SerializationGroup = 0xFFFFFFFF;

HRESULT WnfRepository::_ReadValue(
    WNF_STATE_NAME stateName, void *buffer, ULONG bufferSize, ULONG& valueSize, WNF_TYPE_ID *typeId)
{
    WNF_CHANGE_STAMP changeStamp = 0;
    WNF_QUERY_CONTEXT context = {buffer, bufferSize, 0, STATUS_SUCCESS};

    NTSTATUS status = RtlQueryWnfStateData(&changeStamp, stateName, _WnfQueryUserCallback, &context, typeId);
    if (NT_SUCCESS(status))
    {
        status = context.status;
        valueSize = context.valueSize;
    }
    if (!NT_SUCCESS(status))
    {
        EventWriteWnfRepository_QueryWnfStateData_Failed(status, stateName.Data[0], stateName.Data[1]);
    }
    return HResultFromNtStatus(status);
}

HRESULT WnfRepository::_WriteValue(
    WNF_STATE_NAME stateName, const void *buffer, ULONG bufferSize, WNF_TYPE_ID *typeId)
{
    NTSTATUS status = RtlPublishWnfStateData(stateName, typeId, buffer, bufferSize, nullptr);
    if (!NT_SUCCESS(status))
    {
        EventWriteWnfRepository_PublishWnfStateData_Failed(status);
    }
    return HResultFromNtStatus(status);
}

HRESULT WnfRepository::_CreateState(
    WNF_STATE_NAME& stateName,
    WNF_STATE_NAME_LIFETIME lifetime,
    WNF_DATA_SCOPE scope,
    PSECURITY_DESCRIPTOR securityDescriptor,
    ULONG maximumSize,
    BOOLEAN persistData,
    WNF_TYPE_ID *typeId)
{
    NTSTATUS status = NtCreateWnfStateName(
        &stateName, lifetime, scope, persistData, typeId, maximumSize, securityDescriptor);
    if (!NT_SUCCESS(status))
    {
        EventWriteWnfRepository_CreateWnfStateName_Failed(status);
    }
    return HResultFromNtStatus(status);
}

HRESULT WnfRepository::_DeleteState(WNF_STATE_NAME& stateName)
{
    NTSTATUS status = NtDeleteWnfStateName(&stateName);
    if (!NT_SUCCESS(status))
    {
        EventWriteWnfRepository_DeleteWnfStateName_Failed(status);
    }
    return HResultFromNtStatus(status);
}

NTSTATUS NTAPI WnfRepository::_WnfQueryUserCallback(
    WNF_STATE_NAME, ULONG, WNF_TYPE_ID *, void *context, const void *buffer, ULONG bufferSize)
{
    WNF_QUERY_CONTEXT *query = static_cast<WNF_QUERY_CONTEXT *>(context);

    if (query == nullptr)
    {
        return STATUS_INVALID_PARAMETER;
    }
    if (query->bufferSize < bufferSize)
    {
        EventWriteWnfRepository_BufferInsufficient(185, query->bufferSize, bufferSize);
        return STATUS_BUFFER_TOO_SMALL;
    }

    memcpy(query->buffer, buffer, bufferSize);
    query->valueSize = bufferSize;
    query->status = STATUS_SUCCESS;
    return STATUS_SUCCESS;
}

HRESULT QueryWnfSecurityDescriptor(PCWSTR typeName, PSECURITY_DESCRIPTOR *securityDescriptor)
{
    NTSTATUS status = QueryTransientObjectSecurityDescriptor(TransientObjectWnf, typeName, securityDescriptor);

    if (NT_SUCCESS(status))
    {
        return S_OK;
    }
    if (status == (NTSTATUS)0xC0000109)
    {
        return HRESULT_FROM_WIN32(ERROR_MR_MID_NOT_FOUND);
    }

    ULONG error = RtlNtStatusToDosError(status);
    if ((error == ERROR_SUCCESS) || (error == ERROR_MR_MID_NOT_FOUND))
    {
        return HResultFromNtStatus(status);
    }
    return HRESULT_FROM_WIN32(error);
}
