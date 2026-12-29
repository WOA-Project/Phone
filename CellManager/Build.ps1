<#
.SYNOPSIS
    Builds CellManager.sln for ARM64.

.DESCRIPTION
    The service and the filter driver go to build\ARM64\<Configuration>, and to the arm64 folder next to their INF.

.PARAMETER EwdkRoot
    The Enterprise WDK 16299 to build with. It is found by itself if it is mounted.
    Without one, Visual Studio builds them.
#>
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Release',
    [string]$EwdkRoot
)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\Phone\Shared\PhoneCommon\scripts\PhoneBuild.ps1"

if (!$EwdkRoot)
{
    $EwdkRoot = Find-Ewdk
}
Invoke-PhoneBuild "$PSScriptRoot\CellManager.sln" -Configuration $Configuration -EwdkRoot $EwdkRoot

Invoke-PhoneBuild "$PSScriptRoot\filter\CellManagerFilter.vcxproj" -Configuration $Configuration -EwdkRoot $EwdkRoot

$outDir = "$PSScriptRoot\build\ARM64\$Configuration"
foreach ($file in @{ Name = 'CellManager.dll'; Package = 'package' }, @{ Name = 'CellManagerFilter.sys'; Package = 'filter\package' })
{
    $packageDir = "$PSScriptRoot\$($file.Package)\arm64"
    New-Item -ItemType Directory -Force $packageDir | Out-Null
    Copy-Item "$outDir\$($file.Name)" $packageDir
}
