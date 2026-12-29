/*++

Module Name:

    WwanExecutorRilUicc.cpp

Abstract:

    The files of the card that tell operators with the same network code apart:
    the group identifier (GID1) and the network name (PNN). They are read once per
    card and go to the clients together with the IMSI and the languages.

--*/

#include "pch.h"
#include "WwanExecutorRil.h"

namespace
{
const WORD FileMf = 0x3F00;
const WORD FileCurrentApplication = 0x7FFF;
const WORD FileDfGsm = 0x7F20;
const WORD FileGid1 = 0x6F3E;
const WORD FilePnn = 0x6FC5;

//
// Of a card with one application.
//
const ULONG CardInfoSize = sizeof(RILUICCCARDINFO);
static_assert(sizeof(RILUICCCARDINFO) == 0x160, "RILUICCCARDINFO");

ULONG Align4(ULONG size)
{
    return (size + 3) & ~3u;
}
}

void CWwanExecutorRil::resetUiccEFInfo(bool isInitial)
{
    for (ULONG i = 0; i < ARRAYSIZE(m_lineInfo); i++)
    {
        ExecRilUiccLineInfo& line = m_lineInfo[i];
        if (!isInitial && (line.Gid1.RequestId != 0))
        {
            WwanLog::Warning(
                "CWwanExecutorRil::resetUiccEFInfo", &m_interfaceId, L"Line %d query of GID1 is pending (0x%x)", i,
                line.Gid1.RequestId);
        }
        line.Gid1 = UICC_FILE();

        if (!isInitial && (line.Pnn.RequestId != 0))
        {
            WwanLog::Warning(
                "CWwanExecutorRil::resetUiccEFInfo", &m_interfaceId, L"Line %d query of PNN is pending (0x%x)", i,
                line.Pnn.RequestId);
        }
        line.Pnn = UICC_FILE();
    }
    m_efStatus = WWAN_STATUS_NOT_AVAILABLE;
    m_isEfInfoPartial = false;
}

//
// The answers come one by one to handleUiccReadRsp.
//
void CWwanExecutorRil::queryUiccEFInfo()
{
    bool isAnyPending = false;

    GUID voiceCanId;
    getCellularVoiceCanGuid(voiceCanId);

    for (ULONG i = 0; i < m_imsi.cImsi; i++)
    {
        ExecRilUiccLineInfo& line = m_lineInfo[i];

        AsyncCellularCommand::UICCFILE_OF_LINE_INPUT input = {};
        input.file.appType = 0;
        input.file.iccIdLength = sizeof(input.file.iccId);
        memcpy(input.file.iccId, m_canConfiguration.UiccId, sizeof(input.file.iccId));
        memcpy(input.lineId, m_canConfiguration.LineIds[i], sizeof(input.lineId));

        //
        // An old SIM has its files in the GSM directory.
        //
        if (m_cardInfo.AppInfo[0].dwUiccAppType == RIL_UICCAPPTYPE_USIM)
        {
            input.file.filePath[0] = FileCurrentApplication;
            input.file.filePathLength = 2;
        }
        else
        {
            input.file.filePath[0] = FileMf;
            input.file.filePath[1] = FileDfGsm;
            input.file.filePathLength = 3;
        }
        WORD& file = input.file.filePath[input.file.filePathLength - 1];

        file = FileGid1;
        input.file.sizeOrRecord = 0;
        ULONG error = AsyncCellularCommandHelper(
            sizeof(input), reinterpret_cast<const BYTE *>(&input), &line.Gid1.RequestId, &line.Gid1.Status,
            AsyncCellularCommand::ReadUiccFileOfLine, voiceCanId);
        if (error != ERROR_SUCCESS)
        {
            WwanLog::Info(
                "CWwanExecutorRil::queryUiccEFInfo", &m_interfaceId,
                L"Line %d GID1 query failed to start (error 0x%x)", i, error);
            line.Gid1.RequestId = 0;
            line.Gid1.Status = WWAN_STATUS_NOT_AVAILABLE;
        }
        else
        {
            WwanLog::Info(
                "CWwanExecutorRil::queryUiccEFInfo", &m_interfaceId, L"Line %d GID1 query pending (0x%x)", i,
                line.Gid1.RequestId);
            isAnyPending = true;
        }

        file = FilePnn;
        input.file.sizeOrRecord = 1;
        error = AsyncCellularCommandHelper(
            sizeof(input), reinterpret_cast<const BYTE *>(&input), &line.Pnn.RequestId, &line.Pnn.Status,
            AsyncCellularCommand::ReadUiccFileOfLine, voiceCanId);
        if (error != ERROR_SUCCESS)
        {
            WwanLog::Info(
                "CWwanExecutorRil::queryUiccEFInfo", &m_interfaceId,
                L"Line %d PNN query failed to start (error 0x%x)", i, error);
            line.Pnn.RequestId = 0;
            line.Pnn.Status = WWAN_STATUS_NOT_AVAILABLE;
        }
        else
        {
            WwanLog::Info(
                "CWwanExecutorRil::queryUiccEFInfo", &m_interfaceId, L"Line %d PNN query pending (0x%x)", i,
                line.Pnn.RequestId);
            isAnyPending = true;
        }
    }

    m_efStatus = isAnyPending ? WWAN_STATUS_PENDING : WWAN_STATUS_FAILURE;
}

