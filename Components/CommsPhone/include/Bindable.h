/*++

Module Name:

    Bindable.h

Abstract:

    Properties and commands that compiled bindings can use.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#pragma once
#include "Pch.h"

namespace CallsApp
{
ref class Bindable;

//
// What a page can bind to by name.
//
struct Property
{
    wchar_t const *name;
    Object ^(*get)(Bindable ^);
    void (*set)(Bindable ^,
                Object ^);
};

//
// Base of all view models and items. The pages read the names of Properties() through
// ICustomPropertyProvider, so the classes do not have to be public.
//
ref class Bindable : WUXD::INotifyPropertyChanged, WUXD::ICustomPropertyProvider
{
  public:
    virtual event WUXD::PropertyChangedEventHandler ^PropertyChanged;
    virtual WUXD::ICustomProperty ^GetCustomProperty(String ^name);

    virtual WUXD::ICustomProperty ^GetIndexedProperty(String ^,
                                                       WUXI::TypeName)
    {
        return nullptr;
    }

    virtual String ^GetStringRepresentation()
    {
        return Representation();
    }

    virtual property WUXI::TypeName Type
    {
        WUXI::TypeName get()
        {
            return WUXI::TypeName{GetType()->FullName, WUXI::TypeKind::Custom};
        }
    }

  internal:
    Bindable()
    {
    }

    virtual std::vector<Property> const &
    Properties();

    virtual String ^Representation()
    {
        return GetType()->FullName;
    }

    void
    Notify(std::initializer_list<wchar_t const *> names);
};

ref class BoundProperty sealed : WUXD::ICustomProperty
{
  internal:
    BoundProperty(Property const *from) : m_from(from)
    {
    }

  public:
    virtual property WUXI::TypeName Type
    {
        WUXI::TypeName get()
        {
            return WUXI::TypeName{L"Object", WUXI::TypeKind::Metadata};
        }
    }
    virtual property String ^Name
    {
        String ^get()
        {
            return ref new String(m_from->name);
        }
    }
    virtual property bool CanRead
    {
        bool get()
        {
            return true;
        }
    }
    virtual property bool CanWrite
    {
        bool get()
        {
            return m_from->set != nullptr;
        }
    }

    virtual Object ^GetValue(Object ^target)
    {
        return m_from->get(safe_cast<Bindable ^>(target));
    }

    virtual void
    SetValue(Object ^target,
             Object ^value)
    {
        if (m_from->set)
        {
            m_from->set(safe_cast<Bindable ^>(target), value);
        }
    }

    virtual Object ^GetIndexedValue(Object ^,
                                     Object ^)
    {
        return nullptr;
    }

    virtual void
    SetIndexedValue(Object ^,
                    Object ^
                    ,
                    Object ^)
    {
    }

  private:
    Property const *m_from;
};

delegate void ExecuteHandler(Object ^parameter);
delegate bool CanExecuteHandler(Object ^parameter);

//
// The delegates only keep a weak reference to the view model.
//
ref class DelegateCommand sealed : WUX::Input::ICommand
{
  internal:
    DelegateCommand(ExecuteHandler ^execute,
                               CanExecuteHandler ^can = nullptr)
        : m_execute(execute),
          m_can(can)
    {
    }

    void
    Changed()
    {
        CanExecuteChanged(this, nullptr);
    }

  public:
    virtual event WF::EventHandler<Object ^> ^CanExecuteChanged;

    virtual bool
    CanExecute(Object ^parameter)
    {
        return !m_can || m_can(parameter);
    }

    virtual void
    Execute(Object ^parameter)
    {
        if (CanExecute(parameter))
        {
            m_execute(parameter);
        }
    }

  private:
    ExecuteHandler ^m_execute;
    CanExecuteHandler ^m_can;
};

//
// Stands in for the compiled bindings of a page or an item: runs a function when one of the named
// properties changes.
//
ref class Bindings sealed
{
  internal:
    Bindings()
    {
    }

    Bindings ^On(std::initializer_list<wchar_t const *> names,
                  std::function<void()> update);
    void Set(Bindable ^source); // leaves the old source and runs all updates; nullptr only leaves
  private:
    struct Entry
    {
        std::vector<std::wstring> names;
        std::function<void()> update;
    };

    std::vector<Entry> m_entries;
    Bindable ^m_source;
    WF::EventRegistrationToken m_token;
    void OnChanged(Object ^sender,
                   WUXD::PropertyChangedEventArgs ^args);
};

template <typename T> T ^As(Object ^value)
{
    return dynamic_cast<T ^>(value);
}

inline bool
AsBool(Object ^value)
{
    auto box = dynamic_cast<Platform::IBox<bool> ^>(value);
    return box && box->Value;
}

/*++

Routine Description:

    An empty String^ is a null pointer, which XAML does not take for a text.

--*/

inline Object ^
BoxText(String ^text)
{
    return text->IsEmpty() ? WF::PropertyValue::CreateString(L"") : text;
}

inline Visibility
ToVisibility(bool visible)
{
    return visible ? Visibility::Visible : Visibility::Collapsed;
}
} // namespace CallsApp
