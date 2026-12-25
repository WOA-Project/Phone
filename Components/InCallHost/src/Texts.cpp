/*++

Module Name:

    Texts.cpp

Abstract:

    "Text reply" sends one of the prepared texts, or opens a new message. The phone has two
    functions for it in MessagingSmsTransport.dll. Desktop Windows does not have that file, and
    without it the reply is lost and the call keeps ringing. Here a text goes out through the
    SMS functions of Windows. If they have no SIM that can send it, the app for sms: links opens
    with the text in it. If there is none either, the reply fails and the call keeps ringing.

Environment:

    User mode, ARM64

--*/

#include "Texts.h"
#include "Compat.h"
#include "Links.h"
#include "LineAdapterChannel.h"
#include <memory>
#include <string>
#include <winrt/Windows.ApplicationModel.Calls.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Devices.Sms.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>

using namespace winrt;
using namespace Windows::Devices::Sms;

namespace
{
void (*g_report)(const wchar_t *);
GUID g_line;

std::wstring
Address(const wchar_t *number,
        const wchar_t *text)
{
    std::wstring address = std::wstring(L"sms:") + number;
    if (text)
    {
        address += L"?body=" + std::wstring(Windows::Foundation::Uri::EscapeComponent(text));
    }
    return address;
}

/*++

Routine Description:

    The SIM of the line. With more than one it has to be certain, as the text costs money there.

--*/

SmsDevice2
FindDevice(GUID const &line)
{
    SmsDevice2 only{nullptr};
    std::wstring modem;
    const auto devices = Windows::Devices::Enumeration::DeviceInformation::FindAllAsync(
                             SmsDevice2::GetDeviceSelector())
                             .get();
    if (devices.Size() > 1)
    {
        if (const auto found = Windows::ApplicationModel::Calls::PhoneLine::FromIdAsync(line).get())
        {
            modem = found.TransportDeviceId();
        }
    }
    for (auto const &entry : devices)
    {
        const auto device = SmsDevice2::FromId(entry.Id());
        if (!device || device.DeviceStatus() != SmsDeviceStatus::Ready)
        {
            continue;
        }
        if (devices.Size() == 1 ||
            (!modem.empty() && !_wcsicmp(device.ParentDeviceId().c_str(), modem.c_str())))
        {
            only = device;
        }
    }
    return only;
}

//
// Sending takes seconds, and the caller holds the lock of the call window. So it only waits for the
// answer whether there is somebody to send it.
//
struct Reply
{
    GUID Line;
    std::wstring Number, Text;
    HANDLE Found;
    bool Can;

