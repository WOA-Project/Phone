<#
.SYNOPSIS
    Builds the phone components, one after the other.

.DESCRIPTION
    Every component puts its files in its own build folder. The script stops at the first one that fails.

.PARAMETER Component
    Only these. PhoneOm is always built first, because others contain it.

.PARAMETER EwdkRoot
    The Enterprise WDK 16299 for the DLLs that need it. Without it all drives are searched.
#>
[CmdletBinding()]
param(
    [ValidateSet(
        'DesktopShims',
        'PhoneServiceShims',
        'PhoneSetup',
        'CellularLineAdapter',
        'CallerIdManager',
        'MobileNetworkingService',
        'PhoneExperiences',
        'InCallHost',
        'CommsPhone',
        'Messaging',
        'CallsSettingsHost'
    )]
    [string[]]$Component,
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Release',
    [string]$EwdkRoot
)

$ErrorActionPreference = 'Stop'
if (!$Component)
{
    $Component = $MyInvocation.MyCommand.Parameters['Component'].Attributes.ValidValues
}
$needEwdk = 'DesktopShims', 'PhoneServiceShims', 'CellularLineAdapter'

Write-Host '== PhoneOm'
& "$PSScriptRoot\Shared\PhoneOm\Build.ps1" -Configuration $Configuration

foreach ($name in $Component)
{
    Write-Host "== $name"
    $options = @{ Configuration = $Configuration }
    if ($EwdkRoot -and $name -in $needEwdk)
    {
        $options.EwdkRoot = $EwdkRoot
    }
    & "$PSScriptRoot\Components\$name\Build.ps1" @options
}
