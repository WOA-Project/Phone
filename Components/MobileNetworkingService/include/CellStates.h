/*++

Module Name:

    CellStates.h

Abstract:

    The states (WNF) that CellManager publishes: their names and what they contain.

Environment:

    User mode service

--*/

#pragma once

#include <Windows.h>
#include "rilapitypes.h"

namespace CellStates
{
//
// WNF_CELL_*_CAN0 and WNF_CELL_*_CAN1. SYSTEM may publish all of them.
//
const ULONG64 ConfiguredLines[] = {0xd8a0b2ea3bdf475, 0xd8a0b2ea3bdfc75};
const ULONG64 SignalStrengthBars[] = {0xd8a0b2ea3bc1075, 0xd8a0b2ea3bd1075};
const ULONG64 SignalStrengthDetails[] = {0xd8a0b2ea3be7075, 0xd8a0b2ea3be7875};
const ULONG64 SystemType[] = {0xd8a0b2ea3bc1875, 0xd8a0b2ea3bd1875};
const ULONG64 OperatorName[] = {0xd8a0b2ea3bc3875, 0xd8a0b2ea3bd4075};
const ULONG64 RegistrationStatus[] = {0xd8a0b2ea3bc2075, 0xd8a0b2ea3bd2075};
const ULONG64 RegistrationDetails[] = {0xd8a0b2ea3bca875, 0xd8a0b2ea3bd9875};
const ULONG64 RegistrationPreferences[] = {0xd8a0b2ea3bc7c75, 0xd8a0b2ea3bd8c75};
const ULONG64 CanState[] = {0xd8a0b2ea3bc8075, 0xd8a0b2ea3bd9075};
const ULONG64 SupportedSystemTypes[] = {0xd8a0b2ea3bcb075, 0xd8a0b2ea3bda075};
const ULONG64 HomeOperator[] = {0xd8a0b2ea3bcc075, 0xd8a0b2ea3bda875};
const ULONG64 Imsi[] = {0xd8a0b2ea3be2075, 0xd8a0b2ea3be2875};
const ULONG64 CardName[] = {0xd8a0b2ea3be0075, 0xd8a0b2ea3be0875}; // of the slots
const ULONG64 PhoneNumber[] = {0xd8a0b2ea3bc6875, 0xd8a0b2ea3bd7075};
const ULONG64 AvailableOperators[] = {0xd8a0b2ea3bc5075, 0xd8a0b2ea3bd5875};
const ULONG64 ImsStatus[] = {0xd8a0b2ea3be8075, 0xd8a0b2ea3be8875};
const ULONG64 MediaPreferences[] = {0xd8a0b2ea3bea475, 0xd8a0b2ea3beac75};
const ULONG64 RadioType[] = {0xd8a0b2ea3bd0c75, 0}; // of the modem

//
// What the states contain. Readers check the size.
//
#pragma pack(push, 1)

struct LineId // as IUICCApp::GetId in CellularAPI
{
    BYTE iccId[10];
    BYTE appType; // RILUICCAPPTYPE
    BYTE appId[32];
};

struct ConfiguredLinesData
{
    DWORD size;
    DWORD slot;
    DWORD virtualRuimConfigured;
    BYTE iccId[10];
    WORD reserved;
    DWORD count;
    LineId lines[2];
    WORD reserved2;
};

#pragma pack(pop)

struct RegistrationDetailsData
{
    DWORD count;
    RILREGSTATUSINFO info[2];
};

struct SignalDetailsData
{
    DWORD count;
    RILSIGNALQUALITY quality[2];
};

struct RegistrationPreferencesData
{
    DWORD size;
    DWORD setByUser;
    RILSYSTEMSELECTIONPREFS_V2 preferences;
    DWORD reserved;
    DWORD possibleSystemTypes;
};

struct ImsiData
{
    DWORD count;
    WCHAR imsi[2][16];
};

struct CardNameData
{
    BYTE iccId[10];
    WCHAR name[17];
    WCHAR serviceProviderName[16];
};

struct HomeOperatorData
{
    DWORD count;
    RILNETWORKCODE code[2];
};

struct PhoneNumberData
{
    WCHAR number[32];
};

struct AvailableOperatorsData
{
    ULONGLONG time;
    HRESULT result;
    DWORD count;
    RILOPERATORINFO operators[16];
};

struct ImsStatusData
{
    DWORD valid;      // two of RILIMSSTATUSPARAMMASK
    DWORD services;   // RILIMSSERVICE
    DWORD systemType; // RILIMSSYSTEMTYPE
};

struct MediaPreference
{
    DWORD networks; // Media...
    RILPSMEDIACONFIGURATION configuration;
};

struct MediaPreferencesData
{
    DWORD setter;
    DWORD count;
    MediaPreference preferences[64];
};

static_assert(sizeof(LineId) == 43 && sizeof(CardNameData) == 76,
              "size");
static_assert(sizeof(ConfiguredLinesData) == 116,
              "size");
static_assert(sizeof(RILREGSTATUSINFO) == 236 && sizeof(RegistrationDetailsData) == 476,
              "size");
static_assert(sizeof(RILSIGNALQUALITY) == 28 && sizeof(SignalDetailsData) == 60,
              "size");
static_assert(sizeof(RILSYSTEMSELECTIONPREFS_V2) == 248 &&
                  sizeof(RegistrationPreferencesData) == 264,
              "size");
static_assert(sizeof(ImsiData) == 68 && sizeof(HomeOperatorData) == 68,
              "size");

static_assert(sizeof(AvailableOperatorsData) == 2768 && sizeof(MediaPreferencesData) == 776,
              "size");
static_assert(sizeof(ImsStatusData) == 12 && sizeof(PhoneNumberData) == 64,
              "size");

const DWORD CanStateRadioOn = 1;
const DWORD CanStateScanning = 2;
const DWORD CanStateSelecting = 3;
const DWORD CanStateTurningOff = 4;
const DWORD CanStateTurningOn = 5;
const DWORD CanStateRadioOff = 6;

const DWORD MediaHome = 1;
const DWORD MediaRoaming = 2;
const DWORD MediaRoamingDomestic = 4;
const DWORD MediaSetByModem = 2;

inline BOOL
IsRegistered(DWORD status)
{
    return status == RIL_REGSTAT_HOME || status == RIL_REGSTAT_ROAMING ||
           status == RIL_REGSTAT_ROAMING_DOMESTIC;
}
} // namespace CellStates
