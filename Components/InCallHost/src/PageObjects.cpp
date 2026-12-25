/*++

Module Name:

    PageObjects.cpp

Abstract:

    Makes the pages and view models of the original module, and reads and sets their properties
    by name.

Environment:

    User mode, ARM64. Desktop program with XAML islands (C++/WinRT)

--*/

#include "Host.h"

com_ptr<::IUnknown>
Factory(const std::wstring &name)
{
    const hstring text(name);
    com_ptr<::IUnknown> factory;
    check_hresult(g_getFactory(static_cast<HSTRING>(get_abi(text)), factory.put_void()));
    return factory;
}

Object
Create(const std::wstring &name)
{
    return Factory(CALLING + name)
        .as<Windows::Foundation::IActivationFactory>()
        .ActivateInstance<Object>();
}

com_ptr<App> g_app;

Object
Get(Object const &object,
    const wchar_t *type,
    const wchar_t *member)
{
    return g_app->GetXamlType(hstring(CALLING) + type).GetMember(member).GetValue(object);
}

void
Set(Object const &object,
    const wchar_t *type,
    const wchar_t *member,
    Object const &value)
{
    g_app->GetXamlType(hstring(CALLING) + type).GetMember(member).SetValue(object, value);
}

Object g_coordinator{nullptr};