void CWwanExecutorRil::handleUiccReadRsp(const WWAN_INTF_OP_INFO *result)
{
    UICC_FILE *file = nullptr;
    PCWSTR fileName = nullptr;
    ULONG lineIndex = 0;

    for (ULONG i = 0; (i < m_imsi.cImsi) && (file == nullptr); i++)
    {
        lineIndex = i;
        if (m_lineInfo[i].Gid1.RequestId == result->RequestId)
        {
            file = &m_lineInfo[i].Gid1;
            fileName = L"GID1";
        }
        else if (m_lineInfo[i].Pnn.RequestId == result->RequestId)
        {
            file = &m_lineInfo[i].Pnn;
            fileName = L"PNN";
        }
    }
    if (file == nullptr)
    {
        //
        // A client asked for this one.
        //
        WwanLog::Info(
            "CWwanExecutorRil::handleUiccReadRsp", &m_interfaceId, L"no pending request for reqID 0x%x",
            result->RequestId);
        return;
    }

    file->RequestId = 0;
    if (result->Status != ERROR_SUCCESS)
    {
        file->Status = WWAN_STATUS_FAILURE;
        file->Size = 0;
        WwanLog::Info(
            "CWwanExecutorRil::handleUiccReadRsp", &m_interfaceId,
            L"Line %d %s query failed (reqId 0x%x error 0x%x)", lineIndex, fileName, result->RequestId,
            result->Status);
    }
    else
    {
        file->Status = ERROR_SUCCESS;
        file->Size = (ULONG)result->DataSize;
        if (file->Size != 0)
        {
            BYTE *data = static_cast<BYTE *>(WwanMemAlloc(file->Size));
            if (data != nullptr)
            {
                memcpy(data, reinterpret_cast<const BYTE *>(result) + result->DataOffset, file->Size);
                file->Data = std::shared_ptr<BYTE>(data, WwanMemFree);
                WwanLog::Info(
                    "CWwanExecutorRil::handleUiccReadRsp", &m_interfaceId,
                    L"Line %d %s obtained (len %d reqId 0x%x)", lineIndex, fileName, file->Size, result->RequestId);
            }
            else
            {
                file->Status = WWAN_STATUS_FAILURE;
                file->Size = 0;
                WwanLog::Error(
                    "CWwanExecutorRil::handleUiccReadRsp", &m_interfaceId,
                    L"Line %d %s obtained (len %d reqId 0x%x) but no more memory to handle", lineIndex, fileName,
                    (ULONG)result->DataSize, result->RequestId);
            }
        }
        else
        {
            WwanLog::Info(
                "CWwanExecutorRil::handleUiccReadRsp", &m_interfaceId,
                L"Line %d %s obtained (len %d) and data len is 0", lineIndex, fileName, result->RequestId);
        }
    }

    bool isPartial = false;
    for (ULONG i = 0; i < m_imsi.cImsi; i++)
    {
        const ExecRilUiccLineInfo& line = m_lineInfo[i];
        if ((line.Gid1.RequestId != 0) || (line.Pnn.RequestId != 0))
        {
            return;
        }
        if ((line.Gid1.Status != ERROR_SUCCESS) || (line.Pnn.Status != ERROR_SUCCESS))
        {
            isPartial = true;
        }
    }

    m_efStatus = ERROR_SUCCESS;
    m_isEfInfoPartial = isPartial;
    if (!m_additionalInfoRequests.empty())
    {
        buildSendUiccAdditionalInfoNotif();
    }
}

