<#
.SYNOPSIS
    Builds PhoneOm.sln for ARM64.

.DESCRIPTION
    PhoneOm.dll goes to build\ARM64\<Configuration>.
#>
[CmdletBinding()]
param([ValidateSet('Debug', 'Release')][string]$Configuration = 'Release')

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\PhoneCommon\scripts\PhoneBuild.ps1"

Invoke-PhoneBuild "$PSScriptRoot\PhoneOm.sln" -Configuration $Configuration -EwdkRoot (Find-Ewdk)
