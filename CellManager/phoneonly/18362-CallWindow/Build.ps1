# Build the desktop host and its app-local services. No installation or logon registration.
[CmdletBinding()]
param([ValidateSet('Debug', 'Release')][string]$Configuration = 'Release', [string]$EwdkRoot)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\..\..\Phone\Shared\PhoneCommon\scripts\PhoneBuild.ps1"
Invoke-PhoneBuild "$PSScriptRoot\..\ShellHost\ShellHost.vcxproj" -Configuration $Configuration -EwdkRoot $EwdkRoot
