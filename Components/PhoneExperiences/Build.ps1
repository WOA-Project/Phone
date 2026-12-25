<#
.SYNOPSIS
    Builds PhoneExperiences.sln for ARM64: the PhoneUtil.dll of the voicemail wizard.

.DESCRIPTION
    The files go to build\ARM64\<Configuration>. Package.ps1 makes the packages of the apps.
#>
[CmdletBinding()]
param([ValidateSet('Debug', 'Release')][string]$Configuration = 'Release')

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\..\Shared\PhoneCommon\scripts\PhoneBuild.ps1"

Invoke-PhoneBuild "$PSScriptRoot\PhoneExperiences.sln" -Configuration $Configuration