    ~Reply()
    {
        CloseHandle(Found);
    }
};

DWORD WINAPI
Send(void *parameter)
{
    const std::unique_ptr<std::shared_ptr<Reply>> holder(
        static_cast<std::shared_ptr<Reply> *>(parameter));
    Reply &reply = **holder;
    bool sent = false, found = false;
    init_apartment();
    try
    {
        const SmsDevice2 device = FindDevice(reply.Line);
        found = reply.Can = device != nullptr;
        SetEvent(reply.Found);
        if (device)
        {
            SmsTextMessage2 message;
            message.To(reply.Number);
            message.Body(reply.Text);
            sent = device.SendMessageAndGetResultAsync(message).get().IsSuccessful();
        }
    }
    catch (...)
    {
    }
    SetEvent(reply.Found);
    if (found && !sent)
    {
        OpenLink(Address(reply.Number.c_str(), reply.Text.c_str())); // for another try by hand
    }
    uninit_apartment();
    return 0;
}

HRESULT WINAPI
SendText(int,
         const wchar_t *number,
         const wchar_t *text)
{
    if (!number || !*number || !text)
    {
        return E_INVALIDARG;
    }
    if (g_report)
    {
        g_report((std::wstring(L"text ") + number + L" " + text).c_str());
        return S_OK;
    }
    //
    // For the caller ID app, as from the phone service of 19564
    //
    ChannelRequest told = {};
    ChannelReply ignored;
    told.Command = ChannelTextReplied;
    if (!wcscpy_s(told.Text, std::wstring(number).substr(0, 63).c_str()))
    {
        CallChannel(told, ignored);
    }
    try
    {
        const auto reply = std::make_shared<Reply>(
            g_line, number, text, CreateEventW(nullptr, TRUE, FALSE, nullptr), false);
        auto parameter = std::make_unique<std::shared_ptr<Reply>>(reply);
        if (HANDLE thread = reply->Found
                                ? CreateThread(nullptr, 0, Send, parameter.get(), 0, nullptr)
                                : nullptr)
        {
            parameter.release();
            CloseHandle(thread);
            if (WaitForSingleObject(reply->Found, 3000) == WAIT_OBJECT_0 && reply->Can)
            {
                return S_OK;
            }
        }
        return OpenLink(Address(number, text)) ? S_OK : E_FAIL;
    }
    catch (...)
    {
        return to_hresult();
    }
}

HRESULT WINAPI
ComposeText(const wchar_t *number)
{
    try
    {
        return OpenLink(Address(number ? number : L"", nullptr)) ? S_OK : E_FAIL;
    }
    catch (...)
    {
        return to_hresult();
    }
}

//
// Gives the number of the SIM of a line, for the function that sends. That one takes the line
// itself here.
//
struct Converter
{
    virtual HRESULT __stdcall
    QueryInterface(REFIID,
                   void **)
    {
        return E_NOINTERFACE;
    }

    virtual ULONG __stdcall
    AddRef()
    {
        return 2;
    }

    virtual ULONG __stdcall
    Release()
    {
        return 1;
    }

    virtual HRESULT __stdcall
    F3()
    {
        return E_NOTIMPL;
    }

    virtual HRESULT __stdcall
    F4()
    {
        return E_NOTIMPL;
    }

    virtual HRESULT __stdcall
    F5()
    {
        return E_NOTIMPL;
    }

    virtual HRESULT __stdcall
    F6()
    {
        return E_NOTIMPL;
    }

    virtual HRESULT __stdcall
    F7()
    {
        return E_NOTIMPL;
    }

    virtual HRESULT __stdcall
    F8()
    {
        return E_NOTIMPL;
    }

    virtual HRESULT __stdcall
    F9()
    {
        return E_NOTIMPL;
    }

    virtual HRESULT __stdcall
    SimOfLine(const GUID *line,
              int *sim)
    {
        g_line = *line;
        *sim = 0;
        return S_OK;
    }

    virtual HRESULT __stdcall
    F11()
    {
        return E_NOTIMPL;
    }

    virtual HRESULT __stdcall
    F12()
    {
        return E_NOTIMPL;
    }

    virtual HRESULT __stdcall
    F13()
    {
        return E_NOTIMPL;
    }

    virtual HRESULT __stdcall
    F14()
    {
        return E_NOTIMPL;
    }

    virtual HRESULT __stdcall
    F15()
    {
        return E_NOTIMPL;
    }

    virtual HRESULT __stdcall
    F16()
    {
        return E_NOTIMPL;
    }

    virtual HRESULT __stdcall
    F17()
    {
        return E_NOTIMPL;
    }

    virtual HRESULT __stdcall
    Close()
    {
        return S_OK;
    }
} g_converter;

HRESULT WINAPI
CreateConverter(void **converter)
{
    *converter = &g_converter;
    return S_OK;
}
} // namespace

void
PatchTexts(HMODULE module)
{
    if (!module)
    {
        return;
    }
    PatchLateImport(module, "MessagingMultiSimConverter_CreateInstanceWithPhoneOM",
                    &CreateConverter);
    PatchLateImport(module, "SendTextMessage", &SendText);
    PatchLateImport(module, "LaunchComposeNewTextMessage", &ComposeText);
}

void
SetTestTexts(void (*report)(const wchar_t *text))
{
    g_report = report;
}
