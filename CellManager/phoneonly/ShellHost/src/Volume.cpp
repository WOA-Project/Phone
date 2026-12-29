/*++

Module Name:

    Volume.cpp

Abstract:

    Activate the Phone volume control and assign its original ViewModel
    property. The component loads the compiled page and style dictionaries.

--*/

#include "Surface.h"
#include <string>

namespace ShellHost
{
using namespace winrt;

namespace
{
constexpr wchar_t Component[] =
    L"WindowsInternal.ComposableShell.Experiences.VolumeAndMedia.dll";
constexpr wchar_t Provider[] =
    L"WindowsInternal.ComposableShell.Experiences.VolumeAndMedia."
    L"VolumeAndMedia_XamlTypeInfo.XamlMetaDataProvider";
constexpr wchar_t Control[] =
    L"WindowsInternal.ComposableShell.Experiences.VolumeAndMedia.VolumeControl.VolumeControl";
constexpr wchar_t Model[] =
    L"WindowsInternal.ComposableShell.Experiences.VolumeAndMedia."
    L"VolumeControl.VolumeControlViewModel";

//
// Interface requested by the volume model in the 19041 experience.
// The host only checks availability. All method calls belong to the model.
//
constexpr GUID AudioInterface =
    {0xaebfed31, 0x1dcf, 0x4a80, {0x83, 0x6c, 0x45, 0xf9, 0x57, 0xc9, 0x9f, 0x93}};

std::wstring HostDirectory()
{
    std::wstring name(32768, L'\0');
    DWORD count = GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size()));
    if (!count || count >= name.size())
    {
        throw_last_error();
    }

    name.resize(count);
    const auto slash = name.rfind(L'\\');
    if (slash == std::wstring::npos)
    {
        throw_hresult(HRESULT_FROM_WIN32(ERROR_BAD_PATHNAME));
    }

    name.resize(slash + 1);
    return name;
}

void RequireFile(const std::wstring& name)
{
    const DWORD attributes = GetFileAttributesW(name.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES)
    {
        OutputDebugStringW(name.c_str());
        throw_hresult(HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND));
    }

    if (attributes & FILE_ATTRIBUTE_DIRECTORY)
    {
        throw_hresult(HRESULT_FROM_WIN32(ERROR_BAD_PATHNAME));
    }
}
}

VolumeSurface::VolumeSurface()
{
    const auto folder = HostDirectory();
    RequireFile(folder + L"resources.pri");
    RequireFile(folder + L"ShellComponents.VolumeAndMedia.en-US.pri");
    RequireFile(folder + L"ShellComponents.pri");

    //
    // XAML can retain the provider past the last window. Keep the module
    // resident until this dedicated process exits.
    //
    const auto file = folder + Component;
    RequireFile(file);

    HMODULE module = LoadLibraryExW(
        file.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module)
    {
        throw_last_error();
    }

    const auto factory = GetProcAddress(module, "DllGetActivationFactory");
    if (!factory)
    {
        throw_last_error();
    }

    m_getFactory = reinterpret_cast<GetFactory>(factory);
}

Object VolumeSurface::Activate(PCWSTR name) const
{
    const hstring id(name);
    com_ptr<::IActivationFactory> factory;

    check_hresult(m_getFactory(static_cast<HSTRING>(get_abi(id)), factory.put()));
    if (!factory)
    {
        throw_hresult(E_UNEXPECTED);
    }

    Object object{nullptr};
    check_hresult(factory->ActivateInstance(reinterpret_cast<::IInspectable **>(put_abi(object))));
    if (!object)
    {
        throw_hresult(E_UNEXPECTED);
    }

    return object;
}

Xaml::Markup::IXamlMetadataProvider VolumeSurface::Metadata()
{
    if (!m_provider)
    {
        m_provider = Activate(Provider).as<Xaml::Markup::IXamlMetadataProvider>();
    }

    return m_provider;
}

Xaml::UIElement VolumeSurface::CreateContent()
{
    //
    // The control constructor checks the current window's dispatcher
    // before it merges the original styles into the application resources.
    //
    const auto window = Xaml::Window::Current();
    const auto application = Xaml::Application::Current();
    if (!window || !window.Dispatcher() || !window.Dispatcher().HasThreadAccess())
    {
        throw_hresult(RPC_E_WRONG_THREAD);
    }

    if (!application || !application.Resources())
    {
        throw_hresult(E_UNEXPECTED);
    }

    //
    // The native model assumes that UvcModel is available on load. Do
    // this check before the page can receive its Loaded notification.
    //
    const hstring audio(L"Windows.Internal.Shell.UvcModel");
    check_hresult(RoActivateInstance(
        static_cast<HSTRING>(get_abi(audio)), reinterpret_cast<::IInspectable **>(put_abi(m_audio))));
    if (!m_audio)
    {
        throw_hresult(E_UNEXPECTED);
    }

    com_ptr<::IUnknown> required;
    check_hresult(get_unknown(m_audio)->QueryInterface(AudioInterface, required.put_void()));

    const auto type = Metadata().GetXamlType(hstring(Control));
    if (!type)
    {
        throw_hresult(TYPE_E_ELEMENTNOTFOUND);
    }

    const auto member = type.GetMember(L"ViewModel");
    if (!member || member.IsReadOnly())
    {
        throw_hresult(TYPE_E_ELEMENTNOTFOUND);
    }

    //
    // Let the component's metadata perform the interface checks. Both
    // Phone revisions bind this member before attaching the control.
    //
    m_model = Activate(Model);
    const auto control = Activate(Control);
    member.SetValue(control, m_model);

    return control.as<Xaml::UIElement>();
}
}
