/*++

Module Name:

    RoamingFilter.cpp

Abstract:

    Tells home from roaming networks with the tables of the operator.

--*/

#include "pch.h"
#include "RoamingFilter.h"

namespace
{
const ULONG MaximumTableEntries = 1000;

//
// The countries of CDMA networks, for the ranges the registry has nothing for.
//
const SIDMCCMapping DefaultSidMccTable[] =
{
    {14976, 15103, 412, 412}, {31456, 31471, 276, 276}, {8288, 8319, 603, 603},
    {9504, 9535, 631, 631}, {8144, 8159, 344, 344}, {32128, 32255, 722, 722},
    {9648, 9663, 363, 363}, {7680, 7807, 505, 505}, {8320, 8447, 505, 505},
    {22912, 23039, 232, 232}, {8080, 8095, 364, 364}, {31408, 31423, 426, 426},
    {13472, 13503, 470, 470}, {8160, 8175, 342, 342}, {23936, 24063, 206, 206},
    {32640, 32649, 702, 702}, {9088, 9119, 616, 616}, {31232, 31263, 736, 736},
    {10176, 10207, 652, 652}, {31872, 32127, 724, 724}, {8112, 8127, 348, 348},
    {10880, 10895, 528, 528}, {15584, 15615, 284, 284}, {8992, 9023, 613, 613},
    {9952, 9983, 642, 642}, {11104, 11135, 456, 456}, {9344, 9375, 624, 624},
    {16384, 18431, 302, 302}, {8848, 8863, 625, 625}, {8128, 8143, 346, 346},
    {9312, 9343, 623, 623}, {9280, 9311, 622, 622}, {31744, 31754, 730, 730},
    {31809, 31820, 730, 730}, {31841, 31854, 730, 730}, {13568, 14335, 460, 460},
    {25600, 26111, 460, 460}, {31616, 31743, 732, 732}, {10208, 10239, 654, 654},
    {11136, 11151, 548, 548}, {32544, 32575, 712, 712}, {8960, 8991, 612, 612},
    {32256, 32383, 368, 368}, {31200, 31231, 280, 280}, {16128, 16255, 230, 230},
    {9440, 9471, 630, 630}, {22528, 22543, 238, 238}, {8912, 8927, 638, 638},
    {9616, 9631, 366, 366}, {8832, 8847, 370, 370}, {31296, 31327, 740, 740},
    {8224, 8255, 602, 602}, {32704, 32735, 706, 706}, {9376, 9407, 627, 627},
    {10872, 10879, 248, 248}, {9760, 9791, 636, 636}, {7936, 7951, 288, 288},
    {11040, 11071, 550, 550}, {10960, 10975, 542, 542}, {24448, 24451, 244, 244},
    {23680, 23935, 208, 208}, {31328, 31359, 742, 742}, {11248, 11263, 547, 547},
    {9408, 9439, 628, 628}, {8544, 8575, 607, 607}, {22016, 22271, 262, 262},
    {9216, 9247, 620, 620}, {31440, 31455, 266, 266}, {24192, 24319, 202, 202},
    {7952, 7967, 290, 290}, {8064, 8079, 352, 352}, {31360, 31375, 340, 340},
    {9696, 9711, 535, 535}, {32672, 32703, 704, 704}, {8800, 8831, 611, 611},
    {8800, 8831, 632, 632}, {31264, 31295, 738, 738}, {32608, 32639, 372, 372},
    {32736, 32767, 708, 708}, {10640, 10655, 454, 454}, {15744, 15871, 216, 216},
    {24416, 24447, 274, 274}, {14464, 14847, 404, 405}, {10496, 10623, 510, 510},
    {15616, 15743, 432, 432}, {15456, 15487, 418, 418}, {24384, 24387, 272, 272},
    {8448, 8479, 425, 425}, {23168, 23423, 222, 222}, {8176, 8191, 338, 338},
    {12288, 13311, 440, 441}, {15392, 15423, 416, 416}, {8928, 8943, 401, 401},
    {9856, 9887, 639, 639}, {11200, 11215, 545, 545}, {11072, 11103, 467, 467},
    {2176, 2303, 450, 450}, {11312, 11327, 419, 419}, {21550, 21566, 437, 437},
    {13440, 13471, 457, 457}, {10784, 10785, 247, 247}, {15360, 15391, 415, 415},
    {9600, 9615, 651, 651}, {9152, 9183, 618, 618}, {8512, 8543, 606, 606},
    {24352, 24383, 270, 270}, {11296, 11311, 455, 455}, {10048, 10079, 646, 646},
    {10144, 10175, 650, 650}, {10368, 10495, 502, 502}, {13536, 13567, 472, 472},
    {8768, 8799, 610, 610}, {31472, 31475, 278, 278}, {11280, 11295, 551, 551},
    {31376, 31391, 340, 340}, {8736, 8767, 609, 609}, {9120, 9151, 617, 617},
    {24576, 25075, 334, 334}, {25100, 25124, 334, 334}, {15922, 15937, 259, 259},
    {10752, 10767, 212, 212}, {15520, 15551, 428, 428}, {8048, 8063, 354, 354},
    {8256, 8287, 604, 604}, {9984, 10015, 643, 643}, {15232, 15359, 414, 414},
    {10112, 10143, 649, 649}, {10896, 10911, 536, 536}, {15552, 15583, 429, 429},
    {24064, 24191, 204, 204}, {31392, 31407, 362, 362}, {11216, 11231, 546, 546},
    {8576, 8703, 530, 530}, {32512, 32543, 710, 710}, {9024, 9055, 614, 614},
    {9248, 9279, 621, 621}, {9680, 9695, 534, 534}, {22272, 22399, 242, 242},
    {11344, 11359, 422, 422}, {14848, 14975, 410, 410}, {10976, 10991, 552, 552},
    {32576, 32607, 714, 714}, {11008, 11039, 537, 537}, {31104, 31135, 744, 744},
    {32384, 32511, 716, 716}, {10624, 10639, 515, 515}, {10656, 10751, 515, 515},
    {16256, 16383, 260, 260}, {24320, 24351, 268, 268}, {31424, 31439, 427, 427},
    {9440, 9471, 629, 629}, {8944, 8959, 647, 647}, {16000, 16127, 226, 226},
    {11556, 11599, 250, 250}, {9728, 9759, 635, 635}, {8032, 8047, 356, 356},
    {8016, 8031, 358, 358}, {7894, 7999, 308, 308}, {10816, 10831, 308, 308},
    {8000, 8007, 360, 360}, {11184, 11199, 549, 549}, {10768, 10783, 292, 292},
    {8864, 8879, 626, 626}, {15488, 15519, 420, 420}, {8704, 8735, 608, 608},
    {23424, 23551, 220, 220}, {8896, 8911, 633, 633}, {9184, 9215, 619, 619},
    {9664, 9679, 525, 525}, {10928, 10943, 540, 540}, {9792, 9823, 637, 637},
    {10240, 10367, 655, 655}, {23552, 23679, 214, 214}, {15104, 15231, 413, 413},
    {9568, 9599, 634, 634}, {31136, 31167, 746, 746}, {9632, 9647, 653, 653},
    {22400, 22403, 240, 240}, {23040, 23167, 228, 228}, {15424, 15455, 417, 417},
    {13504, 13535, 466, 466}, {10856, 10871, 436, 436}, {9888, 9919, 640, 640},
    {8192, 8223, 520, 520}, {9056, 9087, 615, 615}, {10912, 10927, 539, 539},
    {9824, 9855, 374, 374}, {8480, 8511, 605, 605}, {14336, 14463, 286, 286},
    {10800, 10815, 376, 376}, {9920, 9951, 641, 641}, {15906, 15921, 255, 255},
    {11376, 11391, 424, 424}, {11376, 11391, 430, 431}, {22656, 22911, 234, 235},
    {1, 2175, 310, 316}, {2304, 7679, 310, 316}, {21567, 21630, 310, 316},
    {31168, 31199, 748, 748}, {10832, 10855, 434, 434}, {11555, 11555, 434, 434},
    {11600, 11600, 434, 434}, {10944, 10959, 541, 541}, {31488, 31615, 734, 734},
    {13312, 13439, 452, 452}, {10992, 11007, 543, 543}, {11328, 11343, 421, 421},
    {11360, 11375, 421, 421}, {10016, 10047, 645, 645}, {10080, 10111, 648, 648}
};

//
// The form in which the tables have a network. Without an MNC the entry stands
// for all networks of the country.
//
ULONG MakePlmn(ULONG mcc, ULONG mnc)
{
    CELL_ASSERT(mcc < 1000);
    CELL_ASSERT(mnc < 1000);
    return mnc | (mcc << 16);
}

//
// The key of a table: that of the operator if it exists, else the default one.
//
std::wstring GetTablePath(PCWSTR roamingTables, PCWSTR tableName, PCWSTR imsi)
{
    std::wstring subKey;

    if ((imsi != nullptr) && (*imsi != L'\0'))
    {
        HKEY key = nullptr;

        subKey = L"IMSISpecific\\";
        subKey.append(imsi);
        subKey.append(roamingTables);
        subKey.append(tableName);
        if (PersistentRegPathOpenKey(REG_ROOT_PATH_CELLULAR_SETTINGS, subKey.c_str(), 0, KEY_READ, &key) ==
            ERROR_SUCCESS)
        {
            RegCloseKey(key);
            return subKey;
        }
    }

    subKey.clear();
    subKey.append(L"IMSISpecific\\");
    subKey.append(L"Default");
    subKey.append(roamingTables);
    subKey.append(tableName);
    return subKey;
}
}

