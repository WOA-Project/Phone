/*++

Module Name:

    RingtonePlayer.h

Abstract:

    Plays the ringtone and the short sounds of a call with the sound player of audioses.dll. Objects
    180063b78 (32 bytes, table 18007bfa0) and 180063c10 (80 bytes, table 18007bf80), which are one here.

Environment:

    User mode, ARM64

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>

struct __declspec(uuid("6b2d7214-9447-4c35-bcca-f7eabc240039")) __declspec(novtable) IRingtonePlayer : IUnknown
{
    //
    // The name of a sound event of the system. What played before is let go, not stopped.
    //
    virtual HRESULT STDMETHODCALLTYPE PlayEvent(PCWSTR sound) = 0;                          //  3  180062bc0

    //
    // sound: event or file. ringtone: the ringtone of the caller, may be null or empty. voiceText: "Call from
    // ...", spoken with the ringtone if the user wants that, may be null.
    //
    virtual HRESULT STDMETHODCALLTYPE Ring(PCWSTR sound, PCWSTR ringtone, PCWSTR voiceText) = 0; //  4  180062c80
    virtual HRESULT STDMETHODCALLTYPE Stop() = 0;                                           //  5  180062d70

    //
    // The short sound when the user answered or rejected a call
    //
    virtual HRESULT STDMETHODCALLTYPE PlayCallResponse() = 0;                               //  6  180062e30
};

HRESULT CreateRingtonePlayer(IRingtonePlayer **player);                                     // 1800629b0
