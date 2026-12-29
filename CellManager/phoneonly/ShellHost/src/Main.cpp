/*++

Module Name:

    Main.cpp

Abstract:

    Run an original shell surface in a dedicated desktop XAML island. The
    top-level window owns the island and forwards input and size changes.
    The host supplies no replacement controls, themes or display policy.

--*/

#include "Surface.h"
#include "../include/Command.h"
#include "../../shared/ShellResources.h"

namespace ShellHost
{
using namespace winrt;

namespace
{
constexpr wchar_t ClassName[] = L"CellManager.ShellExperience";

class SurfaceWindow final
{
public:
    void Open(VolumeSurface& surface)
    {
        WNDCLASSW cls = {};
        cls.lpfnWndProc = Procedure;
        cls.lpszClassName = ClassName;
        cls.hInstance = GetModuleHandleW(nullptr);
        cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        check_bool(RegisterClassW(&cls) != 0);

        //
        // Allow the desktop to choose a client area. All measurements,
        // animations and child layout belong to the original XAML.
        //
        m_window = CreateWindowExW(
            WS_EX_NOREDIRECTIONBITMAP, ClassName, L"", WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
            nullptr, nullptr, cls.hInstance, this);
        if (!m_window)
        {
            throw_last_error();
        }

        m_source = Xaml::Hosting::DesktopWindowXamlSource();
        m_native = m_source.as<IDesktopWindowXamlSourceNative2>();

        check_hresult(m_native->AttachToWindow(m_window));
        check_hresult(m_native->get_WindowHandle(&m_island));
        Resize(m_window);

        m_source.Content(surface.CreateContent());
        ShowWindow(m_window, SW_SHOWNORMAL);
    }

    int Pump()
    {
        MSG message = {};

        for (;;)
        {
            int result = GetMessageW(&message, nullptr, 0, 0);
            if (result == -1)
            {
                throw_last_error();
            }

            if (!result)
            {
                return static_cast<int>(message.wParam);
            }

            BOOL handled = FALSE;
            check_hresult(m_native->PreTranslateMessage(&message, &handled));
            if (!handled)
            {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
    }

    ~SurfaceWindow()
    {
        //
        // Disconnect content while the model, window and dispatcher are
        // still valid. Finish each remaining step after a partial startup.
        //
        m_island = nullptr;
        m_native = nullptr;

        if (m_source)
        {
            try
            {
                m_source.Content(nullptr);
            }
            catch (...)
            {
                OutputDebugStringW(L"ShellHost: Content");
            }

            try
            {
                m_source.Close();
            }
            catch (...)
            {
                OutputDebugStringW(L"ShellHost: Close");
            }
            m_source = nullptr;
        }

        if (m_window)
        {
            DestroyWindow(m_window);
        }
    }

private:
    void Resize(HWND parent) const noexcept
    {
        RECT client = {};
        if (m_island && GetClientRect(parent, &client))
        {
            SetWindowPos(m_island, nullptr, 0, 0, client.right, client.bottom,
                         SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
    }

    static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM w, LPARAM l)
    {
        auto self = reinterpret_cast<SurfaceWindow *>(GetWindowLongPtrW(window, GWLP_USERDATA));

        switch (message)
        {
        case WM_NCCREATE:
            SetWindowLongPtrW(window, GWLP_USERDATA,
                              reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW *>(l)->lpCreateParams));
            break;

        case WM_SIZE:
            if (self && w != SIZE_MINIMIZED)
            {
                self->Resize(window);
            }
            return 0;

        case WM_DPICHANGED:
            {
                const auto& rect = *reinterpret_cast<const RECT *>(l);
                SetWindowPos(window, nullptr, rect.left, rect.top,
                             rect.right - rect.left, rect.bottom - rect.top,
                             SWP_NOZORDER | SWP_NOACTIVATE);
            }
            return 0;

        case WM_CLOSE:
            //
            // Let the owner close the island before destroying its parent.
            //
            PostQuitMessage(0);
            return 0;

        case WM_NCDESTROY:
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
            if (self)
            {
                self->m_window = nullptr;
            }
            break;
        }

        return DefWindowProcW(window, message, w, l);
    }

    HWND m_window = nullptr;
    HWND m_island = nullptr;
    Xaml::Hosting::DesktopWindowXamlSource m_source{nullptr};
    com_ptr<IDesktopWindowXamlSourceNative2> m_native;
};

void DrainDispatcher()
{
    MSG message = {};

    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
    {
        if (message.message != WM_QUIT)
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
}
}

int RunVolume()
{
    //
    // Both shell hosts acquire the system resource manager before the
    // application asks XAML to initialize the current thread.
    //
    VolumeSurface surface;
    Resources resources;
    auto application = make_self<Application>(surface);
    auto manager = Xaml::Hosting::WindowsXamlManager::InitializeForCurrentThread();

    int result;
    try
    {
        resources.Load(L"ShellComponents.VolumeAndMedia");

        SurfaceWindow window;
        window.Open(surface);
        result = window.Pump();
    }
    catch (...)
    {
        result = to_hresult();
    }

    manager.Close();
    manager = nullptr;
    DrainDispatcher();
    return result;
}
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR arguments, int)
{
    using ShellHost::Command;

    const Command command = ShellHost::ParseCommand(arguments);
    if (command == Command::Invalid)
    {
        return ERROR_INVALID_PARAMETER;
    }

    try
    {
        //
        // Retain the call host's previous mutex across driver upgrades.
        // A volume page must never consume the calling session's slot.
        //
        const bool volume = command == Command::Volume;
        const auto name = volume ? L"Local\\CellManager.VolumeAndMedia" :
                                   L"Local\\CellManager.CallWindow";

        winrt::handle instance(CreateMutexW(nullptr, FALSE, name));
        if (!instance)
        {
            winrt::throw_last_error();
        }

        if (GetLastError() == ERROR_ALREADY_EXISTS)
        {
            return ERROR_ALREADY_EXISTS;
        }

        winrt::init_apartment(winrt::apartment_type::single_threaded);
        struct Apartment
        {
            ~Apartment()
            {
                winrt::uninit_apartment();
            }
        } apartment;

        if (volume)
        {
            return ShellHost::RunVolume();
        }

        return CallWindow::Run(command == Command::Logon);
    }
    catch (...)
    {
        return winrt::to_hresult();
    }
}
