/*++

Module Name:

    ViewModelHelpers.h

Abstract:

    What the view models share.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once

#include "ViewModels.h"
#include "Texts.h"

using namespace Windows::ApplicationModel::Contacts;
using concurrency::create_task;

namespace CallsApp
{
#define GET(Self, Name, Value)                                                                     \
    Property                                                                                       \
    {                                                                                              \
        L#Name,                                                                                    \
            [](Bindable ^o) -> Object ^                                                            \
        {                                                                                          \
            auto vm = safe_cast<Self ^>(o);                                                        \
            return Value;                                                                          \
        },                                                                                         \
            nullptr                                                                                \
    }

#define COMMAND(Self, Method) ref new DelegateCommand(ref new ExecuteHandler(this, &Self::Method))

Navigation &
Go();

IPhone &
Phone();

CallsAppViewModel ^
App();

std::wstring
Escape(std::wstring const &text);

void
ShowMessage(String ^title,
            std::wstring const &text,
            String ^close);

void
AskToDelete(wchar_t const *title,
            wchar_t const *text,
            wchar_t const *confirm,
            wchar_t const *cancel,
            std::function<void()> action);

void
Launch(std::wstring const &text);

bool
FindDigits(std::wstring const &number,
           std::wstring const &digits,
           size_t &begin,
           size_t &end);

bool
FindName(std::wstring const &name,
         std::wstring const &digits,
         std::vector<bool> &found);

RichText ^
Marked(std::wstring const &text,
       std::vector<bool> const &found);

bool
FindText(std::wstring const &text,
         std::wstring const &filter,
         size_t &begin,
         size_t &end);

} // namespace CallsApp
