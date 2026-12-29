/*++

Module Name:

    WinHttpConnection.h

Abstract:

    The proxy of a connection, for a winhttp.h from before the SDK declared it.

--*/

#pragma once

#ifndef WINHTTP_CONNECTION_PROXY_INFO_CURRENT_VERSION
#define WINHTTP_CONNECTION_PROXY_INFO_CURRENT_VERSION 1

typedef enum _WINHTTP_CONNECTION_PROXY_TYPE
{
    WINHTTP_CONNECTION_PROXY_TYPE_NULL = 0,
    WINHTTP_CONNECTION_PROXY_TYPE_HTTP = 1,
    WINHTTP_CONNECTION_PROXY_TYPE_SOCKS = 2
} WINHTTP_CONNECTION_PROXY_TYPE;

typedef enum _WINHTTP_CONNECTION_PROXY_INFO_SWITCH
{
    WINHTTP_CONNECTION_PROXY_INFO_SWITCH_CONFIG = 0,
    WINHTTP_CONNECTION_PROXY_INFO_SWITCH_SCRIPT,
    WINHTTP_CONNECTION_PROXY_INFO_SWITCH_WPAD
} WINHTTP_CONNECTION_PROXY_INFO_SWITCH;

#pragma warning(push)
#pragma warning(disable : 4201) // union without a name
typedef struct _WINHTTP_CONNECTION_PROXY_INFO
{
    DWORD Version;
    WCHAR *pwszFriendlyName;
    DWORD Flags;
    WINHTTP_CONNECTION_PROXY_INFO_SWITCH Switch;

    union
    {
        struct
        {
            WCHAR *pwszServer;
            WCHAR *pwszUsername;
            WCHAR *pwszPassword;
            WCHAR *pwszException;
            WCHAR *pwszExtraInfo;
            WORD Port;
        } Config;

        struct
        {
            WCHAR *pwszScript;
            WCHAR *pwszUsername;
            WCHAR *pwszPassword;
        } Script;
    };
} WINHTTP_CONNECTION_PROXY_INFO;
#pragma warning(pop)

extern "C" DWORD WINAPI WinHttpConnectionSetProxyInfo(
    PCWSTR pwszConnectionName, WINHTTP_CONNECTION_PROXY_TYPE Type, const WINHTTP_CONNECTION_PROXY_INFO *pProxyInfo);
#endif
