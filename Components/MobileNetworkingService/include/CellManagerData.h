/*++

Module Name:

    CellManagerData.h

Abstract:

    What the source files of CellManager share.

Environment:

    User mode service

--*/

#pragma once

#include "CellManager.h"
#include <iostream>
#include <string>

//
// Where the service keeps names and choices
//
const WCHAR SettingsKey[] =
    L"SYSTEM\\CurrentControlSet\\Services\\MobileNetworkingService\\Parameters";

inline std::wstring
ExecutorValue(const WCHAR *name,
              DWORD executor)
{
    return name + std::to_wstring(executor);
}

inline HRESULT
SaveSetting(const std::wstring &name,
            DWORD type,
            const void *data,
            DWORD size)
{
    return HRESULT_FROM_WIN32(
        RegSetKeyValueW(HKEY_LOCAL_MACHINE, SettingsKey, name.c_str(), type, data, size));
}

/*++

Routine Description:

    Sends a request to the modem and waits for its answer

--*/

template <typename Call>
BOOL
CellManager::Request(const char *name,
                     std::vector<BYTE> *data,
                     Call call,
                     std::chrono::seconds timeout)
{
    if (m_ril == NULL)
    {
        return FALSE;
    }

    ULONG_PTR id;

    {
        std::lock_guard<std::mutex> lock(m_lock);
        id = ++m_lastRequest;
        m_replies[id];
    }

    const HRESULT hr = call(reinterpret_cast<LPVOID>(id));

    std::unique_lock<std::mutex> lock(m_lock);
    BOOL result = FALSE;

    if (SUCCEEDED(hr))
    {
        const auto end = std::chrono::steady_clock::now() + timeout;

        while (!m_changed.wait_for(lock, std::chrono::milliseconds(250),
                                   [&] { return m_replies[id].done || m_exit; }) &&
               std::chrono::steady_clock::now() < end &&
               (m_stop == NULL || WaitForSingleObject(m_stop, 0) != WAIT_OBJECT_0))
        {
        }

        Reply &reply = m_replies[id];
        result = reply.done && reply.code == RIL_RESULT_OK;

        if (!result)
        {
            std::cout << "CellManager: " << name
                      << (reply.done ? " failed with " : " got no answer ") << std::hex
                      << reply.code;

            if (reply.done && reply.data.size() >= sizeof(DWORD))
            {
                std::cout << ", error " << *reinterpret_cast<const DWORD *>(reply.data.data());
            }

            std::cout << std::dec << std::endl;
        }

        if (result && data != nullptr)
        {
            *data = std::move(reply.data);
        }
    }

    else
    {
        std::cout << "CellManager: " << name << " was not sent, " << std::hex << hr << std::dec
                  << std::endl;
    }

    m_replies.erase(id);
    return result;
}
