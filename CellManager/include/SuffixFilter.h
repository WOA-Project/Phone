/*++

Module Name:

    SuffixFilter.h

Abstract:

    Adds the endings the operator wants to the names of networks, by the
    technology in use.

--*/

#pragma once

struct NetworkSuffixContext
{
    ULONG systemType;       // 0x00
    WCHAR suffix[32];       // 0x04
    size_t suffixLength;    // 0x48
};

class CSuffixFilter
{
public:
    explicit CSuffixFilter(PCWSTR imsi)
    {
        InitializeNetworkSuffixes(imsi);
    }

    void Reinitialize(PCWSTR imsi)
    {
        m_suffixes.clear();
        InitializeNetworkSuffixes(imsi);
    }

    bool HasNetworkSuffixes() const { return !m_suffixes.empty(); }

    void ApplyNetworkSuffix(RILREGSTATUSINFO *regStatusInfo, ULONG count);

private:
    void InitializeNetworkSuffixes(PCWSTR imsi);

    std::vector<std::shared_ptr<NetworkSuffixContext>> m_suffixes;  // 0x00
};
