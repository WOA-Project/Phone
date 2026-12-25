<#
.SYNOPSIS
    Builds CallerIdManager.sln for all apps on an ARM64 phone.

.DESCRIPTION
    build\ARM64\<Configuration>\CallerIdManager.dll is for ARM64 and x64 apps, build\Win32\<Configuration>\CallerIdManager32.dll for x86 apps.
#>
[CmdletBinding()]
param([ValidateSet('Debug', 'Release')][string]$Configuration = 'Release')

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\..\Shared\PhoneCommon\scripts\PhoneBuild.ps1"

foreach ($platform in 'ARM64', 'x86')
{
    Invoke-PhoneBuild "$PSScriptRoot\CallerIdManager.sln" -Configuration $Configuration -Platform $platform
}
