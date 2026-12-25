/*++

Module Name:

    Tones.cpp

Abstract:

    The tones the provider asks for, and the sounds at the end of a call. The old service played
    them through its sound events (ms-winsoundevent:Ringback and so on), and Phoneutil.dll of that
    build still knows which one each country uses.

    The sounds come with the AudioCoreExt driver package. They are read from where it registers
    them and go to the communications device. Digits, and any sound that is not registered, are
    made here.

Environment:

    User mode, ARM64. Runs inside the phone service

--*/

#include "Adapter.h"
#include <math.h>
#include <mmsystem.h>

namespace
{
const UINT rate = 16000;
const DWORD toneLimit = 180000; // no network lets a phone ring for longer
const DWORD endLimit = 10000;   // that of the busy timer in the old service
const double pi = 3.14159265358979323846;

struct Player
{
    SRWLOCK Lock = SRWLOCK_INIT;
    HANDLE Stop = nullptr, Thread = nullptr;
    bool End = false; // what plays is the end of a call
} g_player;

struct Sequence
{
    HANDLE Stop;
    std::vector<short> Samples;
    bool Repeat;
    DWORD Limit;
};

/*++

Routine Description:

    Two sines with short ramps, so that they start and end without a click, then silence.

--*/

void
Append(std::vector<short> &samples,
       double low,
       double high,
       UINT on,
       UINT off)
{
    const size_t count = static_cast<size_t>(on) * rate / 1000,
                 ramp = min(count / 2, static_cast<size_t>(rate / 200));
    for (size_t i = 0; i < count; i++)
    {
        double value = sin(2 * pi * low * i / rate) + (high ? sin(2 * pi * high * i / rate) : 0);
        const size_t edge = min(i, count - 1 - i);
        if (ramp && edge < ramp)
        {
            value *= static_cast<double>(edge) / ramp;
        }
        samples.push_back(static_cast<short>(value * 6000));
    }
    samples.insert(samples.end(), static_cast<size_t>(off) * rate / 1000, 0);
}

DWORD WINAPI
Play(void *parameter)
{
    Sequence *sequence = static_cast<Sequence *>(parameter);
    WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, rate, rate * 2, 2, 16, 0};
    WAVEHDR header = {};
    HWAVEOUT out = nullptr;
    HANDLE done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    MMRESULT error =
        done ? waveOutOpen(&out, WAVE_MAPPER, &format, reinterpret_cast<DWORD_PTR>(done), 0,
                           CALLBACK_EVENT | WAVE_MAPPED_DEFAULT_COMMUNICATION_DEVICE)
             : MMSYSERR_NOMEM;
    if (!error)
    {
        header.lpData = reinterpret_cast<LPSTR>(sequence->Samples.data());
        header.dwBufferLength = static_cast<DWORD>(sequence->Samples.size() * sizeof(short));
        if (sequence->Repeat)
        {
            header.dwFlags = WHDR_BEGINLOOP | WHDR_ENDLOOP;
            header.dwLoops = INFINITE;
        }
        error = waveOutPrepareHeader(out, &header, sizeof(header));
        if (!error)
        {
            error = waveOutWrite(out, &header, sizeof(header));
        }
        HANDLE events[] = {sequence->Stop, done};
        const ULONGLONG start = GetTickCount64();
        while (!error && !(header.dwFlags & WHDR_DONE))
        {
            const ULONGLONG passed = GetTickCount64() - start;
            if (passed >= sequence->Limit ||
                WaitForMultipleObjects(2, events, FALSE,
                                       static_cast<DWORD>(sequence->Limit - passed)) !=
                    WAIT_OBJECT_0 + 1)
            {
                break;
            }
        }
        waveOutReset(out);
        waveOutUnprepareHeader(out, &header, sizeof(header));
        waveOutClose(out);
    }
    if (error)
    {
        Log("tone: %u", error);
    }
    if (done)
    {
        CloseHandle(done);
    }
    CloseHandle(sequence->Stop);
    delete sequence;
    return 0;
}

/*++

Routine Description:

    Reads a wave file as mono samples of our rate.

--*/