//
// CRoamingFilterBase
//

CRoamingFilterBase::CRoamingFilterBase(std::shared_ptr<CellManager::CSettings> settings) :
    m_imsi{}, m_enabled(false), m_settings(settings)
{
    m_registry = std::make_unique<StateSeparation>(REG_ROOT_PATH_CELLULAR_SETTINGS);
}

CRoamingFilterBase::~CRoamingFilterBase()
{
}

bool CRoamingFilterBase::HasImsi()
{
    return m_imsi[0] != L'\0';
}

bool CRoamingFilterBase::IsEnabled()
{
    CELL_ASSERT(HasImsi());
    return m_enabled;
}

//
// C3GPPRoamingFilter
//

void C3GPPRoamingFilter::Reinitialize(ULONG mcc, ULONG mnc, PCWSTR imsi)
{
    ULONG enabled = 0;

    m_targetImsi.clear();
    m_exceptions.clear();
    m_homePlmn.clear();
    StringCchCopyW(m_imsi, ARRAYSIZE(m_imsi), imsi);

    CellManager::CSettings::_GetMVRegistryDWORDwithSubkeyPath(
        imsi, L"\\General\\RoamingTables\\3GPPRoamingTables", L"Enabled", enabled);
    m_enabled = (enabled != 0);
    if (m_enabled)
    {
        PopulateTable(L"\\TargetImsi", m_targetImsi, imsi);
        PopulateTable(L"\\Exceptions", m_exceptions, imsi);
        PopulateTable(L"\\HomePLMN", m_homePlmn, imsi);

        //
        // The tables are for some SIM cards of the operator only.
        //
        m_enabled = (m_targetImsi.find(MakePlmn(mcc, mnc)) != m_targetImsi.end());
    }
}

