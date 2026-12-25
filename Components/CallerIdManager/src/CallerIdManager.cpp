/*++

Module Name:

    CallerIdManager.cpp

Abstract:

    Windows.ApplicationModel.Calls.Provider.PhoneCallOriginManager, with which a caller ID app
    answers who is calling. PhoneOm.dll still has the class, but it no longer does anything. This
    one does what that of 19564 did and talks to CellularLineAdapter.dll. All other classes, like
    PhoneCallOrigin itself, still come from PhoneOm.dll.

Environment:

    User mode, ARM64X and x86. Runs in the caller ID app, mostly in an app container

--*/

#include <windows.h>
#include <roapi.h>
#include <windows.applicationmodel.h>
#include <windows.applicationmodel.calls.provider.h>
#include <windows.storage.h>
#include <windows.system.h>
#include <windows.ui.core.h>
#include <wrl.h>
#include <wrl/async.h>
#include <string>
#include "LineAdapterChannel.h"

#pragma warning(disable : 4996) // the classes are deprecated, and this is one of them

using namespace Microsoft::WRL;
using namespace Microsoft::WRL::Wrappers;
using namespace ABI::Windows::Foundation;
namespace Provider = ABI::Windows::ApplicationModel::Calls::Provider;

namespace
{
const LONGLONG largestPicture = 0x100000;

HRESULT
IsChosen(bool &chosen)
{
    ChannelRequest request = {};
    ChannelReply reply;
    request.Command = ChannelCallerIdApp;
    request.A = ChannelCallerIdIsChosen;
    const HRESULT hr = CallChannel(request, reply);
    chosen = SUCCEEDED(hr) && reply.A;
    return hr;
}

/*++

Routine Description:

    Reads one text of the answer. An empty one counts as not set.

--*/

HRESULT
AddText(HRESULT read,
        const HString &value,
        size_t size,
        DWORD part,
        std::wstring &text,
        DWORD &parts)
{
    if (FAILED(read))
    {
        return read;
    }
    UINT32 length = 0;
    const WCHAR *raw = value.GetRawBuffer(&length);
    std::wstring copy(raw, min(length, static_cast<UINT32>(size - 1)));
    for (WCHAR &c : copy)
    {
        if (c == channelSeparator || !c)
        {
            c = L' ';
        }
    }
    if (part != OriginCategory)
    {
        text += channelSeparator;
    }
    text += copy;
    parts |= copy.empty() ? 0 : part;
    return S_OK;
}

/*++

Routine Description:

    The path of the picture, or nothing if there is none or it is too large.

--*/

HRESULT
ReadPicture(Provider::IPhoneCallOrigin *origin,
            HString &path)
{
    ComPtr<Provider::IPhoneCallOrigin3> origin3;
    ComPtr<ABI::Windows::Storage::IStorageFile> file;
    ComPtr<ABI::Windows::Storage::IStorageItem> item;
    if (FAILED(origin->QueryInterface(IID_PPV_ARGS(&origin3))))
    {
        return S_OK;
    }
    HRESULT hr = origin3->get_DisplayPicture(&file);
    if (FAILED(hr) || !file)
    {
        return hr;
    }
    hr = file.As(&item);
    if (SUCCEEDED(hr))
    {
        hr = item->get_Path(path.GetAddressOf());
    }
    if (FAILED(hr) || !path.IsValid())
    {
        return hr;
    }
    HANDLE handle = CreateFile2(path.GetRawBuffer(nullptr), GENERIC_READ, FILE_SHARE_READ,
                                OPEN_EXISTING, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    LARGE_INTEGER size;
    const bool fits = GetFileSizeEx(handle, &size) && size.QuadPart <= largestPicture;
    CloseHandle(handle);
    return fits && wcslen(path.GetRawBuffer(nullptr)) < MAX_PATH ? S_OK : path.Set(L"");
}

/*++

Routine Description:

    Asks the user whether this app may be the caller ID app.

--*/

class AskOperation : public RuntimeClass<RuntimeClassFlags<WinRt>,
                                         IAsyncOperation<bool>,
                                         AsyncBase<IAsyncOperationCompletedHandler<bool>>>
{
    InspectableClass(IAsyncOperation<bool>::z_get_rc_name_impl(), BaseTrust)

  public:
    HRESULT
    RuntimeClassInitialize(const std::wstring &name)
    {
        m_name = name;
        return Start();
    }

    STDMETHODIMP
    put_Completed(IAsyncOperationCompletedHandler<bool> *handler) override
    {
        return PutOnComplete(handler);
    }

    STDMETHODIMP
    get_Completed(IAsyncOperationCompletedHandler<bool> **handler) override
    {
        return GetOnComplete(handler);
    }

    STDMETHODIMP
    GetResults(boolean *result) override
    {
        const HRESULT hr = CheckValidStateForResultsCall();
        *result = SUCCEEDED(hr) && m_chosen;
        return hr;
    }

  protected:
    HRESULT
    OnStart() override
    {
        AddRef();
        if (!TrySubmitThreadpoolCallback(Run, this, nullptr))
        {
            const HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
            Release();
            return hr;
        }
        return S_OK;
    }

    void
    OnClose() override
    {
    }

    void
    OnCancel() override
    {
    }

  private:
    static void CALLBACK
    Run(PTP_CALLBACK_INSTANCE instance,
        void *parameter)
    {
        AskOperation *self = static_cast<AskOperation *>(parameter);
        CallbackMayRunLong(instance);
        const HRESULT hr = self->Ask();
        if (FAILED(hr))
        {
            self->TryTransitionToError(hr);
        }
        self->FireCompletion();
        self->Release();
    }

    HRESULT
    Ask()
    {
        ChannelRequest request = {};
        ChannelReply reply;
        request.Command = ChannelCallerIdApp;
        request.A = ChannelCallerIdAsk;
        wcsncpy_s(request.Text, m_name.c_str(), _TRUNCATE);
        HRESULT hr = CallChannel(request, reply);
        if (hr != S_OK)
        {
            m_chosen = hr == S_FALSE; // the choice already
            return hr;
        }
        const std::wstring question = reply.Text;
        do
        {
            Sleep(500);
            request = {};
            request.Command = ChannelCallerIdApp;
            request.A = ChannelCallerIdDialogState;
            wcscpy_s(request.Text, question.c_str());
            hr = CallChannel(request, reply);
        } while (hr == S_OK && ContinueAsyncOperation());
        Sleep(300); // the answer gets stored
        return SUCCEEDED(hr) ? IsChosen(m_chosen) : hr;
    }

    std::wstring m_name;
    bool m_chosen = false;
};

HRESULT
IsUiThread(bool &yes)
{
    ComPtr<ABI::Windows::UI::Core::ICoreWindowStatic> windows;
    ComPtr<ABI::Windows::UI::Core::ICoreWindow> window;
    HRESULT hr =
        RoGetActivationFactory(HStringReference(RuntimeClass_Windows_UI_Core_CoreWindow).Get(),
                               IID_PPV_ARGS(&windows));
    if (SUCCEEDED(hr))
    {
        hr = windows->GetForCurrentThread(&window);
    }
    yes = SUCCEEDED(hr) && window;
    return hr;
}

/*++

Routine Description:

    The name of this app, for the question.

--*/

HRESULT
ReadAppName(std::wstring &name)
{
    ComPtr<ABI::Windows::ApplicationModel::IPackageStatics> packages;
    ComPtr<ABI::Windows::ApplicationModel::IPackage> package;
    ComPtr<ABI::Windows::ApplicationModel::IPackage2> package2;
    HString text;
    HRESULT hr = RoGetActivationFactory(
        HStringReference(RuntimeClass_Windows_ApplicationModel_Package).Get(),
        IID_PPV_ARGS(&packages));
    if (SUCCEEDED(hr))
    {
        hr = packages->get_Current(&package);
    }
    if (SUCCEEDED(hr))
    {
        hr = package.As(&package2);
    }
    if (SUCCEEDED(hr))
    {
        hr = package2->get_DisplayName(text.GetAddressOf());
    }
    if (SUCCEEDED(hr))
    {
        name = std::wstring(text.GetRawBuffer(nullptr)).substr(0, 100);
    }
    return hr;
}
} // namespace

class PhoneCallOriginManager
    : public AgileActivationFactory<Provider::IPhoneCallOriginManagerStatics,
                                    Provider::IPhoneCallOriginManagerStatics2,
                                    Provider::IPhoneCallOriginManagerStatics3>
{
    InspectableClassStatic(RuntimeClass_Windows_ApplicationModel_Calls_Provider_PhoneCallOriginManager,
                           BaseTrust)

  public:
    STDMETHODIMP
    ActivateInstance(IInspectable **object) override
    {
        *object = nullptr;
        return E_NOTIMPL;
    }

    STDMETHODIMP
    get_IsSupported(boolean *supported) override
    {
        *supported = TRUE;
        return S_OK;
    }

    STDMETHODIMP
    get_IsCurrentAppActiveCallOriginApp(boolean *active) override
    {
        bool chosen;
        const HRESULT hr = IsChosen(chosen);
        *active = chosen;
        return hr;
    }

    STDMETHODIMP
    ShowPhoneCallOriginSettingsUI() override
    {
        ComPtr<ABI::Windows::System::ILauncherStatics> launcher;
        ComPtr<IUriRuntimeClassFactory> uris;
        ComPtr<IUriRuntimeClass> uri;
        ComPtr<IAsyncOperation<bool>> operation;
        HRESULT hr = RoGetActivationFactory(
            HStringReference(RuntimeClass_Windows_System_Launcher).Get(), IID_PPV_ARGS(&launcher));
        if (SUCCEEDED(hr))
        {
            hr = RoGetActivationFactory(HStringReference(RuntimeClass_Windows_Foundation_Uri).Get(),
                                        IID_PPV_ARGS(&uris));
        }
        if (SUCCEEDED(hr))
        {
            hr = uris->CreateUri(HStringReference(L"ms-settings:phone-defaultapps").Get(), &uri);
        }
        if (SUCCEEDED(hr))
        {
            hr = launcher->LaunchUriAsync(uri.Get(), &operation);
        }
        return hr;
    }

    STDMETHODIMP
    SetCallOrigin(GUID id,
                  Provider::IPhoneCallOrigin *origin) override
    {
        ChannelRequest request = {};
        ChannelReply reply;
        ComPtr<Provider::IPhoneCallOrigin2> origin2;
        HString category, description, location, name, picture;
        std::wstring text;
        if (!origin)
        {
            return E_INVALIDARG;
        }
        HRESULT hr = AddText(origin->get_Category(category.GetAddressOf()), category, 80,
                             OriginCategory, text, request.A);
        if (SUCCEEDED(hr))
        {
            hr = AddText(origin->get_CategoryDescription(description.GetAddressOf()), description,
                         128, OriginDescription, text, request.A);
        }
        if (SUCCEEDED(hr))
        {
            hr = AddText(origin->get_Location(location.GetAddressOf()), location, 100,
                         OriginLocation, text, request.A);
        }
        if (SUCCEEDED(hr))
        {
            const bool named = SUCCEEDED(origin->QueryInterface(IID_PPV_ARGS(&origin2)));
            hr = AddText(named ? origin2->get_DisplayName(name.GetAddressOf()) : S_OK, name, 80,
                         OriginName, text, request.A);
        }
        if (SUCCEEDED(hr))
        {
            hr = AddText(ReadPicture(origin, picture), picture, MAX_PATH, OriginPicture, text,
                         request.A);
        }
        if (FAILED(hr))
        {
            return hr;
        }
        request.Command = ChannelSetCallOrigin;
        request.Line = id;
        return wcscpy_s(request.Text, text.c_str()) ? E_INVALIDARG : CallChannel(request, reply);
    }

    STDMETHODIMP
    RequestSetAsActiveCallOriginAppAsync(IAsyncOperation<bool> **operation) override
    {
        bool ui;
        std::wstring name;
        ComPtr<AskOperation> ask;
        *operation = nullptr;
        HRESULT hr = IsUiThread(ui);
        if (SUCCEEDED(hr) && !ui)
        {
            hr = E_ACCESSDENIED;
        }
        if (SUCCEEDED(hr))
        {
            hr = ReadAppName(name);
        }
        if (SUCCEEDED(hr))
        {
            hr = MakeAndInitialize<AskOperation>(&ask, name);
        }
        return SUCCEEDED(hr) ? ask.CopyTo(operation) : hr;
    }
};

ActivatableStaticOnlyFactory(PhoneCallOriginManager);

STDAPI
DllGetActivationFactory(HSTRING name,
                        IActivationFactory **factory)
{
    return Module<InProc>::GetModule().GetActivationFactory(name, factory);
}

STDAPI
DllCanUnloadNow()
{
    return Module<InProc>::GetModule().Terminate() ? S_OK : S_FALSE;
}
