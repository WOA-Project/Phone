/*++

Module Name:

    DiagnoseCommand.cpp

Abstract:

    Finds out why a mobile broadband interface is not connected, and repairs it if possible. The class in WWanHC.dll does
    the work, this shows what it says.

    Recovered from WwanCmdDiagnose of wwancfg.dll, build 22631. Differences:
      - a call that failed was made up to three times, because a macro repeated it. Here it is made once.
      - what the class returns is freed.

Environment:

    User mode, ARM64. In netsh.exe

--*/

#include <winsock2.h>
#include "DiagnoseCommand.h"
#include "DiagnosisText.h"
#include "Texts.h"
#include <iphlpapi.h>
#include <ndattrib.h>
#include <ndhelper.h>
#include <netsh.h>
#include <vector>
#include <wrl/client.h>
#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "netsh.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")

using Microsoft::WRL::ComPtr;

//
// The SDK does not declare these.
//
struct WWAN_INTERFACE_INFO
{
    GUID InterfaceId;
    BYTE Rest[572];
};
static_assert(sizeof(WWAN_INTERFACE_INFO) == 588, "WWAN_INTERFACE_INFO");

struct WWAN_INTERFACE_INFO_LIST
{
    DWORD Count;
    WWAN_INTERFACE_INFO Interfaces[1];
};

struct WWAN_INTERFACE_STATE_DATA
{
    DWORD Unknown;
    DWORD State;
};

extern "C"
{
DWORD WINAPI WwanOpenHandle(DWORD clientVersion, void *reserved, DWORD *negotiatedVersion, HANDLE *client);
DWORD WINAPI WwanCloseHandle(HANDLE client, void *reserved);
VOID WINAPI WwanFreeMemory(void *memory);
DWORD WINAPI WwanEnumerateInterfaces(HANDLE client, const DWORD *filter, WWAN_INTERFACE_INFO_LIST **list);
DWORD WINAPI WwanQueryInterface(HANDLE client, const GUID *interfaceId, DWORD opcode, void *reserved, DWORD *dataSize,
                                void **data, DWORD *requestId, DWORD *reasonCode);
DWORD WINAPI MatchTagsInCmdLine(HANDLE module, PWSTR *arguments, DWORD current, DWORD count, TAG_TYPE *tags,
                                DWORD tagCount, DWORD *tagTypes);
}

namespace
{
// {84A3A6BF-F1D8-496E-9F05-D3DE70973152}, "WWan Helper Class"
const CLSID CLSID_WwanHelper = {0x84a3a6bf, 0xf1d8, 0x496e, {0x9f, 0x05, 0xd3, 0xde, 0x70, 0x97, 0x31, 0x52}};
// {C0B35746-EBF5-11D8-BBE9-505054503030}
const IID IID_DiagHelper = {0xc0b35746, 0xebf5, 0x11d8, {0xbb, 0xe9, 0x50, 0x50, 0x54, 0x50, 0x30, 0x30}};

const DWORD WwanApiVersion = 1;
const DWORD WwanInterfaceFilter = 3;
const DWORD WwanOpcodeInterfaceState = 3;
const DWORD WwanStateConnected = 9;

template <typename... Arguments>
void Show(DWORD text, Arguments... arguments)
{
    PrintMessageFromModule(g_module, text, arguments...);
}

void ShowServiceError(DWORD error, DWORD otherText)
{
    if (error == ERROR_SERVICE_NOT_ACTIVE)
    {
        Show(TEXT_SERVICE_NOT_RUNNING);
    }
    else
    {
        Show(otherText, error);
    }
}

class WwanClient
{
public:
    ~WwanClient()
    {
        if (m_handle != nullptr)
        {
            WwanCloseHandle(m_handle, nullptr);
        }
    }

    DWORD Open()
    {
        DWORD version;
        const DWORD error = WwanOpenHandle(WwanApiVersion, nullptr, &version, &m_handle);
        if (error != ERROR_SUCCESS)
        {
            m_handle = nullptr;
            ShowServiceError(error, TEXT_SERVICE_ERROR);
        }
        return error;
    }