HRESULT C3GPPRoamingFilter::GetRoamingClass(const RILREGSTATUSINFO *regStatusInfo, RILREGSTAT& regStatus)
{
    CELL_ASSERT(IsEnabled());

    if ((regStatusInfo == nullptr) || !(regStatusInfo->dwParams & RIL_PARAM_REGSI_REGSTATUS))
    {
        return E_INVALIDARG;
    }
    regStatus = IsRoaming(regStatusInfo) ? RIL_REGSTAT_ROAMING : RIL_REGSTAT_HOME;
    return S_OK;
}

bool C3GPPRoamingFilter::IsRoaming(const RILREGSTATUSINFO *regStatusInfo)
{
    const RILNETWORKCODE& networkCode = regStatusInfo->rncNetworkCode;

    if (!(networkCode.dwParams & RIL_PARAM_NETWORKCODE_MCC))
    {
        return true;
    }

    ULONG plmn = MakePlmn(networkCode.dwMCC, networkCode.dwMNC);
    if (m_exceptions.find(plmn) != m_exceptions.end())
    {
        return true;
    }
    if (m_homePlmn.find(plmn) != m_homePlmn.end())
    {
        return false;
    }

    //
    // The network is not in the tables: the modem knows, unless the whole
    // country is home.
    //
    return (m_homePlmn.find(MakePlmn(networkCode.dwMCC, 0)) == m_homePlmn.end()) &&
           (regStatusInfo->dwRegStatus == RIL_REGSTAT_ROAMING);
}

