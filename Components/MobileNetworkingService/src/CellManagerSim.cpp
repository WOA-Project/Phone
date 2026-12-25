/*++

Module Name:

    CellManagerSim.cpp

Abstract:

    The SIM cards: which executor has which one, their setup, names, lines and subscribers.

Environment:

    User mode service

--*/

#include "CellManagerData.h"

using namespace CellStates;

namespace
{
//
// A modem driver may need two minutes to refuse the configuration, and answers nothing else until
// then
//
const auto ConfigureTimeout = std::chrono::seconds(150);

//
// How long a modem gets to find a network with the SIM it chose itself
//
#ifndef CELLMANAGER_NETWORK_SECONDS
#define CELLMANAGER_NETWORK_SECONDS 30
#endif
const auto NetworkTimeout = std::chrono::seconds(CELLMANAGER_NETWORK_SECONDS);

BOOL
IsTelephonyApp(DWORD type)
{
    return type == RIL_UICCAPPTYPE_MF_SIM || type == RIL_UICCAPPTYPE_USIM;
}

//
// The default alphabet of GSM (3GPP TS 23.038). Desktop Windows has no code page for it.
//
const WCHAR GsmAlphabet[] =
    L"@\x00A3$\x00A5\x00E8\x00E9\x00F9\x00EC\x00F2\x00C7\n\x00D8\x00F8\r\x00C5\x00E5"
    L"\x0394_\x03A6\x0393\x039B\x03A9\x03A0\x03A8\x03A3\x0398\x039E\x00A0\x00C6\x00E6\x00DF"
    L"\x00C9"
    L" !\"#\x00A4%&'()*+,-./0123456789:;<=>?"
    L"\x00A1" L"ABCDEFGHIJKLMNOPQRSTUVWXYZ\x00C4\x00D6\x00D1\x00DC\x00A7"
    L"\x00BF" L"abcdefghijklmnopqrstuvwxyz\x00E4\x00F6\x00F1\x00FC\x00E0";
static_assert(ARRAYSIZE(GsmAlphabet) == 128 + 1, "size");

/*++

Routine Description:

    The operator name in EF_SPN: a byte that says when to show it, then the name up to 0xFF. It is
    in the GSM alphabet, or in big-endian UCS2 after 0x80. FALSE for the two other UCS2 forms, which
    the original does not read either.

--*/

BOOL
DecodeOperatorName(const BYTE *data,
                   size_t size,
                   std::wstring *name)
{
    size_t end = 1;

    while (end < size && data[end] != 0xFF)
    {
        end++;
    }

    name->clear();

    if (end <= 1 || end > size)
    {
        return TRUE;
    }

    if (data[1] == 0x81 || data[1] == 0x82)
    {
        return FALSE;
    }

    if (data[1] == 0x80)
    {
        for (size_t i = 2; i + 1 < end; i += 2)
        {
            name->push_back(static_cast<WCHAR>((data[i] << 8) | data[i + 1]));
        }
    }
    else
    {
        for (size_t i = 1; i < end; i++)
        {
            name->push_back(GsmAlphabet[data[i] & 0x7F]);
        }
    }

    return TRUE;
}
} // namespace

//
// SIM cards and lines
//

BOOL
CellManager::Refresh(BOOL turnOnRadio)
{
    if (!ReadCards())
    {
        return FALSE;
    }

    ReadSystemTypes();

    for (DWORD executor = 0; executor < MaxExecutors; executor++)
    {
        RILEXECUTORCONFIG config = {};
        m_present[executor] = Configure(executor, &config);

        if (!m_present[executor])
        {
            continue;
        }

        m_config[executor] = config;

        //
        // The lines come first, the registration refers to them
        //
        if (m_publishLines)
        {
            PublishLines(executor);
        }

        Publish(executor, SupportedSystemTypes, &m_systemTypes[executor], sizeof(DWORD));
        ReadRadio(executor, turnOnRadio && !m_needsSetUp[executor]);
        ReadPreferences(executor);
        ReadSubscriber(executor);
        ReadMediaPreferences(executor);
        ReadRegistration(executor);
        ReadSignal(executor);
        ReadImsStatus(executor);
    }

    //
    // The lines need a name at once, the one on the SIM takes longer
    //
    PublishCardNames();
    Publish(0, RadioType, &m_radioType, sizeof(m_radioType));
    ReadCardNames();
    PublishCardNames();

    //
    // Last, as this can take a while
    //
    for (DWORD executor = 0; executor < MaxExecutors; executor++)
    {
        if (m_present[executor] && m_needsSetUp[executor])
        {
            SetUp(executor);
            m_needsSetUp[executor] = FALSE;
            ReadRadio(executor, turnOnRadio);
            ReadPreferences(executor);
            ReadRegistration(executor);
            ReadSignal(executor);
        }
    }

    return m_present[0] || m_present[1];
}