//
// The kind of the card decides where its files are.
//
void CWwanExecutorRil::handleUiccCardInfoRsp(const WWAN_INTF_OP_INFO *result)
{
    if (result->RequestId == 0)
    {
        WwanLog::Error("CWwanExecutorRil::handleUiccCardInfoRsp", &m_interfaceId, L"requestID is 0");
        return;
    }
    if (result->RequestId != m_cardInfoRequestId)
    {
        WwanLog::Info(
            "CWwanExecutorRil::handleUiccCardInfoRsp", &m_interfaceId, L"RSP (reqID 0x%x) not for us (0x%d)",
            result->RequestId, m_cardInfoRequestId);
        return;
    }

    m_cardInfoRequestId = 0;
    if ((result->Status != ERROR_SUCCESS) || (result->DataSize < CardInfoSize))
    {
        WwanLog::Error(
            "CWwanExecutorRil::handleUiccCardInfoRsp", &m_interfaceId,
            L"failure (0x%x) or invalid size (%d) for request 0x%x", result->Status, (ULONG)result->DataSize,
            result->RequestId);
        if (!m_additionalInfoRequests.empty())
        {
            m_efStatus = WWAN_STATUS_FAILURE;
            buildSendUiccAdditionalInfoNotif();
        }
        return;
    }

    memcpy(&m_cardInfo, result + 1, CardInfoSize);
    m_isCardInfoReceived = true;

    const DWORD needed = RIL_PARAM_CARDINFO_NUMAPPS | RIL_PARAM_CARDINFO_APPINFO;
    if ((m_cardInfo.cbSize >= CardInfoSize) && ((m_cardInfo.dwParams & needed) == needed))
    {
        WwanLog::Info(
            "CWwanExecutorRil::handleUiccCardInfoRsp", &m_interfaceId,
            L"success respond (reqID 0x%x) UiccAppType %d ", result->RequestId, m_cardInfo.AppInfo[0].dwUiccAppType);
    }
    else
    {
        m_cardInfo.AppInfo[0].dwUiccAppType = RIL_UICCAPPTYPE_USIM;
        WwanLog::Info(
            "CWwanExecutorRil::handleUiccCardInfoRsp", &m_interfaceId,
            L"invalid data (size %d dwParams 0x%x) in a success respond (reqID 0x%x). We will assume "
            L"RIL_UICCAPPTYPE_USIM",
            m_cardInfo.cbSize, m_cardInfo.dwParams, result->RequestId);
    }
    queryUiccEFInfo();
}