void C3GPPRoamingFilter::PopulateTable(PCWSTR tableName, std::unordered_set<ULONG>& table, PCWSTR imsi)
{
    std::wstring subKey = GetTablePath(L"\\General\\RoamingTables\\3GPPRoamingTables", tableName, imsi);
    WCHAR valueName[4] = {};

    for (ULONG i = 0; i < MaximumTableEntries; ++i)
    {
        std::wstring value;
        int mcc = 0;
        int mnc = 0;

        StringCchPrintfW(valueName, ARRAYSIZE(valueName), L"%03d", i);
        value.resize(10);

        //
        // The result is a Windows error code and those are positive, so a
        // missing value does not end the loop but adds the network 0.
        //
        if (m_registry->GetString(subKey.c_str(), valueName, value) < 0)
        {
            break;
        }
        swscanf_s(value.c_str(), L"%3d,%d", &mcc, &mnc);
        table.insert(MakePlmn(mcc, mnc));
    }
}

//
// C3GPP2RoamingFilter
//

C3GPP2RoamingFilter::C3GPP2RoamingFilter(std::shared_ptr<CellManager::CSettings> settings) :
    CRoamingFilterBase(settings), m_microsoftTableCount(0), m_oemTableCount(0)
{
    SIDMCCMapping *table = nullptr;

    PopulateSIDMCCMappingExceptionTable(REG_ROOT_PATH_SIDMCC_EXCEPTIONS_MICROSOFT, table, m_microsoftTableCount);
    m_microsoftTable.reset(table);
    EventWriteCRoamingFilter_3GPP2SIDMCCOEMMappingTable(L"Microsoft", m_microsoftTableCount);

    PopulateSIDMCCMappingExceptionTable(REG_ROOT_PATH_SIDMCC_EXCEPTIONS_OEM, table, m_oemTableCount);
    m_oemTable.reset(table);
    EventWriteCRoamingFilter_3GPP2SIDMCCOEMMappingTable(L"OEM", m_oemTableCount);
}

void C3GPP2RoamingFilter::Reinitialize(ULONG mcc, ULONG mnc, PCWSTR imsi)
{
    ULONG enabled = 0;

    UNREFERENCED_PARAMETER(mcc);
    UNREFERENCED_PARAMETER(mnc);

    StringCchCopyW(m_imsi, ARRAYSIZE(m_imsi), imsi);
    m_home.clear();
    m_roaming.clear();

    CellManager::CSettings::_GetMVRegistryDWORDwithSubkeyPath(
        imsi, L"\\General\\RoamingTables\\3GPP2RoamingTables", L"Enabled", enabled);
    m_enabled = (enabled != 0);
    if (m_enabled)
    {
        PopulateTable(L"\\Home", m_home, imsi);
        PopulateTable(L"\\Roaming", m_roaming, imsi);
    }
}