bool
ReadWave(LPCWSTR path,
         std::vector<short> &samples)
{
    HANDLE file =
        CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        return false;
    }
    std::vector<BYTE> data;
    LARGE_INTEGER size;
    DWORD read = 0;
    if (GetFileSizeEx(file, &size) && size.QuadPart >= 12 && size.QuadPart <= 16 * 1024 * 1024)
    {
        data.resize(static_cast<size_t>(size.QuadPart));
        if (!ReadFile(file, data.data(), static_cast<DWORD>(data.size()), &read, nullptr))
        {
            read = 0;
        }
    }
    CloseHandle(file);
    if (read < 12 || read != data.size() || memcmp(data.data(), "RIFF", 4) ||
        memcmp(data.data() + 8, "WAVE", 4))
    {
        return false;
    }

    PCMWAVEFORMAT format = {};
    const BYTE *sound = nullptr;
    size_t length = 0;
    for (size_t place = 12; place + 8 <= data.size() && !sound;)
    {
        DWORD chunk;
        CopyMemory(&chunk, data.data() + place + 4, sizeof(chunk));
        const size_t left = data.size() - place - 8, here = min(static_cast<size_t>(chunk), left);
        if (!memcmp(data.data() + place, "fmt ", 4) && here >= sizeof(format))
        {
            CopyMemory(&format, data.data() + place + 8, sizeof(format));
        }
        else if (!memcmp(data.data() + place, "data", 4))
        {
            sound = data.data() + place + 8;
            length = here;
        }
        place += 8 + here + (here & 1);
    }
    const UINT channels = format.wf.nChannels, bytes = format.wBitsPerSample / 8;
    if (!sound || format.wf.wFormatTag != WAVE_FORMAT_PCM || !channels || channels > 8 ||
        (format.wBitsPerSample != 8 && format.wBitsPerSample != 16) ||
        format.wf.nSamplesPerSec < 4000 || format.wf.nSamplesPerSec > 192000)
    {
        return false;
    }

    const size_t frames = length / (channels * bytes);
    auto frame = [&](size_t index)
    {
        int sum = 0;
        for (UINT channel = 0; channel < channels; channel++)
        {
            const BYTE *p = sound + (index * channels + channel) * bytes;
            sum += bytes == 1 ? (*p - 128) * 256 : static_cast<short>(p[0] | p[1] << 8);
        }
        return sum / static_cast<int>(channels);
    };
    const size_t count =
        static_cast<size_t>(static_cast<UINT64>(frames) * rate / format.wf.nSamplesPerSec);
    samples.reserve(count);
    for (size_t i = 0; i < count; i++)
    {
        const UINT64 place = static_cast<UINT64>(i) * format.wf.nSamplesPerSec;
        const size_t index = static_cast<size_t>(place / rate);
        const int first = frame(index), second = index + 1 < frames ? frame(index + 1) : first;
        samples.push_back(static_cast<short>(first + static_cast<INT64>(second - first) *
                                                         static_cast<int>(place % rate) /
                                                         static_cast<int>(rate)));
    }
    return !samples.empty();
}

/*++

Routine Description:

    Ends what is playing, with the lock held.

--*/

void
StopPlaying()
{
    if (g_player.Thread)
    {
        SetEvent(g_player.Stop);
        CloseHandle(g_player.Stop);
        CloseHandle(g_player.Thread);
        g_player.Stop = g_player.Thread = nullptr;
    }
    g_player.End = false;
}

/*++

Routine Description:

    Plays the sequence in place of what is playing, and frees it.

--*/

void
StartPlaying(Sequence *sequence,
             bool end)
{
    AcquireSRWLockExclusive(&g_player.Lock);
    StopPlaying();
    if (!sequence->Samples.empty())
    {
        g_player.Stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (g_player.Stop &&
            DuplicateHandle(GetCurrentProcess(), g_player.Stop, GetCurrentProcess(),
                            &sequence->Stop, 0, FALSE, DUPLICATE_SAME_ACCESS))
        {
            g_player.Thread = CreateThread(nullptr, 0, Play, sequence, 0, nullptr);
            if (!g_player.Thread)
            {
                CloseHandle(sequence->Stop);
            }
        }
        if (g_player.Thread)
        {
            g_player.End = end;
            sequence = nullptr; // the thread frees it
        }
        else if (g_player.Stop)
        {
            CloseHandle(g_player.Stop);
            g_player.Stop = nullptr;
        }
    }
    ReleaseSRWLockExclusive(&g_player.Lock);
    delete sequence;
}

