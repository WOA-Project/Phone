/*++

Module Name:

    TypeInfo.h

Abstract:

    The type information that XAML asks an app for.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Pch.h"

namespace Microsoft::Apps::Messaging
{
//
// What the pages need to know about the classes of this program. The XAML compiler normally writes
// this.
//
struct Member
{
    wchar_t const *name;
    wchar_t const *type;
    Object ^(*get)(Object ^);
    void (*set)(Object ^,
                Object ^);
    WUX::DependencyProperty ^(*dependency)();
    bool attached = false;
};

struct Class
{
    wchar_t const *name;
    wchar_t const *base;
    Object ^(*create)();
    std::vector<Member> members;
};

std::vector<Class> const &
Classes();
WUXM::IXamlType ^
FindType(String ^name);
WUXI::TypeName
PageType(wchar_t const *name);
} // namespace Microsoft::Apps::Messaging