HRESULT C3GPP2RoamingFilter::GetRoamingClass(const RILREGSTATUSINFO *regStatusInfo, RILREGSTAT& regStatus)
{
    const RILNETWORKCODE& networkCode = regStatusInfo->rncNetworkCode;

    if (!(networkCode.dwParams & RIL_PARAM_NETWORKCODE_RI))
    {
        regStatus = regStatusInfo->dwRegStatus;
        return S_OK;
    }
    if (m_home.find(networkCode.dwRI) != m_home.end())
    {
        regStatus = RIL_REGSTAT_HOME;
        return S_OK;
    }
    if (m_roaming.find(networkCode.dwRI) != m_roaming.end())
    {
        regStatus = RIL_REGSTAT_ROAMING;
        return S_OK;
    }
    return E_FAIL;
}

void C3GPP2RoamingFilter::PopulateSIDMCCMappingExceptionTable(
    _REG_ROOT_PATH rootPath, SIDMCCMapping *&table, ULONG& count)
{
    HKEY key = nullptr;
    DWORD subKeyCount = 0;

    table = nullptr;
    count = 0;

    HRESULT hr = HRESULT_FROM_WIN32(PersistentRegPathOpenKey(rootPath, nullptr, 0, KEY_QUERY_VALUE, &key));
    if (FAILED(hr))
    {
        return;
    }

    //
    // From here on the results are Windows error codes, which are never
    // negative: a value that is missing counts as 0.
    //
    LSTATUS error = RegQueryInfoKeyW(
        key, nullptr, nullptr, nullptr, &subKeyCount, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
    RegCloseKey(key);
    if (error < 0)
    {
        return;
    }

    table = new SIDMCCMapping[subKeyCount];
    for (ULONG i = 0; i < subKeyCount; ++i)
    {
        SIDMCCMapping mapping = {};
        std::wstring subKey;

        subKey.append(L"\\");
        subKey.append(L"Conflict");
        subKey.append(std::to_wstring(i));

        if (((LSTATUS)PersistentRegPathGetDWORD(rootPath, subKey.c_str(), L"SIDLowRange", &mapping.sidLowRange) >= 0) &&
            ((LSTATUS)PersistentRegPathGetDWORD(rootPath, subKey.c_str(), L"SIDHighRange", &mapping.sidHighRange) >= 0) &&
            ((LSTATUS)PersistentRegPathGetDWORD(rootPath, subKey.c_str(), L"MCCLowRange", &mapping.mccLowRange) >= 0) &&
            ((LSTATUS)PersistentRegPathGetDWORD(rootPath, subKey.c_str(), L"MCCHighRange", &mapping.mccHighRange) >= 0))
        {
            table[count] = mapping;
            ++count;
        }
    }
}

void C3GPP2RoamingFilter::PopulateTable(PCWSTR tableName, std::unordered_set<ULONG>& table, PCWSTR imsi)
{
    std::wstring subKey = GetTablePath(L"\\General\\RoamingTables\\3GPP2RoamingTables", tableName, imsi);
    WCHAR valueName[4] = {};

    for (ULONG i = 0; i < MaximumTableEntries; ++i)
    {
        ULONG roamingIndicator = 0;

        StringCchPrintfW(valueName, ARRAYSIZE(valueName), L"%03d", i);

        //
        // As in the other filter, a missing value adds 0.
        //
        if (m_registry->GetDWORD(subKey.c_str(), valueName, &roamingIndicator) < 0)
        {
            break;
        }
        table.insert(roamingIndicator);
    }
}

bool C3GPP2RoamingFilter::MapSidToMcc(ULONG sid, ULONG *mcc)
{
    return MapSidToMccInTable(sid, m_oemTable.get(), m_oemTableCount, mcc) ||
           MapSidToMccInTable(sid, m_microsoftTable.get(), m_microsoftTableCount, mcc) ||
           MapSidToMccInTable(sid, DefaultSidMccTable, ARRAYSIZE(DefaultSidMccTable), mcc);
}

bool C3GPP2RoamingFilter::MapSidToMccInTable(ULONG sid, const SIDMCCMapping *table, ULONG count, ULONG *mcc)
{
    //
    // The last entry that fits wins.
    //
    while (count != 0)
    {
        const SIDMCCMapping& mapping = table[--count];

        if ((mapping.sidLowRange <= sid) && (sid <= mapping.sidHighRange))
        {
            //
            // An MCC that is possible for this network stays.
            //
            if ((mapping.mccLowRange > *mcc) || (mapping.mccHighRange < *mcc) || (*mcc == 0))
            {
                *mcc = mapping.mccLowRange;
            }
            return true;
        }
    }
    return false;
}

//
// CRoamingFilter
//

CRoamingFilter::CRoamingFilter(std::shared_ptr<CellManager::CSettings> settings) :
    CRoamingFilterBase(settings)
{
    m_3gppFilter = std::make_unique<C3GPPRoamingFilter>(settings);
    m_3gpp2Filter = std::make_unique<C3GPP2RoamingFilter>(settings);
}

CRoamingFilter::~CRoamingFilter()
{
}

void CRoamingFilter::Reinitialize(ULONG mcc, ULONG mnc, PCWSTR imsi)
{
    StringCchCopyW(m_imsi, ARRAYSIZE(m_imsi), imsi);
    m_3gppFilter->Reinitialize(mcc, mnc, imsi);
    m_3gpp2Filter->Reinitialize(mcc, mnc, imsi);
}

bool CRoamingFilter::IsEnabled()
{
    CELL_ASSERT(HasImsi());
    return m_3gppFilter->IsEnabled() || m_3gpp2Filter->IsEnabled();
}

HRESULT CRoamingFilter::GetRoamingClass(const RILREGSTATUSINFO *regStatusInfo, RILREGSTAT& regStatus)
{
    ULONG systemType = RIL_SYSTEMTYPE_NONE;

    if ((regStatusInfo->dwParams & RIL_PARAM_REGSI_ACCESSTECHNOLOGY) &&
        (regStatusInfo->ratAccessTechnology.dwParams & RIL_PARAM_ACCTECH_SYSTEMTYPE))
    {
        systemType = regStatusInfo->ratAccessTechnology.dwSystemType;
    }

    if ((systemType & RIL_SYSTEMTYPE_3GPP) && m_3gppFilter->IsEnabled())
    {
        return m_3gppFilter->GetRoamingClass(regStatusInfo, regStatus);
    }
    if ((systemType & RIL_SYSTEMTYPE_CDMA) && m_3gpp2Filter->IsEnabled())
    {
        return m_3gpp2Filter->GetRoamingClass(regStatusInfo, regStatus);
    }
    return E_UNEXPECTED;
}

void CRoamingFilter::MapSidtoMccFor3GPP2(RILREGSTATUSINFO& regStatusInfo)
{
    RILNETWORKCODE& networkCode = regStatusInfo.rncNetworkCode;

    //
    // Without exceptions in the registry no table is used, not even the
    // built-in one.
    //
    if ((m_3gpp2Filter->m_microsoftTableCount == 0) && (m_3gpp2Filter->m_oemTableCount == 0))
    {
        return;
    }

    CELL_ASSERT(networkCode.dwParams & RIL_PARAM_NETWORKCODE_SID);
    if (m_3gpp2Filter->MapSidToMccInTable(
            networkCode.dwSID, m_3gpp2Filter->m_oemTable.get(), m_3gpp2Filter->m_oemTableCount, &networkCode.dwMCC) ||
        m_3gpp2Filter->MapSidToMccInTable(
            networkCode.dwSID,
            m_3gpp2Filter->m_microsoftTable.get(),
            m_3gpp2Filter->m_microsoftTableCount,
            &networkCode.dwMCC) ||
        m_3gpp2Filter->MapSidToMccInTable(
            networkCode.dwSID, DefaultSidMccTable, ARRAYSIZE(DefaultSidMccTable), &networkCode.dwMCC))
    {
        networkCode.dwParams |= RIL_PARAM_NETWORKCODE_MCC;
    }
}
