/*++

Module Name:

    SessionSignal.cpp

Abstract:

    The events through which services ask for something in the session of the user.

Environment:

    User mode, ARM64

--*/

#include <windows.h>
#include <sddl.h>
#include <string>
#include "SessionSignal.h"
#pragma comment(lib, "advapi32.lib")

/*++

Routine Description:

    For the user, and for LocalService to set. The number is the session, so the
    service finds the one at the display. Null if somebody else has it.

--*/

HANDLE
CreateSessionSignal(const wchar_t *name)
{
    HANDLE token;
    BYTE user[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
    DWORD size, session;
    LPWSTR sid = nullptr;
    if (!ProcessIdToSessionId(GetCurrentProcessId(), &session) ||
        !OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
    {
        return nullptr;
    }
    const bool known = GetTokenInformation(token, TokenUser, user, sizeof(user), &size) &&
                       ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER *>(user)->User.Sid, &sid);
    CloseHandle(token);
    if (!known)
    {
        return nullptr;
    }
    const std::wstring rights = std::wstring(L"D:P(A;;GA;;;") + sid +
                                L")(A;;0x100002;;;LS)"; // SYNCHRONIZE, EVENT_MODIFY_STATE
    LocalFree(sid);
    SECURITY_ATTRIBUTES security = {sizeof(security)};
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            rights.c_str(), SDDL_REVISION_1, &security.lpSecurityDescriptor, nullptr))
    {
        return nullptr;
    }
    HANDLE signal = CreateEventW(&security, FALSE, FALSE,
                                 (name + std::to_wstring(session)).c_str());
    const bool own = signal && GetLastError() != ERROR_ALREADY_EXISTS;
    LocalFree(security.lpSecurityDescriptor);
    if (signal && !own)
    {
        CloseHandle(signal);
    }
    return own ? signal : nullptr;
}