    HANDLE Get() const { return m_handle; }

private:
    HANDLE m_handle = nullptr;
};

class ComApartment
{
public:
    ComApartment() : m_result(CoInitializeEx(nullptr, COINIT_MULTITHREADED)) {}
    ~ComApartment()
    {
        if (SUCCEEDED(m_result))
        {
            CoUninitialize();
        }
    }
    bool IsUsable() const { return SUCCEEDED(m_result) || (m_result == RPC_E_CHANGED_MODE); }

private:
    const HRESULT m_result;
};

DWORD ErrorOf(HRESULT hr)
{
    if (SUCCEEDED(hr))
    {
        return ERROR_SUCCESS;
    }
    return (HRESULT_FACILITY(hr) == FACILITY_WIN32) ? HRESULT_CODE(hr) : static_cast<DWORD>(hr);
}

//
// Interface name
//

bool ParseInterfaceName(PWSTR *arguments, DWORD count, PCWSTR& name)
{
    if (count != 1)
    {
        return false;
    }
    if (wcschr(arguments[0], L'=') != nullptr)
    {
        TAG_TYPE tag = {L"interface", NS_REQ_ZERO, FALSE};
        DWORD index = 0;
        //
        // Takes the "interface=" away from the argument.
        //
        if ((MatchTagsInCmdLine(nullptr, arguments, 0, 1, &tag, 1, &index) != NO_ERROR) || (index != 0))
        {
            return false;
        }
    }
    name = arguments[0];
    return true;
}

bool IsMatch(PCWSTR pattern, PCWSTR text)
{
    switch (*pattern)
    {
    case L'\0':
        return *text == L'\0';
    case L'*':
        return IsMatch(pattern + 1, text) || ((*text != L'\0') && IsMatch(pattern, text + 1));
    case L'?':
        return (*text != L'\0') && IsMatch(pattern + 1, text + 1);
    default:
        return (toupper(*pattern) == toupper(*text)) && IsMatch(pattern + 1, text + 1);
    }
}

DWORD GetAdapters(std::vector<BYTE>& buffer)
{
    ULONG size = 0;
    DWORD error;
    do
    {
        buffer.resize(size);
        error = GetAdaptersAddresses(
            AF_UNSPEC,
            GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_INCLUDE_WINS_INFO | GAA_FLAG_INCLUDE_GATEWAYS, nullptr,
            buffer.empty() ? nullptr : reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data()), &size);
    } while (error == ERROR_BUFFER_OVERFLOW);
    return error;
}

PCWSTR FindFriendlyName(const std::vector<BYTE>& adapters, const GUID& interfaceId)
{
    const IP_ADAPTER_ADDRESSES *adapter =
        adapters.empty() ? nullptr : reinterpret_cast<const IP_ADAPTER_ADDRESSES *>(adapters.data());
    for (; adapter != nullptr; adapter = adapter->Next)
    {
        WCHAR text[256];
        GUID id;
        if ((MultiByteToWideChar(CP_ACP, 0, adapter->AdapterName, -1, text, ARRAYSIZE(text)) != 0) &&
            SUCCEEDED(CLSIDFromString(text, &id)) && (id == interfaceId))
        {
            return adapter->FriendlyName;
        }
    }
    return nullptr;
}

DWORD SelectInterface(HANDLE client, PCWSTR name, GUID& interfaceId)
{
    if (IsMatch(L"ALL", name))
    {
        interfaceId = GUID_NULL;
        return ERROR_SUCCESS;
    }

    std::vector<BYTE> adapters;
    DWORD error = GetAdapters(adapters);
    if (error != ERROR_SUCCESS)
    {
        Show(TEXT_ADAPTERS_NOT_ENUMERATED);
        return error;
    }
    WWAN_INTERFACE_INFO_LIST *list = nullptr;
    error = WwanEnumerateInterfaces(client, &WwanInterfaceFilter, &list);
    if (error != ERROR_SUCCESS)
    {
        ShowServiceError(error, TEXT_INTERFACES_NOT_ENUMERATED);
        return error;
    }

    error = ERROR_NOT_FOUND;
    for (DWORD i = 0; i < list->Count; i++)
    {
        const PCWSTR friendlyName = FindFriendlyName(adapters, list->Interfaces[i].InterfaceId);
        if ((friendlyName != nullptr) && IsMatch(name, friendlyName))
        {
            interfaceId = list->Interfaces[i].InterfaceId;
            error = ERROR_SUCCESS;
            break;
        }
    }
    WwanFreeMemory(list);
    if (error != ERROR_SUCCESS)
    {
        Show(TEXT_INTERFACE_NOT_FOUND);
    }
    return error;
}

bool IsConnected(HANDLE client, const GUID& interfaceId)
{
    DWORD size = 0;
    void *data = nullptr;
    const DWORD error =
        WwanQueryInterface(client, &interfaceId, WwanOpcodeInterfaceState, nullptr, &size, &data, nullptr, nullptr);
    switch (error)
    {
    case ERROR_SUCCESS:
        break;
    case ERROR_NOT_ENOUGH_MEMORY:
        Show(TEXT_NO_MEMORY);
        return false;
    case ERROR_NOT_READY:
        Show(TEXT_NOT_AVAILABLE);
        return false;
    default:
        ShowServiceError(error, TEXT_INTERFACE_ERROR);
        return false;
    }
    const bool connected = (data != nullptr) && (size >= sizeof(WWAN_INTERFACE_STATE_DATA)) &&
                           (static_cast<const WWAN_INTERFACE_STATE_DATA *>(data)->State == WwanStateConnected);
    WwanFreeMemory(data);
    return connected;
}

