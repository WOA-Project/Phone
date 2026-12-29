/*++

Module Name:

    TypeInfo.cpp

Abstract:

    The type information that XAML asks an app for.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "TypeInfo.h"

namespace Microsoft::Apps::Messaging
{
//
// A type of Windows. Only its name is asked for.
//
ref class SystemType sealed : WUXM::IXamlType
{
  internal:
    SystemType(String ^name) : m_name(name)
    {
    }

  public:
    virtual property WUXM::IXamlType ^BaseType
    {
        WUXM::IXamlType ^get()
        {
            throw ref new Platform::NotImplementedException();
        }
    }
    virtual property WUXM::IXamlMember ^ContentProperty
    {
        WUXM::IXamlMember ^get()
        {
            throw ref new Platform::NotImplementedException();
        }
    }
    virtual property String ^FullName
    {
        String ^get()
        {
            return m_name;
        }
    }
    virtual property bool IsArray
    {
        bool get()
        {
            throw ref new Platform::NotImplementedException();
        }
    }
    virtual property bool IsCollection
    {
        bool get()
        {
            throw ref new Platform::NotImplementedException();
        }
    }
    virtual property bool IsConstructible
    {
        bool get()
        {
            throw ref new Platform::NotImplementedException();
        }
    }
    virtual property bool IsDictionary
    {
        bool get()
        {
            throw ref new Platform::NotImplementedException();
        }
    }
    virtual property bool IsMarkupExtension
    {
        bool get()
        {
            throw ref new Platform::NotImplementedException();
        }
    }
    virtual property bool IsBindable
    {
        bool get()
        {
            throw ref new Platform::NotImplementedException();
        }
    }
    virtual property WUXM::IXamlType ^ItemType
    {
        WUXM::IXamlType ^get()
        {
            throw ref new Platform::NotImplementedException();
        }
    }
    virtual property WUXM::IXamlType ^KeyType
    {
        WUXM::IXamlType ^get()
        {
            throw ref new Platform::NotImplementedException();
        }
    }
    virtual property WUXI::TypeName UnderlyingType
    {
        WUXI::TypeName get()
        {
            return WUXI::TypeName{m_name, WUXI::TypeKind::Metadata};
        }
    }

    virtual Object ^
    ActivateInstance()
    {
        throw ref new Platform::NotImplementedException();
    }

    virtual Object ^
    CreateFromString(String ^)
    {
        throw ref new Platform::NotImplementedException();
    }

    virtual WUXM::IXamlMember ^
    GetMember(String ^)
    {
        throw ref new Platform::NotImplementedException();
    }

    virtual void
    AddToVector(Object ^,
                Object ^)
    {
        throw ref new Platform::NotImplementedException();
    }

    virtual void
    AddToMap(Object ^,
             Object ^,
             Object ^)
    {
        throw ref new Platform::NotImplementedException();
    }

    virtual void
    RunInitializer()
    {
    }

  private:
    String ^m_name;
};

static WUXM::IXamlType ^
AnyType(wchar_t const *name)
{
    auto text = ref new String(name);
    auto own = FindType(text);
    return own ? own : ref new SystemType(text);
}

ref class ClassMember sealed : WUXM::IXamlMember
{
  internal:
    ClassMember(Class const *owner,
                Member const *member)
        : m_owner(owner),
          m_member(member)
    {
    }

  public:
    virtual property bool IsAttachable
    {
        bool get()
        {
            return m_member->attached;
        }
    }
    virtual property bool IsDependencyProperty
    {
        bool get()
        {
            return m_member->dependency != nullptr;
        }
    }
    virtual property bool IsReadOnly
    {
        bool get()
        {
            return !m_member->set;
        }
    }
    virtual property String ^Name
    {
        String ^get()
        {
            return ref new String(m_member->name);
        }
    }
    virtual property WUXM::IXamlType ^TargetType
    {
        WUXM::IXamlType ^get()
        {
            return m_member->attached ? AnyType(L"Windows.UI.Xaml.DependencyObject")
                                      : AnyType(m_owner->name);
        }
    }
    virtual property WUXM::IXamlType ^Type
    {
        WUXM::IXamlType ^get()
        {
            return AnyType(m_member->type);
        }
    }

    virtual Object ^
    GetValue(Object ^instance)
    {
        //
        // A write-only XAML member, such as MojiPreview.PlayerSize, has
        // no getter in the application's original type table.
        //
        return m_member->get ? m_member->get(instance) : nullptr;
    }

    virtual void
    SetValue(Object ^instance,
             Object ^value)
    {
        m_member->set(instance, value);
    }

  private:
    Class const *m_owner;
    Member const *m_member;
};

ref class ClassType sealed : WUXM::IXamlType
{
  internal:
    //
    // Styles look for the dependency properties of a class without asking for its members, so
    // they have to be registered by then.
    //
    ClassType(Class const *from) : m_class(from)
    {
        for (auto &member : from->members)
        {
            if (member.dependency)
            {
                member.dependency();
            }
        }
    }

  public:
    virtual property WUXM::IXamlType ^BaseType
    {
        WUXM::IXamlType ^get()
        {
            return AnyType(m_class->base);
        }
    }
    virtual property WUXM::IXamlMember ^ContentProperty
    {
        WUXM::IXamlMember ^get()
        {
            return nullptr;
        }
    }
    virtual property String ^FullName
    {
        String ^get()
        {
            return ref new String(m_class->name);
        }
    }
    virtual property bool IsArray
    {
        bool get()
        {
            return false;
        }
    }
    virtual property bool IsCollection
    {
        bool get()
        {
            return false;
        }
    }
    virtual property bool IsConstructible
    {
        bool get()
        {
            return m_class->create != nullptr;
        }
    }
    virtual property bool IsDictionary
    {
        bool get()
        {
            return false;
        }
    }
    virtual property bool IsMarkupExtension
    {
        bool get()
        {
            return false;
        }
    }
    virtual property bool IsBindable
    {
        bool get()
        {
            return false;
        }
    }
    virtual property WUXM::IXamlType ^ItemType
    {
        WUXM::IXamlType ^get()
        {
            return nullptr;
        }
    }
    virtual property WUXM::IXamlType ^KeyType
    {
        WUXM::IXamlType ^get()
        {
            return nullptr;
        }
    }
    virtual property WUXI::TypeName UnderlyingType
    {
        WUXI::TypeName get()
        {
            return WUXI::TypeName{FullName, WUXI::TypeKind::Custom};
        }
    }

    virtual Object ^
    ActivateInstance()
    {
        return m_class->create();
    }

    virtual Object ^
    CreateFromString(String ^)
    {
        throw ref new Platform::NotImplementedException();
    }

    virtual WUXM::IXamlMember ^
    GetMember(String ^name)
    {
        for (auto &member : m_class->members)
        {
            if (name == ref new String(member.name))
            {
                return ref new ClassMember(m_class, &member);
            }
        }
        Note((std::wstring(L"no member ") + m_class->name + L"." + Std(name)).c_str());
        return nullptr;
    }

    virtual void
    AddToVector(Object ^,
                Object ^)
    {
        throw ref new Platform::NotImplementedException();
    }

    virtual void
    AddToMap(Object ^,
             Object ^,
             Object ^)
    {
        throw ref new Platform::NotImplementedException();
    }

    virtual void
    RunInitializer()
    {
    }

  private:
    Class const *m_class;
};

/*++

Routine Description:

    Finds a class by the name that the pages use, or by the name that it has in this program:
    XAML asks for the latter when it looks for the style of an object.

--*/

WUXM::IXamlType ^
FindType(String ^name)
{
    auto wanted = Std(name);
    for (auto &type : Classes())
    {
        if (wanted == type.name)
        {
            return ref new ClassType(&type);
        }
    }
    if (wanted.compare(0, 10, L"Microsoft."))
    {
        return nullptr;
    }
    auto last = wanted.substr(wanted.rfind(L'.'));
    for (auto &type : Classes())
    {
        auto end = wcsrchr(type.name, L'.');
        if (end && last == end)
        {
            return ref new ClassType(&type);
        }
    }
    Note((L"no type " + wanted).c_str());
    return nullptr;
}

WUXI::TypeName
PageType(wchar_t const *name)
{
    return WUXI::TypeName{ref new String(name), WUXI::TypeKind::Custom};
}
} // namespace Microsoft::Apps::Messaging