BOOL
CellManager::ReadCards()
{
    std::vector<BYTE> data;

    if (!Request("EnumerateSlots", &data,
                 [&](LPVOID context) { return RIL_EnumerateSlots(m_ril, context); }) ||
        data.size() < FIELD_OFFSET(RILUICCSLOTINFO, dwSlotState))
    {
        return FALSE;
    }

    const RILUICCSLOTINFO *slots = reinterpret_cast<const RILUICCSLOTINFO *>(data.data());
    const size_t available =
        (data.size() - FIELD_OFFSET(RILUICCSLOTINFO, dwSlotState)) / sizeof(DWORD);
    const size_t count = min(static_cast<size_t>(slots->dwNumOfUiccSlots), available);

    const std::vector<Card> before = std::move(m_cards);
    m_cards.assign(count, Card());

    for (DWORD slot = 0; slot < count; slot++)
    {
        std::vector<BYTE> cardData;
        const size_t header = FIELD_OFFSET(RILUICCCARDINFO, AppInfo);

        if (slots->dwSlotState[slot] != RIL_UICCSLOT_ACTIVE ||
            !Request("GetCardInfo", &cardData,
                     [&](LPVOID context) { return RIL_GetCardInfo(m_ril, context, slot); }) ||
            cardData.size() < header)
        {
            continue;
        }

        const RILUICCCARDINFO *info = reinterpret_cast<const RILUICCCARDINFO *>(cardData.data());
        Card &card = m_cards[slot];

        card.active = TRUE;
        card.isVirtual = (info->dwParams & RIL_PARAM_CARDINFO_ISVIRTUAL) && info->fIsVirtualCard;
        memcpy(card.iccId, info->IccId, sizeof(card.iccId));

        if (slot < before.size() && memcmp(before[slot].iccId, card.iccId, sizeof(card.iccId)) == 0)
        {
            card.operatorName = before[slot].operatorName;
            card.name = before[slot].name;
        }

        const size_t apps = min(static_cast<size_t>(info->dwNumApps),
                                (cardData.size() - header) / sizeof(RILUICCAPPINFO));
        card.apps.assign(info->AppInfo, info->AppInfo + apps);
    }

    return TRUE;
}

const RILUICCAPPINFO *
CellManager::FindApp(HUICCAPP app,
                     DWORD *slot) const
{
    for (DWORD i = 0; i < m_cards.size(); i++)
    {
        for (const RILUICCAPPINFO &info : m_cards[i].apps)
        {
            if (info.hUiccApp == app)
            {
                *slot = i;
                return &info;
            }
        }
    }

    return nullptr;
}

/*++

Routine Description:

    The SIM of the executor: the one it has, or else the one of its slot. FALSE when there is no
    such executor.

--*/

BOOL
CellManager::Configure(DWORD executor,
                       RILEXECUTORCONFIG *config)
{
    std::vector<BYTE> data;

    if (!Request("GetExecutorConfig", &data,
                 [&](LPVOID context) { return RIL_GetExecutorConfig(m_ril, context, executor); }) ||
        data.size() < sizeof(RILEXECUTORCONFIG))
    {
        return FALSE;
    }

    memcpy(config, data.data(), sizeof(*config));
    config->dwNumApps = min(config->dwNumApps, static_cast<DWORD>(ARRAYSIZE(config->lphUiccApps)));

    m_needsSetUp[executor] = FALSE;

    DWORD slot;

    if ((config->dwFlags & RIL_EXECUTORFLAG_ENABLED) && config->dwNumApps != 0 &&
        FindApp(config->lphUiccApps[0], &slot) != nullptr)
    {
        return TRUE;
    }

    std::cout << "CellManager: executor " << executor << " has flags " << config->dwFlags
              << ", applications " << config->dwNumApps << std::endl;

    RILEXECUTORCONFIG wanted = {sizeof(RILEXECUTORCONFIG), RIL_EXECUTORFLAG_ENABLED, 0, {0, 0}};

    if (executor < m_cards.size())
    {
        for (const RILUICCAPPINFO &app : m_cards[executor].apps)
        {
            if (IsTelephonyApp(app.dwUiccAppType))
            {
                wanted.dwNumApps = 1;
                wanted.lphUiccApps[0] = app.hUiccApp;
                break;
            }
        }
    }

    if (wanted.dwNumApps == 0)
    {
        //
        // Without a SIM there is no line
        //
        config->dwNumApps = 0;
        return TRUE;
    }

    //
    // The line belongs to this SIM in any case. Some modems use it without being told and refuse
    // the configuration.
    //
    *config = wanted;
    m_needsSetUp[executor] = m_refused[executor] != wanted.lphUiccApps[0];

    return TRUE;
}

