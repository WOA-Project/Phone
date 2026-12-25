<#
.SYNOPSIS
    Builds MobileNetworkingService.sln for ARM64.

.DESCRIPTION
    The files go to build\ARM64\<Configuration>.
#>
[CmdletBinding()]
param([ValidateSet('Debug', 'Release')][string]$Configuration = 'Release')

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\..\Shared\PhoneCommon\scripts\PhoneBuild.ps1"

Invoke-PhoneBuild "$PSScriptRoot\MobileNetworkingService.sln" -Configuration $Configuration
