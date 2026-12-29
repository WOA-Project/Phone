<#
.SYNOPSIS
    Builds what the restored packages need besides the original files, and puts it into them.
#>
[CmdletBinding()]
param([ValidateSet('Debug', 'Release')][string]$Configuration = 'Release', [string]$EwdkRoot)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\..\Phone\Shared\PhoneCommon\scripts\PhoneBuild.ps1"
if (!$EwdkRoot) { $EwdkRoot = Find-Ewdk }

function Build-Module([string]$Project, [string]$Module, [string[]]$Packages) {
    Invoke-PhoneBuild "$PSScriptRoot\$Project" -Configuration $Configuration -EwdkRoot $EwdkRoot
    $folder = Join-Path (Split-Path "$PSScriptRoot\$Project") 'build'
    $file = Get-ChildItem $folder, "$PSScriptRoot\..\build" -Recurse -Filter $Module -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime | Select-Object -Last 1
    foreach ($package in $Packages) {
        New-Item "$PSScriptRoot\$package\arm64" -ItemType Directory -Force | Out-Null
        Copy-Item $file.FullName "$PSScriptRoot\$package\arm64"
    }
}

Build-Module 'shared\LineFactoryShim.vcxproj' 'LineFactoryShim.dll' '19564-ImsLines', '19569-CellularLines'
Build-Module '19564-MessageUpkeep\MessageUpkeep.vcxproj' 'MessageUpkeep.dll' '19564-MessageUpkeep'
Build-Module '20150-OperatorMetadata\OperatorMetadata.vcxproj' 'OperatorMetadata.exe' '20150-OperatorMetadata'
Build-Module '20206-HotspotStandby\HotspotStandby.vcxproj' 'HotspotStandby.exe' '20206-HotspotStandby'
Build-Module '25346-PreferCellular\PreferCellular.vcxproj' 'PreferCellular.exe' '25346-PreferCellular'
Build-Module '25300-CallAudio\CallAudio.vcxproj' 'CallAudio.dll' '25300-CallAudio'
Build-Module '26052-MobileDiagnostics\MobileDiagnostics.vcxproj' 'MobileDiagnostics.dll' '26052-MobileDiagnostics'
Build-Module '26052-MobileDiagnostics\MobileDiagnosticsSetup.vcxproj' 'MobileDiagnosticsSetup.exe' '26052-MobileDiagnostics'
Build-Module '25346-PhoneClasses\PhoneClasses.vcxproj' 'PhoneClasses.dll' '25346-PhoneClasses'
Build-Module '25346-PhoneClasses\PhoneClassesSetup.vcxproj' 'PhoneClassesSetup.exe' '25346-PhoneClasses'
Build-Module '26100-CallNotice\CallNotice.vcxproj' 'CallNotice.dll' '26100-CallNotice'
Build-Module '26100-CallNotice\CallNoticeSetup.vcxproj' 'CallNoticeSetup.exe' '26100-CallNotice'
Build-Module 'PhoneSettingsAccess\PhoneSettingsAccess.vcxproj' 'PhoneSettingsAccess.exe' 'PhoneSettingsAccess'
Build-Module '25164-VoicemailEvent\VoicemailEventSetup.vcxproj' 'VoicemailEventSetup.exe' '25164-VoicemailEvent'
Build-Module 'PhoneOm\PhoneOm.vcxproj' 'PhoneOm.dll' 'PhoneOm'
Build-Module '18912-ModemSettings\ModemSettings.vcxproj' 'ModemSettings.dll' '18912-ModemSettings'
Build-Module '18912-ModemSettings\ModemSettingsSetup.vcxproj' 'ModemSettingsSetup.exe' '18912-ModemSettings'
Build-Module '18912-MessageRoute\MessageRoute.vcxproj' 'MessageRoute.dll' '18912-MessageRoute'
Build-Module '18912-MessageRoute\MessageRouteSetup.vcxproj' 'MessageRouteSetup.exe' '18912-MessageRoute'
