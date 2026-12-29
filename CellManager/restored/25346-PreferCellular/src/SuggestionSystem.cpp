/*++

Module Name:

    SuggestionSystem.cpp

Abstract:

    The service's side of the suggestion: finds the connected SIMs and starts this program again as the signed-in user.

Environment:

    User mode, ARM64. LocalSystem

--*/

#include "Suggestion.h"
#include <mbnapi.h>
#include <userenv.h>
#include <wrl/client.h>
#include <wtsapi32.h>

using Microsoft::WRL::ComPtr;

namespace
{
const DWORD SuggestLimit = 60000;

struct Apartment
{
    HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    ~Apartment()
    {
        if (SUCCEEDED(result))
        {
            CoUninitialize();
        }
    }
};

std::wstring Take(BSTR text)
{
    std::wstring taken(text != nullptr ? text : L"");
    SysFreeString(text);
    return taken;
}

bool ReadConnection(IMbnInterface *device, CellularConnection *found)
{
    ComPtr<IMbnConnection> connection;
    if (FAILED(device->GetConnection(&connection)))
    {
        return false;
    }
    MBN_ACTIVATION_STATE state = MBN_ACTIVATION_STATE_NONE;
    BSTR profile = nullptr;
    const HRESULT result = connection->GetConnectionState(&state, &profile);
    SysFreeString(profile);
    if (FAILED(result) || (state != MBN_ACTIVATION_STATE_ACTIVATED))
    {
        return false;
    }

    BSTR id = nullptr;
    if (FAILED(device->get_InterfaceID(&id)) || FAILED(CLSIDFromString(Take(id).c_str(), &found->interfaceId)))
    {
        return false;
    }

    ComPtr<IMbnSubscriberInformation> subscriber;
    BSTR number = nullptr;
    if (FAILED(device->GetSubscriberInformation(&subscriber)) || FAILED(subscriber->get_SubscriberID(&number)))
    {
        return false;
    }
    found->subscriber = Take(number);

    MBN_PROVIDER provider = {};
    if (FAILED(device->GetHomeProvider(&provider)))
    {
        return false;
    }
    found->provider = Take(provider.providerID);
    SysFreeString(provider.providerName);
    return true;
}

HANDLE SignedInUser()
{
    HANDLE token = nullptr;
    WTS_SESSION_INFOW *sessions = nullptr;
    DWORD count = 0;
    if (!WTSEnumerateSessionsW(WTS_CURRENT_SERVER_HANDLE, 0, 1, &sessions, &count))
    {
        return nullptr;
    }
    for (DWORD i = 0; (i < count) && (token == nullptr); i++)
    {
        if ((sessions[i].State == WTSActive) && !WTSQueryUserToken(sessions[i].SessionId, &token))
        {
            token = nullptr;
        }
    }
    WTSFreeMemory(sessions);
    return token;
}
}

std::vector<CellularConnection> SuggestionSystem::Connections()
{
    std::vector<CellularConnection> found;
    Apartment apartment;
    ComPtr<IMbnInterfaceManager> manager;
    SAFEARRAY *devices = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MbnInterfaceManager), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&manager))) ||
        FAILED(manager->GetInterfaces(&devices)) || (devices == nullptr))
    {
        return found;
    }

    LONG first = 0;
    LONG last = -1;
    SafeArrayGetLBound(devices, 1, &first);
    SafeArrayGetUBound(devices, 1, &last);
    for (LONG i = first; i <= last; i++)
    {
        ComPtr<IUnknown> item;
        ComPtr<IMbnInterface> device;
        CellularConnection connection = {};
        if (SUCCEEDED(SafeArrayGetElement(devices, &i, item.GetAddressOf())) && (item != nullptr) &&
            SUCCEEDED(item.As(&device)) && ReadConnection(device.Get(), &connection))
        {
            found.push_back(connection);
        }
    }
    SafeArrayDestroy(devices);
    return found;
}

bool SuggestionSystem::Suggest(const CellularConnection &connection)
{
    HANDLE user = SignedInUser();
    if (user == nullptr)
    {
        return false;
    }

    WCHAR program[MAX_PATH];
    WCHAR id[39];
    const DWORD length = GetModuleFileNameW(nullptr, program, ARRAYSIZE(program));
    StringFromGUID2(connection.interfaceId, id, ARRAYSIZE(id));

    bool looked = false;
    void *environment = nullptr;
    if ((length != 0) && (length < ARRAYSIZE(program)) && CreateEnvironmentBlock(&environment, user, FALSE))
    {
        std::wstring command =
            std::wstring(L"\"") + program + L"\" " + SuggestSwitch + L" " + id + L" \"" + connection.provider + L"\"";
        WCHAR desktop[] = L"winsta0\\default";
        STARTUPINFOW startup = {sizeof(startup)};
        startup.lpDesktop = desktop;
        PROCESS_INFORMATION process = {};
        if (CreateProcessAsUserW(user, program, &command[0], nullptr, nullptr, FALSE,
                                 CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, environment, nullptr, &startup, &process))
        {
            const HANDLE events[] = {process.hProcess, m_stop};
            DWORD code = ERROR_TIMEOUT;
            if (WaitForMultipleObjects(ARRAYSIZE(events), events, FALSE, SuggestLimit) == WAIT_OBJECT_0)
            {
                GetExitCodeProcess(process.hProcess, &code);
            }
            else
            {
                TerminateProcess(process.hProcess, code);
            }
            looked = (code == ERROR_SUCCESS);
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
        }
        DestroyEnvironmentBlock(environment);
    }
    CloseHandle(user);
    return looked;
}
