<#
.SYNOPSIS
    Builds CellularLineAdapter.sln for ARM64.

.DESCRIPTION
    CellularLineAdapter.dll goes to build\ARM64\<Configuration>.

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
Invoke-PhoneBuild "$PSScriptRoot\CellularLineAdapter.sln" -Configuration $Configuration -EwdkRoot $EwdkRoot
