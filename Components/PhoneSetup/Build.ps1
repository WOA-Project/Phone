<#
.SYNOPSIS
    Builds PhoneSetup.sln for ARM64.

.DESCRIPTION
    PhoneSetup.exe goes to build\ARM64\<Configuration>. It needs nothing but Windows.
#>
[CmdletBinding()]
param([ValidateSet('Debug', 'Release')][string]$Configuration = 'Release')

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\..\Shared\PhoneCommon\scripts\PhoneBuild.ps1"

Invoke-PhoneBuild "$PSScriptRoot\PhoneSetup.sln" -Configuration $Configuration
