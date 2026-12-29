/*++

Module Name:

    NoticeAnswers.cpp

Abstract:

    What the user answered to a notice that another program shows as one of the phone service. The call windows of Phone do
    that. The program waits for an event with the name of its notice, and gets the answer with
    RetrieveSystemNotificationCallbackPayload of PhoneOm.dll. As in the original, an answer waits here until then.

    The notices of the phone service itself do not need this, see Notice.cpp.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "DialCodes.h"
#include "PhoneFront_h.h"
#include <list>
#include <mutex>
#include <new>
#include <vector>

namespace
{
const size_t MaximumAnswers = 64; // the original had no limit

struct StoredInput
{
    std::wstring Key;
    std::wstring Value;
};

struct StoredAnswer
{
    std::wstring Id;
    std::wstring Arguments;
    std::vector<StoredInput> Inputs;
};

std::mutex g_mutex;

std::list<StoredAnswer>& Answers()
{
    static auto& answers = *new std::list<StoredAnswer>;
    return answers;
}

std::list<StoredAnswer>::iterator FindAnswer(PCWSTR id)
{
    auto answer = Answers().begin();
    while ((answer != Answers().end()) && (answer->Id != id))
    {
        ++answer;
    }
    return answer;
}

PWSTR CopyForRpc(const std::wstring& text)
{
    const size_t size = (text.size() + 1) * sizeof(WCHAR);
    void *copy = MIDL_user_allocate(size);
    if (copy == nullptr)
    {
        throw std::bad_alloc();
    }
    memcpy(copy, text.c_str(), size);
    return static_cast<PWSTR>(copy);
}

HRESULT SignalEvent(PCWSTR name)
{
    const HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, name);
    if (event == nullptr)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    const HRESULT hr = SetEvent(event) ? S_OK : HRESULT_FROM_WIN32(GetLastError());
    CloseHandle(event);
    return hr;
}
}

HRESULT ServeFrontStoreNoticeAnswer(handle_t, LPCWSTR id, LPCWSTR arguments, DWORD count, const FRONT_INPUT *inputs)
try
{
    if (!IsNoticeId(id) || ((inputs == nullptr) && (count != 0)))
    {
        return E_INVALIDARG;
    }
    StoredAnswer answer = {id, arguments};
    for (DWORD i = 0; i < count; i++)
    {
        answer.Inputs.push_back({(inputs[i].Key != nullptr) ? inputs[i].Key : L"",
                                 (inputs[i].Value != nullptr) ? inputs[i].Value : L""});
    }
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (FindAnswer(id) != Answers().end())
        {
            return E_FAIL;
        }
        if (Answers().size() == MaximumAnswers)
        {
            Answers().pop_front();
        }
        Answers().push_back(std::move(answer));
    }
    return SignalEvent(id);
}
catch (const std::bad_alloc&)
{
    return E_OUTOFMEMORY;
}

//
// RPC frees what is there already if this fails.
//
HRESULT ServeFrontTakeNoticeAnswer(handle_t, LPCWSTR id, LPWSTR *arguments, DWORD *count, FRONT_INPUT **inputs)
try
{
    *arguments = nullptr;
    *count = 0;
    *inputs = nullptr;

    std::lock_guard<std::mutex> lock(g_mutex);
    const auto answer = FindAnswer(id);
    if (answer == Answers().end())
    {
        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }
    if (!answer->Inputs.empty())
    {
        const size_t size = answer->Inputs.size() * sizeof(FRONT_INPUT);
        *inputs = static_cast<FRONT_INPUT *>(MIDL_user_allocate(size));
        if (*inputs == nullptr)
        {
            return E_OUTOFMEMORY;
        }
        memset(*inputs, 0, size);
        *count = static_cast<DWORD>(answer->Inputs.size());
        for (DWORD i = 0; i < *count; i++)
        {
            (*inputs)[i].Key = CopyForRpc(answer->Inputs[i].Key);
            (*inputs)[i].Value = CopyForRpc(answer->Inputs[i].Value);
        }
    }
    *arguments = CopyForRpc(answer->Arguments);
    Answers().erase(answer);
    return S_OK;
}
catch (const std::bad_alloc&)
{
    return E_OUTOFMEMORY;
}