/*++

Routine Description:

    Gives the executor its SIM, unless it finds a network without that

--*/

void
CellManager::SetUp(DWORD executor)
{
    RILEXECUTORCONFIG wanted = m_config[executor];
    const auto end = std::chrono::steady_clock::now() + NetworkTimeout;

    do
    {
        if (HasNetwork(executor) || MustStop())
        {
            return;
        }

        Sleep(1000);
    } while (std::chrono::steady_clock::now() < end);

    if (Request(
            "SetExecutorConfig", nullptr, [&](LPVOID context)
            { return RIL_SetExecutorConfig(m_ril, context, executor, &wanted); }, ConfigureTimeout))
    {
        m_configured = TRUE;
    }
    else if (!MustStop())
    {
        std::cout << "CellManager: executor " << executor << " did not accept its SIM" << std::endl;
        m_refused[executor] = wanted.lphUiccApps[0];
    }
}

BOOL
CellManager::MustStop()
{
    std::lock_guard<std::mutex> lock(m_lock);
    return m_exit || (m_stop != NULL && WaitForSingleObject(m_stop, 0) == WAIT_OBJECT_0);
}

BOOL
CellManager::HasNetwork(DWORD executor)
{
    std::vector<BYTE> data;

    if (!Request("GetCurrentRegStatus", &data,
                 [&](LPVOID context) { return RIL_GetCurrentRegStatus(m_ril, context, executor); }))
    {
        return FALSE;
    }

    const RILREGSTATUSINFO *info = reinterpret_cast<const RILREGSTATUSINFO *>(data.data());

    for (size_t i = 0; i < data.size() / sizeof(RILREGSTATUSINFO); i++)
    {
        if ((info[i].dwParams & RIL_PARAM_REGSI_REGSTATUS) && IsRegistered(info[i].dwRegStatus))
        {
            return TRUE;
        }
    }

    return FALSE;
}

/*++

Routine Description:

    Names the SIM cards after their operator, followed by the last four digits of the own number
    when the SIM has it. A name that cannot be read stays as it was.

--*/

void
CellManager::ReadCardNames()
{
    const size_t MaxName = ARRAYSIZE(CardNameData::name) - 1;
    const size_t MaxOperatorName = ARRAYSIZE(CardNameData::serviceProviderName) - 1;

    for (DWORD slot = 0; slot < min(static_cast<DWORD>(m_cards.size()), MaxExecutors); slot++)
    {
        Card &card = m_cards[slot];

        for (const RILUICCAPPINFO &app : card.apps)
        {
            if (!IsTelephonyApp(app.dwUiccAppType))
            {
                continue;
            }

            std::wstring text;
            std::wstring digits = ReadOwnNumber(app.hUiccApp);
            PhoneNumberData number = {};

            wcsncpy_s(number.number, digits.c_str(), _TRUNCATE);
            Publish(slot, PhoneNumber, &number, sizeof(number));

            if (!ReadOperatorName(app, &text))
            {
                break;
            }

            card.operatorName.clear();

            for (WCHAR c : text)
            {
                if (c != L'\0' && c != L'\r' && c != L'\n' &&
                    card.operatorName.size() < MaxOperatorName)
                {
                    card.operatorName.push_back(c);
                }
            }

            card.name = card.operatorName;

            if (!card.name.empty() && !digits.empty())
            {
                digits.erase(0, digits.size() - min(digits.size(), static_cast<size_t>(4)));

                //
                // The space is the first to go when the name is too long, as in the original
                //
                card.name = (card.name + L" ").substr(0, MaxName - digits.size()) + digits;
            }

            break;
        }
    }
}

