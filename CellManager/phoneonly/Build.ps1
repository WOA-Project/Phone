<#
.SYNOPSIS
    Builds what the phone-only packages need besides the original files, and puts it into them.
#>
[CmdletBinding()]
param([ValidateSet('Debug', 'Release')][string]$Configuration = 'Release', [string]$EwdkRoot)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\..\Phone\Shared\PhoneCommon\scripts\PhoneBuild.ps1"
if (!$EwdkRoot) { $EwdkRoot = Find-Ewdk }

# The retired service replacement is excluded. Keep the recovered library under build.
Invoke-PhoneBuild "$PSScriptRoot\AudioPolicy\VolumeGroups.vcxproj" -Configuration $Configuration -EwdkRoot $EwdkRoot
Invoke-PhoneBuild "$PSScriptRoot\CellManagerUI\CellDialogs.vcxproj" -Configuration $Configuration -EwdkRoot $EwdkRoot
Invoke-PhoneBuild "$PSScriptRoot\BluetoothPhonebook\Phonebook.vcxproj" -Configuration $Configuration -EwdkRoot $EwdkRoot

Invoke-PhoneBuild "$PSScriptRoot\ConnectivityRedundancy\ConnectivityRedundancySetup.vcxproj" -Configuration $Configuration -EwdkRoot $EwdkRoot
$file = Get-ChildItem "$PSScriptRoot\ConnectivityRedundancy\build" -Recurse -Filter 'ConnectivityRedundancySetup.exe' |
    Sort-Object LastWriteTime | Select-Object -Last 1
Copy-Item $file.FullName "$PSScriptRoot\ConnectivityRedundancy\arm64"

Invoke-PhoneBuild "$PSScriptRoot\18362-UiccDatastore\UiccDatastoreSetup.vcxproj" -Configuration $Configuration -EwdkRoot $EwdkRoot
New-Item -ItemType Directory -Force "$PSScriptRoot\18362-UiccDatastore\arm64" | Out-Null
Copy-Item "$PSScriptRoot\18362-UiccDatastore\build\ARM64\$Configuration\UiccDatastoreSetup.exe" "$PSScriptRoot\18362-UiccDatastore\arm64"
