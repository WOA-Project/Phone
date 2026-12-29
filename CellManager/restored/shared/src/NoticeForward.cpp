/*++

Module Name:

    NoticeForward.cpp

Abstract:

    Hands the answer to a notice of another program to the phone service, see NoticeAnswers.cpp.

Environment:

    User mode, ARM64. Runs in the session of the user

--*/

#include "DialCodes.h"
#include "Client.h"
#include <new>
#include <vector>

HRESULT ForwardNoticeAnswer(const std::wstring& id, const std::wstring& arguments, const NOTIFICATION_USER_INPUT_DATA *data,
                            ULONG count)
try
{
    std::vector<FRONT_INPUT> inputs;
    for (ULONG i = 0; (data != nullptr) && (i < count); i++)
    {
        inputs.push_back({const_cast<PWSTR>(data[i].Key), const_cast<PWSTR>(data[i].Value)});
    }
    return AskInternal(FrontStoreNoticeAnswer, id.c_str(), arguments.c_str(), static_cast<DWORD>(inputs.size()),
                       static_cast<const FRONT_INPUT *>(inputs.data()));
}
catch (const std::bad_alloc&)
{
    return E_OUTOFMEMORY;
}