/*++

Routine Description:

    The sound of a country: 1 is busy, 2 is ringback. As _GetLocalized3GPPInCallTone.

--*/

std::wstring
CountrySound(int type,
             DWORD country)
{
    typedef HRESULT(STDAPICALLTYPE * ToneFunction)(int, UINT, LPWSTR, UINT);
    const ToneFunction find =
        reinterpret_cast<ToneFunction>(PhoneUtilFunction("Get3GPPInCallToneForTypeAndMcc"));
    WCHAR name[256] = {};
    if (find && SUCCEEDED(find(type, country, name, ARRAYSIZE(name))) && name[0])
    {
        return name;
    }
    return type == 1 ? L"busytone" : L"Ringback";
}
} // namespace

/*++

Routine Description:

    Reads a registered sound the way its script plays it: a marks where to repeat from, p plays,
    w and a number wait that many seconds, r repeats. All scripts of calls repeat from the start.

Return Value:

    false if the sound is not registered, is switched off or cannot be read.

--*/

bool
LoadEventSound(LPCWSTR name,
               std::vector<short> &samples,
               bool &repeat)
{
    static const WCHAR scheme[] = L"ms-winsoundevent:";
    if (!_wcsnicmp(name, scheme, ARRAYSIZE(scheme) - 1))
    {
        name += ARRAYSIZE(scheme) - 1;
    }
    const std::wstring key = std::wstring(L"SOFTWARE\\Microsoft\\EventSounds\\Sounds\\") + name;
    WCHAR path[MAX_PATH], script[128];
    DWORD disabled = 0, size = sizeof(disabled);
    samples.clear();
    repeat = false;
    if (!*name || (!RegGetValueW(HKEY_LOCAL_MACHINE, key.c_str(), L"Disabled", RRF_RT_REG_DWORD,
                                 nullptr, &disabled, &size) &&
                   disabled))
    {
        return false;
    }
    size = sizeof(path);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key.c_str(), L"Sound", RRF_RT_REG_SZ, nullptr, path,
                     &size))
    {
        return false;
    }
    size = sizeof(script);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key.c_str(), L"Script", RRF_RT_REG_SZ, nullptr, script,
                     &size))
    {
        wcscpy_s(script, L"p");
    }

    std::vector<short> sound;
    if (!ReadWave(path, sound))
    {
        Log("tone: %ls cannot be read", path);
        return false;
    }
    const size_t most = 60 * rate;
    for (const WCHAR *p = script; *p && !repeat;)
    {
        const WCHAR step = towlower(*p++);
        if (step == L'p' && samples.size() + sound.size() <= most)
        {
            samples.insert(samples.end(), sound.begin(), sound.end());
        }
        else if (step == L'w')
        {
            WCHAR *next;
            const double seconds = wcstod(p, &next);
            p = next;
            if (seconds > 0 && seconds <= 60)
            {
                samples.insert(samples.end(),
                               min(static_cast<size_t>(seconds * rate), most - samples.size()), 0);
            }
        }
        else if (step == L'r')
        {
            repeat = true;
        }
    }
    return !samples.empty();
}

/*++

Routine Description:

    The sound event of a tone notification; empty for digits and for the ones that only stop.

--*/

std::wstring
ToneSoundName(int tone,
              DWORD country)
{
    switch (tone)
    {
    case 5:
        return CountrySound(2, country);
    case 6:
        return L"Reorder";
    case 7:
        return L"busycdma";
    case 8:
        return L"callwaiting";
    case 9:
        return L"PingRing";
    case 10:
        return L"Pip";
    }
    return std::wstring();
}

/*++

Routine Description:

    The sound event for the end of a call. Only a busy line and a network that cannot connect the
    call have one.

--*/

