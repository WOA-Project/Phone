/*++

Module Name:

    Bindable.cpp

Abstract:

    Properties and commands that compiled bindings can use.

Environment:

    Windows Runtime app, ARM64 (C++/CX)

--*/

#include "Bindable.h"

namespace Microsoft::Apps::Messaging
{
std::vector<Property> const &
Bindable::Properties()
{
    static std::vector<Property> const none;
    return none;
}

WUXD::ICustomProperty ^
Bindable::GetCustomProperty(String ^name)
{
    for (auto &property : Properties())
    {
        if (name == ref new String(property.name))
        {
            return ref new BoundProperty(&property);
        }
    }
    return nullptr;
}

void
Bindable::Notify(std::initializer_list<wchar_t const *> names)
{
    for (auto name : names)
    {
        PropertyChanged(this, ref new WUXD::PropertyChangedEventArgs(ref new String(name)));
    }
}

Bindings ^
Bindings::On(std::initializer_list<wchar_t const *> names,
             std::function<void()> update)
{
    Entry entry;
    for (auto name : names)
    {
        entry.names.emplace_back(name);
    }
    entry.update = std::move(update);
    m_entries.push_back(std::move(entry));
    return this;
}

void
Bindings::Set(Bindable ^source)
{
    if (m_source)
    {
        m_source->PropertyChanged -= m_token;
    }
    m_source = source;
    if (!source)
    {
        return;
    }
    m_token = source->PropertyChanged +=
        ref new WUXD::PropertyChangedEventHandler(this, &Bindings::OnChanged);
    for (size_t i = 0; i < m_entries.size(); i++)
    {
        m_entries[i].update();
    }
}

void
Bindings::OnChanged(Object ^,
                    WUXD::PropertyChangedEventArgs ^args)
{
    auto name = Std(args->PropertyName);
    for (size_t i = 0; i < m_entries.size(); i++)
    {
        auto &names = m_entries[i].names;
        if (name.empty() || std::find(names.begin(), names.end(), name) != names.end())
        {
            m_entries[i].update();
        }
    }
}
} // namespace Microsoft::Apps::Messaging
