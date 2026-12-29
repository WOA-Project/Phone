/*++

Module Name:

    RoamingFilter.h

Abstract:

    Tells home from roaming networks with the tables of the operator.

--*/

#pragma once

#include <unordered_set>
#include "Settings.h"

//
// Networks with a SID in the range are in a country with an MCC in the range.
//
struct SIDMCCMapping
{
    ULONG sidLowRange;
    ULONG sidHighRange;
    ULONG mccLowRange;
    ULONG mccHighRange;
};

class CRoamingFilterBase
{
public:
    explicit CRoamingFilterBase(std::shared_ptr<CellManager::CSettings> settings);
    virtual ~CRoamingFilterBase();

    virtual bool HasImsi();
    virtual bool IsEnabled();
    virtual HRESULT GetRoamingClass(const RILREGSTATUSINFO *regStatusInfo, RILREGSTAT& regStatus) = 0;
    virtual void Reinitialize(ULONG mcc, ULONG mnc, PCWSTR imsi) = 0;

protected:
    WCHAR m_imsi[16];                                       // 0x08
    bool m_enabled;                                         // 0x28
    std::shared_ptr<CellManager::CSettings> m_settings;     // 0x30
    std::unique_ptr<StateSeparation> m_registry;            // 0x40
};

class C3GPPRoamingFilter : public CRoamingFilterBase
{
public:
    explicit C3GPPRoamingFilter(std::shared_ptr<CellManager::CSettings> settings) :
        CRoamingFilterBase(settings)
    {
    }

    HRESULT GetRoamingClass(const RILREGSTATUSINFO *regStatusInfo, RILREGSTAT& regStatus) override;
    void Reinitialize(ULONG mcc, ULONG mnc, PCWSTR imsi) override;

private:
    bool IsRoaming(const RILREGSTATUSINFO *regStatusInfo);
    void PopulateTable(PCWSTR tableName, std::unordered_set<ULONG>& table, PCWSTR imsi);

    std::unordered_set<ULONG> m_targetImsi;                 // 0x48
    std::unordered_set<ULONG> m_exceptions;                 // 0x88
    std::unordered_set<ULONG> m_homePlmn;                   // 0xC8
};

class C3GPP2RoamingFilter : public CRoamingFilterBase
{
public:
    explicit C3GPP2RoamingFilter(std::shared_ptr<CellManager::CSettings> settings);

    HRESULT GetRoamingClass(const RILREGSTATUSINFO *regStatusInfo, RILREGSTAT& regStatus) override;
    void Reinitialize(ULONG mcc, ULONG mnc, PCWSTR imsi) override;

    //
    // The country of a CDMA network: first the tables of the registry, then ours.
    //
    bool MapSidToMcc(ULONG sid, ULONG *mcc);

private:
    friend class CRoamingFilter;

    void PopulateSIDMCCMappingExceptionTable(_REG_ROOT_PATH rootPath, SIDMCCMapping *&table, ULONG& count);
    void PopulateTable(PCWSTR tableName, std::unordered_set<ULONG>& table, PCWSTR imsi);
    bool MapSidToMccInTable(ULONG sid, const SIDMCCMapping *table, ULONG count, ULONG *mcc);

    std::unordered_set<ULONG> m_roaming;                    // 0x48
    std::unordered_set<ULONG> m_home;                       // 0x88
    std::unique_ptr<SIDMCCMapping[]> m_oemTable;            // 0xC8
    std::unique_ptr<SIDMCCMapping[]> m_microsoftTable;      // 0xD0
    ULONG m_microsoftTableCount;                            // 0xD8
    ULONG m_oemTableCount;                                  // 0xDC
};

class CRoamingFilter : public CRoamingFilterBase
{
public:
    explicit CRoamingFilter(std::shared_ptr<CellManager::CSettings> settings);
    ~CRoamingFilter() override;

    bool IsEnabled() override;
    HRESULT GetRoamingClass(const RILREGSTATUSINFO *regStatusInfo, RILREGSTAT& regStatus) override;
    void Reinitialize(ULONG mcc, ULONG mnc, PCWSTR imsi) override;

    //
    // Adds the MCC of the country to the network code of a CDMA network.
    //
    void MapSidtoMccFor3GPP2(RILREGSTATUSINFO& regStatusInfo);

private:
    std::unique_ptr<C3GPPRoamingFilter> m_3gppFilter;       // 0x48
    std::unique_ptr<C3GPP2RoamingFilter> m_3gpp2Filter;     // 0x50
    std::shared_ptr<CellManager::CSettings> m_unused;       // 0x58, never set
};
