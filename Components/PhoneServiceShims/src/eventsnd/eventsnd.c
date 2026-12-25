/*++

Module Name:

    eventsnd.c

Abstract:

    Plays the sound of an emergency alert, or of any other event.

    The original plays it with functions of winmmbase.dll that Windows no longer has, and pauses
    and fades other sounds through the phone's audio service. This one only plays it.

    The sounds are where the phone has them, in SOFTWARE\\Microsoft\\EventSounds\\Sounds:
        Sound     - path of a .wav file
        Disabled  - 1: no sound

Environment:

    User mode, ARM and ARM64. Built without the C runtime

--*/

#include <windows.h>
#include <mmsystem.h>

#define SOUNDS_KEY L"SOFTWARE\\Microsoft\\EventSounds\\Sounds"
#define EMERGENCY_KEY SOUNDS_KEY L"\\ECBM"

#define PLAY_TO_THE_END 0x1

#define TAG(a, b, c, d) ((DWORD)(a) | (DWORD)(b) << 8 | (DWORD)(c) << 16 | (DWORD)(d) << 24)

static HANDLE StopEvent;

/*++

Routine Description:

    The event that StopEventSounds sets. PlaySoundW cannot be stopped from another thread while it
    waits itself for the end of a sound.

--*/

static HANDLE
GetStopEvent(void)
{
    HANDLE Event = StopEvent;

    if (Event == NULL)
    {
        Event = CreateEventW(NULL, TRUE, FALSE, NULL);
        if (Event != NULL && InterlockedCompareExchangePointer(&StopEvent, Event, NULL) != NULL)
        {
            CloseHandle(Event);
            Event = StopEvent;
        }
    }

    return Event;
}

/*++

Routine Description:

    How long a .wav file plays, in milliseconds. 0: it is not one

--*/

static DWORD
GetSoundLength(const WCHAR *File)
{
    HANDLE Handle;
    DWORD Header[3];
    DWORD Chunk[2];
    DWORD Read;
    DWORD Length = 0;
    WAVEFORMATEX Format;

    Handle = CreateFileW(File, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (Handle == INVALID_HANDLE_VALUE)
    {
        return 0;
    }

    Format.nAvgBytesPerSec = 0;
    if (ReadFile(Handle, Header, sizeof(Header), &Read, NULL) && Read == sizeof(Header) &&
        Header[0] == TAG('R', 'I', 'F', 'F') && Header[2] == TAG('W', 'A', 'V', 'E'))
    {
        while (ReadFile(Handle, Chunk, sizeof(Chunk), &Read, NULL) && Read == sizeof(Chunk))
        {
            LARGE_INTEGER Skip;

            if (Chunk[0] == TAG('d', 'a', 't', 'a'))
            {
                if (Format.nAvgBytesPerSec != 0)
                {
                    Length = MulDiv(Chunk[1] & MAXLONG, 1000, Format.nAvgBytesPerSec & MAXLONG);
                }

                break;
            }

            Skip.QuadPart = (LONGLONG)Chunk[1] + (Chunk[1] & 1);
            if (Chunk[0] == TAG('f', 'm', 't', ' ') && Chunk[1] >= sizeof(PCMWAVEFORMAT))
            {
                if (!ReadFile(Handle, &Format, sizeof(PCMWAVEFORMAT), &Read, NULL) ||
                    Read != sizeof(PCMWAVEFORMAT))
                {
                    break;
                }

                Skip.QuadPart -= sizeof(PCMWAVEFORMAT);
            }

            if (!SetFilePointerEx(Handle, Skip, NULL, FILE_CURRENT))
            {
                break;
            }
        }
    }

    CloseHandle(Handle);
    return (LONG)Length > 0 ? Length : 0;
}

static DWORD
ReadNumber(HKEY Key,
           const WCHAR *SubKey,
           const WCHAR *Value)
{
    DWORD Number = 0;
    DWORD Size = sizeof(Number);

    if (RegGetValueW(Key, SubKey, Value, RRF_RT_REG_DWORD, NULL, &Number, &Size) != ERROR_SUCCESS)
    {
        return 0;
    }

    return Number;
}

/*++

Routine Description:

    Plays a sound.

Arguments:

    Name - of the event, a key below SOUNDS_KEY

    VoiceText - a sound that says who it is about. Not used

    File - plays this one instead, if there is one

    Flags - PLAY_TO_THE_END: returns when the sound is over

    Finished - event to set when it is over. Not if this fails: the caller cleans up itself then

--*/

HRESULT WINAPI
PlayEventSound(const WCHAR *Name,
               const WCHAR *VoiceText,
               const WCHAR *File,
               DWORD Flags,
               HANDLE Finished)
{
    WCHAR Path[MAX_PATH];
    HKEY Sounds;
    LSTATUS Status = ERROR_FILE_NOT_FOUND;
    BOOL Silent = FALSE;

    UNREFERENCED_PARAMETER(VoiceText);

    if (Name == NULL)
    {
        return E_POINTER;
    }

    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, SOUNDS_KEY, 0, KEY_READ, &Sounds) == ERROR_SUCCESS)
    {
        DWORD Size = sizeof(Path);

        Silent = ReadNumber(Sounds, Name, L"Disabled") != 0;
        Status = RegGetValueW(Sounds, Name, L"Sound", RRF_RT_REG_SZ, NULL, Path, &Size);
        RegCloseKey(Sounds);
    }

    if (File == NULL || File[0] == L'\0')
    {
        File = Path;
    }
    else
    {
        Status = ERROR_SUCCESS;
    }

    if (!Silent)
    {
        if (Status != ERROR_SUCCESS)
        {
            return HRESULT_FROM_WIN32(Status);
        }

        HANDLE Stop = GetStopEvent();
        DWORD Length = GetSoundLength(File);

        if (Stop == NULL)
        {
            return E_OUTOFMEMORY;
        }

        ResetEvent(Stop);
        if (Length == 0 || !PlaySoundW(File, NULL, SND_FILENAME | SND_NODEFAULT | SND_ASYNC))
        {
            return E_FAIL;
        }

        if ((Flags & PLAY_TO_THE_END) != 0)
        {
            WaitForSingleObject(Stop, Length);
        }
    }

    if (Finished != NULL)
    {
        SetEvent(Finished);
    }

    return S_OK;
}

HRESULT WINAPI
StopEventSounds(void)
{
    HANDLE Stop = GetStopEvent();

    if (Stop != NULL)
    {
        SetEvent(Stop);
    }

    return PlaySoundW(NULL, NULL, 0) ? S_OK : E_FAIL;
}

/*++

Routine Description:

    Whether the phone waits for the emergency services to call back.

--*/

BOOL WINAPI
GetECBMState(void)
{
    return ReadNumber(HKEY_LOCAL_MACHINE, EMERGENCY_KEY, NULL) != 0;
}