/*++

Routine Description:

    Reads EF_SPN. The name is empty when the operator left it out, FALSE when it cannot be read.

--*/

BOOL
CellManager::ReadOperatorName(const RILUICCAPPINFO &app,
                              std::wstring *name)
{
    RILUICCCMDPARAMETERS command = {};
    std::vector<BYTE> data;

    command.cbSize = sizeof(command);
    command.dwParams = RIL_PARAM_SCP_FILEPATH | RIL_PARAM_SCP_PARAM3;
    command.filePath.hUiccApp = app.hUiccApp;

    if (app.dwUiccAppType == RIL_UICCAPPTYPE_USIM)
    {
        command.filePath.dwFilePathLen = 2;
        command.filePath.wFilePath[0] = 0x7FFF;
        command.filePath.wFilePath[1] = 0x6F46;
    }
    else
    {
        command.filePath.dwFilePathLen = 3;
        command.filePath.wFilePath[0] = 0x3F00;
        command.filePath.wFilePath[1] = 0x7F20;
        command.filePath.wFilePath[2] = 0x6F46;
    }

    if (!Request("GetUiccRecordStatus", &data, [&](LPVOID context)
                 { return RIL_GetUiccRecordStatus(m_ril, context, &command.filePath); }) ||
        data.size() < FIELD_OFFSET(RILUICCRECORDSTATUS, fileLockStatus))
    {
        return FALSE;
    }

    const RILUICCRECORDSTATUS *status = reinterpret_cast<const RILUICCRECORDSTATUS *>(data.data());

    if (status->dwRecordType != RIL_UICCRECORDTYPE_TRANSPARENT)
    {
        return FALSE;
    }

    command.dwParameter3 = status->dwSize;

    const size_t header = FIELD_OFFSET(RILUICCRESPONSE, pbResponse);

    if (!Request("SendRestrictedUiccCmd", &data,
                 [&](LPVOID context)
                 {
                     return RIL_SendRestrictedUiccCmd(m_ril, context, RIL_UICCCMD_READBINARY,
                                                      &command, nullptr, 0, nullptr);
                 }) ||
        data.size() < header)
    {
        return FALSE;
    }

    const RILUICCRESPONSE *response = reinterpret_cast<const RILUICCRESPONSE *>(data.data());

    //
    // 0x6x is an error of the SIM
    //
    if ((response->dwParams & RIL_PARAM_SR_STATUSWORD1) &&
        (response->dwStatusWord1 & 0xF0) == 0x60)
    {
        return FALSE;
    }

    return DecodeOperatorName(
        response->pbResponse,
        min(static_cast<size_t>(response->dwResponseSize), data.size() - header), name);
}

std::wstring
CellManager::ReadOwnNumber(HUICCAPP app)
{
    std::vector<BYTE> data;
    const size_t header = FIELD_OFFSET(RILUICCSUBSCRIBERNUMBERS, rsiInfo);

    if (!Request("GetSubscriberNumbers", &data, [&](LPVOID context)
                 { return RIL_GetSubscriberNumbers(m_ril, context, app); }) ||
        data.size() < header + sizeof(RILSUBSCRIBERINFO))
    {
        return std::wstring();
    }

    const RILUICCSUBSCRIBERNUMBERS *numbers =
        reinterpret_cast<const RILUICCSUBSCRIBERNUMBERS *>(data.data());

    if (numbers->dwNumSubscribers == 0 || !(numbers->rsiInfo[0].dwParams & RIL_PARAM_SI_ADDRESS))
    {
        return std::wstring();
    }

    const RILADDRESS &address = numbers->rsiInfo[0].raAddress;
    std::wstring number(address.wszAddress,
                        wcsnlen(address.wszAddress, ARRAYSIZE(address.wszAddress)));

    if (!number.empty() && number[0] != L'+' && (address.dwParams & RIL_PARAM_A_TYPE) &&
        address.dwType == RIL_ADDRTYPE_INTERNATIONAL)
    {
        number.insert(0, 1, L'+');
    }

    return number;
}

/*++

Routine Description:

    A registration counts for the phone lines only when the SIM card has a name

--*/

