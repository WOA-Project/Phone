/*++

Module Name:

    ShellResources.cpp

Abstract:

    Choose the shell resource profile before XAML asks for the current
    manager. Load the original language indexes beside the executable.

--*/

#include <windows.h>
#include <inspectable.h>
#include <objbase.h>
#include <cwchar>
#include <memory>
#include <string>
#include <vector>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.h>
#include "ShellResources.h"

using winrt::Windows::ApplicationModel::Resources::Core::ResourceManager;
using winrt::Windows::Storage::IStorageFile;
using winrt::Windows::Storage::StorageFile;

namespace
{
//
// Same factory interface as CallingShellPresenters/ResourceText.cpp.
// ResourceOrder.cpp checks the ordering dependency in an unpackaged process.
//
struct __declspec(uuid("4a8eac58-b652-459d-8de1-239471e8b22b")) __declspec(novtable)
    IResourceManagerStaticsInternal : ::IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE Slot6() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSystemResourceManager(void **manager) = 0;
};

std::wstring ApplicationFolder()
{
    std::wstring path(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (!length || length == path.size())
    {
        winrt::throw_last_error();
    }

    path.resize(length);
    const auto slash = path.rfind(L'\\');
    if (slash == std::wstring::npos)
    {
        winrt::throw_hresult(HRESULT_FROM_WIN32(ERROR_BAD_PATHNAME));
    }

    path.resize(slash + 1);
    return path;
}

StorageFile OpenPri(const std::wstring& path)
{
    //
    // The main message loop is not running yet. Let COM dispatch calls into
    // the UI apartment. The completion owns its event even if the wait fails.
    //
    const auto ready = std::make_shared<winrt::handle>();
    ready->attach(winrt::check_pointer(CreateEventW(nullptr, TRUE, FALSE, nullptr)));

    const auto operation = StorageFile::GetFileFromPathAsync(path);
    operation.Completed([ready](auto const&, auto) noexcept
    {
        SetEvent(ready->get());
    });

    HANDLE event = ready->get();
    DWORD index = 0;
    winrt::check_hresult(CoWaitForMultipleHandles(
        COWAIT_DISPATCH_CALLS | COWAIT_DISPATCH_WINDOW_MESSAGES,
        INFINITE, 1, &event, &index));

    return operation.GetResults();
}
}

ShellHost::Resources::Resources()
{
    const auto factory = winrt::get_activation_factory<ResourceManager>();
    const auto internal = factory.as<IResourceManagerStaticsInternal>();
    winrt::check_hresult(internal->GetSystemResourceManager(winrt::put_abi(m_manager)));
    if (!m_manager)
    {
        winrt::throw_hresult(E_UNEXPECTED);
    }
}

void ShellHost::Resources::Load(PCWSTR map) const
{
    if (ResourceManager::Current() != m_manager)
    {
        winrt::throw_hresult(E_UNEXPECTED);
    }

    const auto folder = ApplicationFolder();
    const auto prefix = folder + map + L".";
    const auto files = winrt::single_threaded_vector<IStorageFile>();
    files.Append(OpenPri(prefix + L"en-US.pri"));

    //
    // Add each available language in the user's preferred order. The
    // English fallback is already in the list.
    //
    const DWORD flags = MUI_LANGUAGE_NAME | MUI_UI_FALLBACK;
    ULONG count = 0, size = 0;
    if (GetThreadPreferredUILanguages(flags, &count, nullptr, &size) && size)
    {
        std::vector<wchar_t> languages(size);
        if (GetThreadPreferredUILanguages(flags, &count, languages.data(), &size))
        {
            for (auto name = languages.data(); *name; name += std::wcslen(name) + 1)
            {
                if (_wcsicmp(name, L"en-US") == 0)
                {
                    continue;
                }

                const auto path = prefix + name + L".pri";
                if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES)
                {
                    files.Append(OpenPri(path));
                }
            }
        }
    }

    files.Append(OpenPri(folder + L"ShellComponents.pri"));
    m_manager.LoadPriFiles(files);

    //
    // Each host ships its original neutral index as resources.pri. Check
    // the map before a native constructor tries to load its XAML page.
    //
    if (!m_manager.AllResourceMaps().HasKey(map))
    {
        winrt::throw_hresult(HRESULT_FROM_WIN32(ERROR_RESOURCE_NAME_NOT_FOUND));
    }
}
