<#
.SYNOPSIS
    Builds CallsSettingsHost.sln for ARM64.

.DESCRIPTION
    The app goes to build\ARM64\<Configuration>, with the original setting DLLs of the native folder, our PhoneOm.dll and
    the texts in its modules folder. Package.ps1 makes the package.
#>
[CmdletBinding()]
param([ValidateSet('Debug', 'Release')][string]$Configuration = 'Release')

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\..\Shared\PhoneCommon\scripts\PhoneBuild.ps1"

Invoke-PhoneBuild "$PSScriptRoot\CallsSettingsHost.sln" -Configuration $Configuration -Options '/restore'
