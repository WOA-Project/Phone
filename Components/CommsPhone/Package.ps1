<#
.SYNOPSIS
    Packs what Build.ps1 made into build\package, then unpacks it again and compares every file.

.DESCRIPTION
    Nothing is installed.

.PARAMETER Certificate
    A .pfx without a password. Its subject becomes the publisher. The certificate stores stay as they are.

.PARAMETER PhoneOm
    The PhoneOm.dll for the package, by default the one that Shared\PhoneOm built. CellularLineAdapter.dll on the device
    has to be built from the same source.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Certificate,
    [version]$Version = '1.0.0.0',
    [string]$PhoneOm = "$PSScriptRoot\..\..\Shared\PhoneOm\build\ARM64\Release\PhoneOm.dll",
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Release'
)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\..\Shared\PhoneCommon\scripts\PhoneBuild.ps1"

$native = "$PSScriptRoot\native"
$work = "$PSScriptRoot\build\obj\package-$Configuration"
New-Item -ItemType Directory -Force $work, "$PSScriptRoot\build\package" | Out-Null
$Certificate = (Resolve-Path $Certificate).Path

# The manifest
$manifest = [xml]::new()
$manifest.PreserveWhitespace = $true
$manifest.Load("$PSScriptRoot\package\AppxManifest.xml")
$package = $manifest.Package
$package.Identity.SetAttribute('Publisher', (Read-Signer $Certificate).Subject)
$package.Identity.SetAttribute('Version', $Version.ToString())

$texts = Get-Content -Raw "$native\texts.json" | ConvertFrom-Json -AsHashtable
$others = $texts.Keys | ForEach-Object { $_.Split('|')[1] } | Where-Object { $_ -and $_ -ne 'en-US' } | Sort-Object -Unique
$languages = @('en-US') + @($others)
$resources = $package.ChildNodes | Where-Object LocalName -eq 'Resources'
foreach ($language in $languages)
{
    $entry = $manifest.CreateElement('Resource', $package.NamespaceURI)
    $entry.SetAttribute('Language', $language)
    [void]$resources.AppendChild($entry)
}
$manifest.Save("$work\AppxManifest.xml")
$name = $package.Identity.GetAttribute('Name')

# The pages, pictures and texts
python -I "$PSScriptRoot\tools\Resources.py" write (Get-KitTool makepri.exe) $native $name "$work\pri" "$work\resources.pri"
if ($LASTEXITCODE)
{
    throw 'resources.pri was not made'
}

# The package
$files = [ordered]@{
    'AppxManifest.xml' = "$work\AppxManifest.xml"
    'resources.pri'    = "$work\resources.pri"
    'CallsApp.exe'     = "$PSScriptRoot\build\ARM64\$Configuration\CallsApp.exe"
    'PhoneOm.dll'      = (Resolve-Path $PhoneOm).Path
}
foreach ($file in Get-ChildItem "$native\files" -Recurse -File)
{
    $files[$file.FullName.Substring("$native\files".Length + 1)] = $file.FullName
}

$output = "$PSScriptRoot\build\package\$($name)_$($Version)_arm64.msix"
New-Package $files "$work\files.txt" $output
Test-Package $files $output "$work\check"
Remove-Item -Recurse -Force "$work\check"
"Packed: $output ($($files.Count) files, $($languages.Count) languages, $(Add-Signature $output $Certificate))"