//
// The digits of the network code in the IMSI of a line.
//
ULONG CWwanExecutorRil::getMncLen(ULONG line) const
{
    WNF_CELL_HOME_OPERATOR_INFO_TYPE homeOperators;
    ULONG size = 0;
    HRESULT hr = WnfRepository::_ReadValue(
        m_canWnfTable.HomeOperator, &homeOperators, sizeof(homeOperators), size, nullptr);
    if (FAILED(hr) || (size == 0))
    {
        WwanLog::Error("CWwanExecutorRil::getMncLen", nullptr, L"failed to get HOME_OPERATOR_INFO WNF");
        return 3;
    }

    WCHAR networkCode[7];
    StringCchPrintfW(
        networkCode, ARRAYSIZE(networkCode), L"%03d%03d", homeOperators.Operators[line].dwMCC,
        homeOperators.Operators[line].dwMNC);
    return (wcsncmp(m_imsi.wszImsi[line], networkCode, wcslen(networkCode)) == 0) ? 3 : 2;
}

//
// Answers all requests that wait.
//
void CWwanExecutorRil::buildSendUiccAdditionalInfoNotif()
{
    const ULONG languageCount = m_isLanguagesReceived ? m_languages.LanguageCount : 0;
    const ULONG languageSize = (ULONG)Align4(languageCount * sizeof(WORD));

    ULONG size = sizeof(WWAN_INTF_OP_INFO) + sizeof(WWAN_UICC_ADDITIONAL_INFO) + languageSize;
    for (ULONG i = 0; i < m_imsi.cImsi; i++)
    {
        size += sizeof(WWAN_UICC_LINE_INFO) + Align4(m_lineInfo[i].Gid1.Size + m_lineInfo[i].Pnn.Size);
    }

    BYTE *buffer = static_cast<BYTE *>(WwanMemAlloc(size));
    if (buffer == nullptr)
    {
        WwanLog::Error("CWwanExecutorRil::buildSendUiccAdditionalInfoNotif", nullptr, L"out of memory");
        m_additionalInfoRequests.clear();
        return;
    }
    memset(buffer, 0, size);

    WWAN_INTF_OP_INFO *header = reinterpret_cast<WWAN_INTF_OP_INFO *>(buffer);
    header->Status = (m_efStatus != ERROR_SUCCESS) ? WWAN_STATUS_FAILURE : ERROR_SUCCESS;
    header->DataOffset = sizeof(WWAN_INTF_OP_INFO);
    header->DataSize = size - sizeof(WWAN_INTF_OP_INFO);

    if (m_efStatus == ERROR_SUCCESS)
    {
        WWAN_UICC_ADDITIONAL_INFO *info = reinterpret_cast<WWAN_UICC_ADDITIONAL_INFO *>(header + 1);
        info->Version = 1;
        info->Size = size - sizeof(WWAN_INTF_OP_INFO);
        info->Params = 0;
        info->LanguageCount = languageCount;
        info->LineCount = m_imsi.cImsi;

        BYTE *next = reinterpret_cast<BYTE *>(info + 1);
        if (languageCount != 0)
        {
            info->Params = 1;
            memcpy(next, m_languages.Languages, languageCount * sizeof(WORD));
            next += languageSize;
            if ((languageCount & 1) != 0)
            {
                reinterpret_cast<WORD *>(next)[-1] = 0xFFFF;
            }
        }

        for (ULONG i = 0; i < m_imsi.cImsi; i++)
        {
            const UICC_FILE& gid1 = m_lineInfo[i].Gid1;
            const UICC_FILE& pnn = m_lineInfo[i].Pnn;
            WWAN_UICC_LINE_INFO *line = reinterpret_cast<WWAN_UICC_LINE_INFO *>(next);
            BYTE *lineData = reinterpret_cast<BYTE *>(line + 1);

            line->Version = 1;
            line->Size = sizeof(WWAN_UICC_LINE_INFO) + Align4(gid1.Size + pnn.Size);
            next += line->Size;

            line->Params = WWAN_UICC_LINE_IMSI | WWAN_UICC_LINE_MNC_LENGTH;
            StringCchCopyW(line->Imsi, ARRAYSIZE(line->Imsi), m_imsi.wszImsi[i]);
            line->MncLength = getMncLen(i);
            StringCchCopyW(
                line->ServiceProviderName, ARRAYSIZE(line->ServiceProviderName), m_serviceProviderName.c_str());

            line->Gid1Length = gid1.Size;
            if (gid1.Size != 0)
            {
                line->Params |= WWAN_UICC_LINE_GID1;
                memcpy(lineData, gid1.Data.get(), gid1.Size);
            }
            line->PnnLength = pnn.Size;
            if (pnn.Size != 0)
            {
                line->Params |= WWAN_UICC_LINE_PNN;
                memcpy(lineData + gid1.Size, pnn.Data.get(), pnn.Size);
            }
        }
    }

    while (!m_additionalInfoRequests.empty())
    {
        header->RequestId = m_additionalInfoRequests.front();
        notify(WwanNotificationUiccAdditionalInfo, size, buffer);
        m_additionalInfoRequests.pop_front();
    }
    WwanMemFree(buffer);
}

