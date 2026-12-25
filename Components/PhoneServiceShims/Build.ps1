<#
.SYNOPSIS
    Builds PhoneServiceShims.sln for ARM32 and ARM64.

.DESCRIPTION
    The shims link no C runtime and have no entry point.
    The DLLs go to build\ARM\<Configuration> and build\ARM64\<Configuration>.

.PARAMETER EwdkRoot
    The Enterprise WDK 16299 that the released DLLs come from. It is found by itself if it is mounted.
    Without one, Visual Studio builds them.
#>
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Release',
    [string]$EwdkRoot
)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\..\Shared\PhoneCommon\scripts\PhoneBuild.ps1"

if (!$EwdkRoot)
{
    $EwdkRoot = Find-Ewdk
}
foreach ($platform in 'ARM', 'ARM64')
{
    Invoke-PhoneBuild "$PSScriptRoot\PhoneServiceShims.sln" -Configuration $Configuration -Platform $platform -EwdkRoot $EwdkRoot
}
