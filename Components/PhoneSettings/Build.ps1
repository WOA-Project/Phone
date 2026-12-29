<#
.SYNOPSIS
    Builds PhoneSettings.sln for ARM64.

.DESCRIPTION
    The app goes to build\ARM64\<Configuration>, with the original setting DLLs of the native folder, PhoneOm.dll of
    CellManager\restored and the texts in its modules folder. Package.ps1 makes the package.
#>
[CmdletBinding()]
param([ValidateSet('Debug', 'Release')][string]$Configuration = 'Release')

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\..\Shared\PhoneCommon\scripts\PhoneBuild.ps1"

# WebView2 can otherwise select the SDK host's x64 runtime for an ARM64 app.
Invoke-PhoneBuild "$PSScriptRoot\PhoneSettings.sln" -Configuration $Configuration -Options '/restore', '/p:EffectivePlatform=arm64'
