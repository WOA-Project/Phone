<#
.SYNOPSIS
    Builds Messaging.sln for ARM64.

.DESCRIPTION
    Messaging.exe goes to build\ARM64\<Configuration>.
#>
[CmdletBinding()]
param([ValidateSet('Debug', 'Release')][string]$Configuration = 'Release')

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\..\Shared\PhoneCommon\scripts\PhoneBuild.ps1"

Invoke-PhoneBuild "$PSScriptRoot\Messaging.sln" -Configuration $Configuration -Options '/m:2'
