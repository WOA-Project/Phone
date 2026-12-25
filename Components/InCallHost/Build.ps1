<#
.SYNOPSIS
    Builds InCallHost.sln for ARM64.

.DESCRIPTION
    InCallHost.exe and the original modules it hosts go to build\ARM64\<Configuration>.
#>
[CmdletBinding()]
param([ValidateSet('Debug', 'Release')][string]$Configuration = 'Release')

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\..\Shared\PhoneCommon\scripts\PhoneBuild.ps1"

Invoke-PhoneBuild "$PSScriptRoot\InCallHost.sln" -Configuration $Configuration
