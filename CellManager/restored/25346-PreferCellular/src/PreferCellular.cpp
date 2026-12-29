/*++

Module Name:

    PreferCellular.cpp

Abstract:

    Prefer cellular over Wi-Fi: when the connection manager is told what.

--*/

#include <winsock2.h>
#include <ws2ipdef.h>
#include "PreferCellular.h"
#include <wcmapi.h>
#include <initializer_list>

DWORD PreferCellular::Tell(ManualNetworkQuality quality)
{
    DWORD result = ERROR_SUCCESS;
    for (const WORD family : {static_cast<WORD>(AF_INET), static_cast<WORD>(AF_INET6)})
    {
        const DWORD error = m_manager.SetQuality({wcm_media_wlan, family, 0, quality});
        if (result == ERROR_SUCCESS)
        {
            result = error;
        }
    }
    return result;
}

DWORD PreferCellular::Apply(bool preferred)
{
    if (preferred)
    {
        m_bad = true;
        const DWORD error = Tell(BadQuality);
        m_told = (error == ERROR_SUCCESS);
        return error;
    }

    //
    // Once at the start as well: this service may have ended without taking it back
    //
    if (m_told && !m_bad)
    {
        return ERROR_SUCCESS;
    }

    const DWORD error = Tell(GoodQuality);
    m_told = (error == ERROR_SUCCESS);
    m_bad = m_bad && !m_told;
    return error;
}

void PreferCellular::Withdraw()
{
    if (m_bad)
    {
        Apply(false);
    }
}