std::wstring
EndSoundName(DWORD reason,
             DWORD country)
{
    switch (reason)
    {
    case 1:
        return CountrySound(1, country);
    case 9:
        return L"congestion";
    case 23:
        return L"Reorder";
    }
    return std::wstring();
}

/*++

Routine Description:

    The samples of a tone notification; false if it only ends what is playing. Zero times take
    the default of the original: 250 ms on and 150 ms off.

--*/

bool
MakeTone(int tone,
         LPCWSTR digits,
         int on,
         int off,
         std::vector<short> &samples,
         bool &repeat)
{
    static const WCHAR keys[] = L"123A456B789C*0#D";
    static const double rows[] = {697, 770, 852, 941}, columns[] = {1209, 1336, 1477, 1633};
    auto digit = [&](WCHAR key, UINT length, UINT pause)
    {
        const WCHAR *place = key ? wcschr(keys, towupper(key)) : nullptr;
        if (place)
        {
            Append(samples, rows[(place - keys) / 4], columns[(place - keys) % 4], length, pause);
        }
    };
    samples.clear();
    repeat = false;
    switch (tone)
    {
    case 2: // one digit, until it is stopped
        if (digits)
        {
            digit(*digits, 1000, 0);
        }
        repeat = true;
        break;
    case 4: // several digits
        on = on > 0 ? min(on, 5000) : 250;
        off = off > 0 ? min(off, 5000) : 150;
        for (int i = 0; digits && digits[i] && i < 64; i++)
        {
            digit(digits[i], on, off);
        }
        break;
    case 5: // the other side rings
        Append(samples, 440, 480, 2000, 4000);
        repeat = true;
        break;
    case 7: // busy
        for (int i = 0; i < 4; i++)
        {
            Append(samples, 480, 620, 500, 500);
        }
        break;
    case 6: // reorder
        for (int i = 0; i < 8; i++)
        {
            Append(samples, 480, 620, 250, 250);
        }
        break;
    case 8: // a waiting call
        for (int i = 0; i < 2; i++)
        {
            Append(samples, 440, 0, 300, 700);
        }
        break;
    case 9:
        Append(samples, 440, 480, 500, 0);
        break; // ping ring
    case 10:
        Append(samples, 480, 0, 100, 0);
        break; // pip
    }
    return !samples.empty();
}

/*++

Routine Description:

    Every notification ends the one before it, as in the original (1 and 3 do nothing else).

--*/

void
PlayTone(int tone,
         LPCWSTR digits,
         int on,
         int off,
         DWORD country)
{
    Sequence *sequence = new Sequence{};
    sequence->Limit = toneLimit;
    if (!LoadEventSound(ToneSoundName(tone, country).c_str(), sequence->Samples, sequence->Repeat))
    {
        MakeTone(tone, digits, on, off, sequence->Samples, sequence->Repeat);
    }
    StartPlaying(sequence, false);
}

/*++

Routine Description:

    Tells that the call did not get through. Other reasons end without a sound.

--*/

void
PlayEndSound(DWORD reason,
             DWORD country)
{
    const std::wstring name = EndSoundName(reason, country);
    if (name.empty())
    {
        return;
    }
    Sequence *sequence = new Sequence{};
    sequence->Limit = endLimit;
    if (!LoadEventSound(name.c_str(), sequence->Samples, sequence->Repeat))
    {
        MakeTone(reason == 1 ? 7 : 6, nullptr, 0, 0, sequence->Samples, sequence->Repeat);
    }
    StartPlaying(sequence, true);
}

void
StopEndSound()
{
    AcquireSRWLockExclusive(&g_player.Lock);
    if (g_player.End)
    {
        StopPlaying();
    }
    ReleaseSRWLockExclusive(&g_player.Lock);
}

void
PlayTransferSound()
{
    Sequence *sequence = new Sequence{};
    sequence->Limit = endLimit;
    if (LoadEventSound(L"TransferComplete", sequence->Samples, sequence->Repeat))
    {
        StartPlaying(sequence, false);
    }
    else
    {
        delete sequence;
    }
}
