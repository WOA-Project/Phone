/*++

Module Name:

    WindowsProfile.cpp

Abstract:

    Adds the two phonebook attributes to a Windows RFCOMM provider and
    undoes partial changes if registration of an attribute fails.

--*/

#include "Profile.h"
#include "WindowsProfile.h"
#include <robuffer.h>
#include <cstring>
#include <new>
#include <utility>

namespace phonebook
{
namespace
{
using Microsoft::WRL::ComPtr;
using namespace ABI::Windows::Devices::Bluetooth::Rfcomm;
using namespace ABI::Windows::Storage::Streams;
using Attributes = ABI::Windows::Foundation::Collections::IMap<UINT32, IBuffer *>;

HRESULT Failure(HRESULT hr) noexcept
{
    return FAILED(hr) ? hr : E_UNEXPECTED;
}

//
// Copies an encoded SDP attribute into a Windows Runtime buffer.
//
HRESULT Encode(IBufferFactory *factory, const Bytes& data, ComPtr<IBuffer>& buffer)
{
    if (data.empty() || data.size() > INT32_MAX)
    {
        return E_INVALIDARG;
    }

    const auto length = static_cast<UINT32>(data.size());
    HRESULT hr = factory->Create(length, buffer.GetAddressOf());
    if (hr != S_OK || !buffer)
    {
        return Failure(hr);
    }

    UINT32 capacity = 0;
    hr = buffer->get_Capacity(&capacity);
    if (hr != S_OK || capacity < length)
    {
        return Failure(hr);
    }

    ComPtr<::Windows::Storage::Streams::IBufferByteAccess> access;
    hr = buffer.As(&access);
    if (hr != S_OK || !access)
    {
        return Failure(hr);
    }

    byte *target = nullptr;
    hr = access->Buffer(&target);
    if (hr != S_OK || !target)
    {
        return Failure(hr);
    }

    std::memcpy(target, data.data(), length);
    return buffer->put_Length(length);
}

//
// Checks the complete service identifier before changing the raw
// attributes of the provider.
//
HRESULT Prepare(IRfcommServiceProvider *provider, IBufferFactory *factory)
{
    if (!provider || !factory)
    {
        return E_POINTER;
    }

    ComPtr<IRfcommServiceId> id;
    HRESULT hr = provider->get_ServiceId(&id);
    if (hr != S_OK || !id)
    {
        return Failure(hr);
    }

    constexpr GUID pse{ServiceId, 0, 0x1000, {0x80, 0, 0, 0x80, 0x5f, 0x9b, 0x34, 0xfb}};
    GUID actual{};
    hr = id->get_Uuid(&actual);
    if (hr != S_OK)
    {
        return Failure(hr);
    }

    if (actual != pse)
    {
        return E_INVALIDARG;
    }

    ComPtr<Attributes> attributes;
    hr = provider->get_SdpRawAttributes(&attributes);
    if (hr != S_OK || !attributes)
    {
        return Failure(hr);
    }

    //
    // Prepare both values before the first change. Windows supplies
    // the service class list (0001) and the protocol descriptors (0004).
    //
    constexpr std::uint16_t keys[]{0x0009, 0x0314};
    ComPtr<IBuffer> values[2];

    for (unsigned i = 0; i != 2; ++i)
    {
        hr = Encode(factory, ServiceAttribute(keys[i]), values[i]);
        if (hr != S_OK)
        {
            return Failure(hr);
        }
    }

    for (auto key : keys)
    {
        boolean exists = false;
        hr = attributes->HasKey(key, &exists);
        if (hr != S_OK)
        {
            return Failure(hr);
        }

        if (exists)
        {
            return HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);
        }
    }

    for (unsigned i = 0; i != 2; ++i)
    {
        boolean replaced = false;
        hr = attributes->Insert(keys[i], values[i].Get(), &replaced);
        if (hr != S_OK || replaced)
        {
            //
            // Both slots were absent. Even a failed insertion might have
            // changed its slot. Remove only attempted keys, in reverse order.
            //
            for (unsigned n = i + 1; n; --n)
            {
                const auto undo = attributes->Remove(keys[n - 1]);
                if (undo != S_OK && undo != E_BOUNDS)
                {
                    hr = Failure(undo);
                }
            }

            return Failure(hr);
        }
    }

    return S_OK;
}
}

//
// Return ownership to the caller only if both attributes were installed.
//
HRESULT ConfigureProfile(ComPtr<IRfcommServiceProvider>& candidate, IBufferFactory *buffers) noexcept
{
    auto provider = std::move(candidate);

    try
    {
        const auto hr = Prepare(provider.Get(), buffers);
        if (hr == S_OK)
        {
            candidate = std::move(provider);
        }

        return hr;
    }
    catch (const std::bad_alloc&)
    {
        return E_OUTOFMEMORY;
    }
    catch (...)
    {
        return E_UNEXPECTED;
    }
}
}
