/*++

Module Name:

    Manager.h

Abstract:

    The connection manager of Windows.

--*/

#pragma once

#include "PreferCellular.h"

class ConnectionManager : public IConnectionManager
{
public:
    ConnectionManager();

    DWORD SetQuality(const ManualNetworkQualityData &data) override;

    //
    // Whether this Windows knows the setting itself (28020 does; an update of an older one may)
    //
    static bool KnowsPreferCellular();

private:
    using OpenHandle = DWORD(WINAPI *)(DWORD version, void *reserved, DWORD *negotiated, HANDLE *handle);
    using CloseHandle = DWORD(WINAPI *)(HANDLE handle, void *reserved);
    using SetParameter = DWORD(WINAPI *)(HANDLE handle, const GUID *networkInterface, PCWSTR profile, DWORD parameter,
                                         void *reserved, DWORD size, const void *data);

    OpenHandle m_open = nullptr;
    CloseHandle m_close = nullptr;
    SetParameter m_set = nullptr;
};