//
// Diagnostics
//

void FreeRepairs(RepairInfo *repairs, ULONG count)
{
    for (ULONG i = 0; i < count; i++)
    {
        CoTaskMemFree(repairs[i].pwszClassName);
        CoTaskMemFree(repairs[i].pwszDescription);
        switch (repairs[i].UiInfo.type)
        {
        case UIT_SHELL_COMMAND:
            CoTaskMemFree(repairs[i].UiInfo.ShellInfo.pwszOperation);
            CoTaskMemFree(repairs[i].UiInfo.ShellInfo.pwszFile);
            CoTaskMemFree(repairs[i].UiInfo.ShellInfo.pwszParameters);
            CoTaskMemFree(repairs[i].UiInfo.ShellInfo.pwszDirectory);
            break;
        case UIT_HELP_PANE:
            CoTaskMemFree(repairs[i].UiInfo.pwzHelpUrl);
            break;
        }
    }
    CoTaskMemFree(repairs);
}

void Repair(INetDiagHelper *helper)
{
    ULONG count = 0;
    RepairInfo *repairs = nullptr;
    helper->GetRepairInfo(PT_LOW_HEALTH, &count, &repairs);
    if (count == 0)
    {
        Show(TEXT_NO_REPAIR_INFORMATION);
        return;
    }
    for (ULONG i = 0; i < count; i++)
    {
        if (repairs[i].pwszDescription == nullptr)
        {
            continue;
        }
        const DiagnosisText text = ReadDiagnosisText(repairs[i].pwszDescription);
        long deferred = 0;
        REPAIR_STATUS status = RS_NOT_IMPLEMENTED;
        helper->Repair(&repairs[i], &deferred, &status);
        if (status == RS_REPAIRED)
        {
            Show(TEXT_REPAIRED);
        }
        else
        {
            Show(TEXT_REPAIR_INFORMATION, text.Title.c_str(), text.Description.c_str());
        }
    }
    FreeRepairs(repairs, count);
}

void Diagnose(const GUID& interfaceId)
{
    const ComApartment apartment;
    ComPtr<INetDiagHelper> helper;
    if (!apartment.IsUsable() ||
        FAILED(CoCreateInstance(CLSID_WwanHelper, nullptr, CLSCTX_ALL, IID_DiagHelper,
                                reinterpret_cast<void **>(helper.GetAddressOf()))))
    {
        Show(TEXT_NO_COM_INSTANCE);
        return;
    }

    WCHAR attributeName[] = L"Interface ID";
    HELPER_ATTRIBUTE attribute = {attributeName, AT_GUID};
    attribute.Guid = interfaceId;
    helper->Initialize(1, &attribute);

    PWSTR description = nullptr;
    long deferred = 0;
    DIAGNOSIS_STATUS status = DS_NOT_IMPLEMENTED;
    const DWORD error = ErrorOf(helper->LowHealth(nullptr, &description, &deferred, &status));
    if (error != ERROR_SUCCESS)
    {
        Show(TEXT_DIAGNOSE_ERROR, error);
    }
    else if (description == nullptr)
    {
        Show(TEXT_ISSUE_NOT_FOUND);
    }
    else
    {
        Show(TEXT_ISSUE_FOUND, ReadDiagnosisText(description).Title.c_str());
        Repair(helper.Get());
    }
    CoTaskMemFree(description);
}
}

DWORD ShowDiagnoseUsage()
{
    Show(TEXT_DIAGNOSE_USAGE, L"diagnose");
    return ERROR_SUPPRESS_OUTPUT;
}

DWORD DiagnoseCommand(PWSTR *arguments, DWORD count)
{
    PCWSTR name = nullptr;
    if (!ParseInterfaceName(arguments, count, name))
    {
        Show(TEXT_INVALID_PARAMETER);
        return ShowDiagnoseUsage();
    }
    WwanClient client;
    GUID interfaceId;
    if ((client.Open() == ERROR_SUCCESS) && (SelectInterface(client.Get(), name, interfaceId) == ERROR_SUCCESS))
    {
        if (IsConnected(client.Get(), interfaceId))
        {
            Show(TEXT_CONNECTED);
        }
        else
        {
            Diagnose(interfaceId);
        }
    }
    return ERROR_SUPPRESS_OUTPUT;
}
