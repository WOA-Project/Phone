<#
.SYNOPSIS
    Compiles the YellowPage UWP host for ARM64.

.DESCRIPTION
    Uses the installed .NET 9 SDK and the local package cache used for
    PhoneSettings. No AppX, certificate or package deployment is involved.
#>
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',

    [string]$PackageCache = $env:NUGET_PACKAGES
)

$ErrorActionPreference = 'Stop'

# The XAML compiler comes with Visual Studio; the MSBuild of the .NET SDK leaves the pages out without a word.
$msbuild = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -prerelease -find 'MSBuild\**\Bin\arm64\MSBuild.exe' |
    Select-Object -First 1
if (!$msbuild)
{
    throw 'Visual Studio with the UWP tools is required to build YellowPage.'
}

if (!$PackageCache)
{
    $caches = @(
        "$PSScriptRoot\..\..\..\..\temp\phonecheck\next\modern\packages"
        "$env:USERPROFILE\.nuget\packages"
    )

    $PackageCache = $caches | Where-Object {
        Test-Path -LiteralPath "$_\microsoft.netcore.app.runtime.win-arm64" -PathType Container
    } | Select-Object -First 1

    if (!$PackageCache)
    {
        throw 'Specify -PackageCache pointing to a .NET 9 ARM64 and UWP projection cache.'
    }
}

$PackageCache = (Resolve-Path -LiteralPath $PackageCache).Path

# All runtime packs and UWP projections are restored from the local cache.
$arguments = @(
    "$PSScriptRoot\app\YellowPage.csproj"
    '/nologo'
    '/m:1'
    '/nr:false'
    '/v:minimal'
    '/restore'
    '/p:Platform=ARM64'
    "/p:Configuration=$Configuration"
    "/p:RestorePackagesPath=$PackageCache"
    "/p:RestoreSources=$PackageCache"
    '/p:UseSharedCompilation=false'
)

& $msbuild @arguments
if ($LASTEXITCODE -ne 0)
{
    throw "YellowPage build failed ($LASTEXITCODE)."
}