ULONG CWwanExecutorRil::GetUiccAdditionalInfo(ULONG *requestId)
{
    if (!m_additionalInfoRequests.empty())
    {
        WwanLog::Info(
            "CWwanExecutorRil::GetUiccAdditionalInfo", nullptr,
            L"a request comes at the time previous request is in progress (size %d)",
            (ULONG)m_additionalInfoRequests.size());
    }

    const ULONG newRequestId = CWwanManager::GetNextRequestId();
    m_additionalInfoRequests.push_back(newRequestId);
    if (requestId != nullptr)
    {
        *requestId = newRequestId;
    }

    _WWAN_READY_INFO readyInfo;
    if (!computeReadyInfo(readyInfo))
    {
        WwanLog::Info(
            "CWwanExecutorRil::GetUiccAdditionalInfo", nullptr, L" SIM is not ready (reqID 0x%x)", newRequestId);
        buildSendUiccAdditionalInfoNotif();
        return ERROR_SUCCESS;
    }

    if (!m_isCardInfoReceived)
    {
        if (m_cardInfoRequestId != 0)
        {
            WwanLog::Info(
                "CWwanExecutorRil::GetUiccAdditionalInfo", nullptr,
                L" A query (reqId 0x%x) for UICCCARDINFO. Get (reqID 0x%x) will be complete later",
                m_cardInfoRequestId, newRequestId);
        }
        else
        {
            GetUiccInfo(&m_cardInfoRequestId);
            WwanLog::Info(
                "CWwanExecutorRil::GetUiccAdditionalInfo", nullptr, L" UICCCARDINFO query started (reqID 0x%x)",
                newRequestId);
        }
        return ERROR_SUCCESS;
    }

    if (m_efStatus == WWAN_STATUS_PENDING)
    {
        WwanLog::Info(
            "CWwanExecutorRil::GetUiccAdditionalInfo", nullptr,
            L" UICC EFs query is in progress. Get (reqID 0x%x) will be complete later", newRequestId);
        return ERROR_SUCCESS;
    }
    if ((m_efStatus == ERROR_SUCCESS) && !m_isEfInfoPartial)
    {
        WwanLog::Info(
            "CWwanExecutorRil::GetUiccAdditionalInfo", nullptr, L" EFs were queried already (reqID 0x%x)",
            newRequestId);
        buildSendUiccAdditionalInfoNotif();
        return ERROR_SUCCESS;
    }

    //
    // What could not be read before may be there now.
    //
    resetUiccEFInfo(false);
    queryUiccEFInfo();
    if (m_efStatus != WWAN_STATUS_FAILURE)
    {
        WwanLog::Info(
            "CWwanExecutorRil::GetUiccAdditionalInfo", nullptr,
            L" UICC EFs query started. Get (reqID 0x%x) will be complete later", newRequestId);
        return ERROR_SUCCESS;
    }
    WwanLog::Error(
        "CWwanExecutorRil::GetUiccAdditionalInfo", nullptr, L"EF queries failed to start (reqID 0x%x)",
        newRequestId);
    buildSendUiccAdditionalInfoNotif();
    return ERROR_SUCCESS;
}
