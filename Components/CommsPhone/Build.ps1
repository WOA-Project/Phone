<#
.SYNOPSIS
    Builds CommsPhone.sln for ARM64.

.DESCRIPTION
    CallsApp.exe goes to build\ARM64\<Configuration>.
#>
[CmdletBinding()]
param([ValidateSet('Debug', 'Release')][string]$Configuration = 'Release')

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\..\Shared\PhoneCommon\scripts\PhoneBuild.ps1"

Invoke-PhoneBuild "$PSScriptRoot\CommsPhone.sln" -Configuration $Configuration
