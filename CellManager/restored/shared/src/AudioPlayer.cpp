/*++

Module Name:

    AudioPlayer.cpp

Abstract:

    Creates the player of AudioSes.dll the way PhoneTonesPlayer::_Initialize did.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Tones.h"
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace
{
const CLSID CLSID_AudioPlayerFacade = {
    0xdad220c1, 0xb1a2, 0x43a8, {0x8b, 0x11, 0x51, 0xc3, 0xef, 0xf0, 0x50, 0x53}};

//
// The interface got a new id somewhere between 23595 and 25951. Its first method, the only one
// that is used, stayed the same.
//
const IID IID_AudioPlayerFacade = {
    0x4d19ad40, 0x4049, 0x4c52, {0xaa, 0x2a, 0x84, 0xe4, 0xe5, 0x2e, 0x9e, 0xc2}};
const IID IID_AudioPlayerFacadeOld = {
    0x21d4fba9, 0x6c76, 0x4aca, {0xb6, 0x94, 0x48, 0xc7, 0xc6, 0x7f, 0x61, 0xdb}};
const IID IID_AudioPlayer = {
    0x81ef556b, 0xa13d, 0x4f0c, {0xb8, 0x8e, 0x5e, 0xde, 0xd8, 0x37, 0x50, 0xf7}};

struct PlayerOptions
{
    DWORD Size;
    DWORD Category;
    BYTE Defaults[36]; // of the phone service
    DWORD Flags;
    BYTE Rest[256];
};
static_assert((sizeof(PlayerOptions) == 304) && (offsetof(PlayerOptions, Flags) == 44), "PlayerOptions");

const PlayerOptions Options = {sizeof(PlayerOptions),
                               6,
                               {0xd9, 0x3f, 0xef, 0xa9, 0x40, 0x42, 0x5e, 0x45, 0xa4, 0xd5, 0xf2, 0xb3,
                                0x30, 0x18, 0x87, 0xb2, 0x00, 0x00, 0x01, 0x00, 0x28, 0x00, 0x00, 0x00,
                                0xf4, 0x01, 0x00, 0x00, 0x10, 0x27, 0x00, 0x00, 0xfa, 0x00, 0x00, 0x00},
                               15};

struct IAudioPlayerFacade : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE CreateAudioPlayer(REFIID iid, void **player, const PlayerOptions *options) = 0;
};
}

HRESULT CreateAudioPlayer(IAudioPlayer **player)
{
    *player = nullptr;

    //
    // Stays loaded, sounds can outlive the line.
    //
    static const HMODULE module = LoadLibraryExW(L"AudioSes.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto getClass = (module != nullptr) ? reinterpret_cast<LPFNGETCLASSOBJECT>(reinterpret_cast<void *>(
                                                    GetProcAddress(module, "DllGetClassObject")))
                                              : nullptr;
    if (getClass == nullptr)
    {
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }

    ComPtr<IClassFactory> factory;
    HRESULT hr = getClass(CLSID_AudioPlayerFacade, IID_PPV_ARGS(&factory));
    if (FAILED(hr))
    {
        return hr;
    }

    ComPtr<IAudioPlayerFacade> facade;
    hr = factory->CreateInstance(nullptr, IID_AudioPlayerFacade,
                                 reinterpret_cast<void **>(facade.ReleaseAndGetAddressOf()));
    if (hr == E_NOINTERFACE)
    {
        hr = factory->CreateInstance(nullptr, IID_AudioPlayerFacadeOld,
                                     reinterpret_cast<void **>(facade.ReleaseAndGetAddressOf()));
    }
    return SUCCEEDED(hr) ? facade->CreateAudioPlayer(IID_AudioPlayer, reinterpret_cast<void **>(player), &Options)
                         : hr;
}