void
CellManager::PublishCardNames()
{
    for (DWORD slot = 0; slot < min(static_cast<DWORD>(m_cards.size()), MaxExecutors); slot++)
    {
        if (!m_cards[slot].active)
        {
            continue;
        }

        CardNameData data = {};
        memcpy(data.iccId, m_cards[slot].iccId, sizeof(data.iccId));

        wcsncpy_s(data.serviceProviderName, m_cards[slot].operatorName.c_str(), _TRUNCATE);

        const std::wstring chosen = ReadChosenName(m_cards[slot].iccId);

        if (!chosen.empty())
        {
            wcsncpy_s(data.name, chosen.c_str(), _TRUNCATE);
        }
        else if (!m_cards[slot].name.empty())
        {
            wcsncpy_s(data.name, m_cards[slot].name.c_str(), _TRUNCATE);
        }
        else if (m_cards.size() == 1)
        {
            wcscpy_s(data.name, L"SIM");
        }
        else
        {
            swprintf_s(data.name, L"SIM %lu", slot + 1);
        }

        Publish(slot, CardName, &data, sizeof(data));
    }
}

void
CellManager::PublishLines(DWORD executor)
{
    const RILEXECUTORCONFIG &config = m_config[executor];
    ConfiguredLinesData lines = {};
    DWORD slot = executor;
    BOOL ruim = FALSE;

    for (DWORD i = 0; i < config.dwNumApps; i++)
    {
        const RILUICCAPPINFO *app = FindApp(config.lphUiccApps[i], &slot);

        if (app == nullptr)
        {
            continue;
        }

        LineId &line = lines.lines[lines.count++];

        memcpy(line.iccId, m_cards[slot].iccId, sizeof(line.iccId));
        line.appType = static_cast<BYTE>(app->dwUiccAppType);

        const DWORD appId = RIL_PARAM_UICCAPPINFO_APPIDLENGTH | RIL_PARAM_UICCAPPINFO_APPID;

        if ((app->dwParams & appId) == appId)
        {
            memcpy(line.appId, app->bAppId,
                   min(static_cast<size_t>(app->dwAppIdLength), sizeof(line.appId)));
        }

        ruim |= app->dwUiccAppType == RIL_UICCAPPTYPE_MF_RUIM;
    }

    lines.size = sizeof(lines);
    lines.slot = slot;

    if (slot < m_cards.size() && m_cards[slot].active)
    {
        memcpy(lines.iccId, m_cards[slot].iccId, sizeof(lines.iccId));
        lines.virtualRuimConfigured = m_cards[slot].isVirtual && ruim;
    }

    Publish(executor, ConfiguredLines, &lines, sizeof(lines));
}

void
CellManager::ReadSubscriber(DWORD executor)
{
    ImsiData imsi = {};
    HomeOperatorData home = {};
    std::vector<BYTE> data;

    for (RILNETWORKCODE &code : home.code)
    {
        code.cbSize = sizeof(code);
        code.dwParams = RIL_PARAM_NETWORKCODE_EXECUTOR;
        code.dwExecutor = executor;
    }

    const RILEXECUTORCONFIG &config = m_config[executor];

    for (DWORD i = 0; i < config.dwNumApps; i++)
    {
        if (!Request("GetIMSI", &data, [&](LPVOID context)
                     { return RIL_GetIMSI(m_ril, context, config.lphUiccApps[i]); }) ||
            data.size() < sizeof(RILIMSI))
        {
            //
            // The PIN is missing, perhaps. The applications of the SIM are reported again after
            // that.
            //
            continue;
        }

        const RILIMSI *info = reinterpret_cast<const RILIMSI *>(data.data());
        RILNETWORKCODE &code = home.code[home.count++];

        if (info->dwParams & 1)
        {
            wcsncpy_s(imsi.imsi[imsi.count], info->wszImsi, _TRUNCATE);
        }

        imsi.count++;

        if (info->dwParams & 2)
        {
            code.dwParams |= RIL_PARAM_NETWORKCODE_MCC;
            code.dwMCC = info->dwMcc;
        }

        if (info->dwParams & 4)
        {
            code.dwParams |= RIL_PARAM_NETWORKCODE_MNC;
            code.dwMNC = info->dwMnc;
        }
    }

    Publish(executor, HomeOperator, &home, sizeof(home));
    Publish(executor, Imsi, &imsi, sizeof(imsi));
}
