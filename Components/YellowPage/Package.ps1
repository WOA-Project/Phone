<#
.SYNOPSIS
    Packs Nearby Numbers for ARM64. Run Build.ps1 first. Nothing is installed.

.DESCRIPTION
    The manifest is the original one, adapted for desktop activation. The pages and texts are compiled by
    Build.ps1 from app\Xaml and app\Strings.
#>
[CmdletBinding()]
param(
    [string]$Certificate,
    [string]$Identity = 'DuoWOA.NearbyNumbers',
    [string]$Publisher = 'CN=Placeholder',
    [version]$Version = '10.1505.21483.0',
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Release'
)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\..\Shared\PhoneCommon\scripts\PhoneBuild.ps1"

$identity = $Identity
$output = "$PSScriptRoot\build\ARM64\$Configuration"
$work = "$PSScriptRoot\build\obj\package-$Configuration"
if (Test-Path $work) { Remove-Item -Recurse -Force $work }
New-Item -ItemType Directory -Force $work, "$PSScriptRoot\build\package" | Out-Null
if ($Certificate) { $Publisher = (Read-Signer (Resolve-Path $Certificate).Path).Subject }

$manifest = [xml]::new()
$manifest.PreserveWhitespace = $true
$manifest.Load("$PSScriptRoot\native\original\AppxManifest.xml")
$package = $manifest.Package
foreach ($node in @($package.ChildNodes | Where-Object LocalName -in 'PhoneIdentity', 'Metadata'))
{
    [void]$package.RemoveChild($node)
}
$package.SetAttribute('IgnorableNamespaces', 'uap')
$package.Identity.SetAttribute('Name', $identity)
$package.Identity.SetAttribute('Publisher', $Publisher)
$package.Identity.SetAttribute('Version', $Version.ToString())
$package.Identity.SetAttribute('ProcessorArchitecture', 'arm64')
$package.Properties.PublisherDisplayName = 'DuoWOA'
foreach ($node in @($package.Dependencies.ChildNodes | Where-Object LocalName -eq 'PackageDependency'))
{
    [void]$package.Dependencies.RemoveChild($node)
}
$family = $package.Dependencies.TargetDeviceFamily
$family.SetAttribute('Name', 'Windows.Desktop')
$family.SetAttribute('MinVersion', '10.0.17763.0')
$family.SetAttribute('MaxVersionTested', '10.0.26100.0')
$package.Applications.Application.SetAttribute('EntryPoint', 'YellowPageUAP.App')
$manifest.Save("$work\AppxManifest.xml")

# The index the build made (pages, pictures, texts), under the name of the package.
$pri = "$output\YellowPage.pri"
$makepri = Get-KitTool makepri.exe
Push-Location $work
try
{
    & $makepri createconfig /cf config.xml /dq en-US /pv 10.0.0 /o | Out-Null; if ($LASTEXITCODE) { throw 'makepri failed' }
    $config = [xml](Get-Content -Raw config.xml)
    [void]$config.resources.RemoveChild($config.resources.SelectSingleNode('packaging'))
    $index = $config.resources.index
    $index.startIndexAt = 'resources.pri'
    foreach ($item in @($index.SelectNodes('indexer-config')))
    {
        if ($item.type -ne 'PRI') { [void]$index.RemoveChild($item) }
    }
    $config.Save("$work\index.xml")

    Copy-Item $pri "$work\resources.pri"
    & $makepri dump /if resources.pri /dt schema /of original.xml /o | Out-Null; if ($LASTEXITCODE) { throw 'makepri failed' }
    $schema = [xml](Get-Content -Raw original.xml)
    $map = $schema.SelectSingleNode('//ResourceMap')
    $map.SetAttribute('name', $identity)
    $map.SetAttribute('uniqueName', "ms-appx://$identity/")
    $schema.Save("$work\schema.xml")
    & $makepri versioned /if schema.xml /pr $work /cf index.xml /of renamed.pri /o | Out-Null; if ($LASTEXITCODE) { throw 'makepri failed' }
}
finally
{
    Pop-Location
}

$files = [ordered]@{ 'AppxManifest.xml' = "$work\AppxManifest.xml"; 'resources.pri' = "$work\renamed.pri" }
foreach ($file in Get-ChildItem $output -Recurse -File)
{
    $name = $file.FullName.Substring($output.Length + 1)
    if ($file.Extension -ne '.pdb' -and $name -notin 'YellowPage.pri', 'resources.pri', 'AppxManifest.xml')
    {
        $files[$name] = $file.FullName
    }
}

$msix = "$PSScriptRoot\build\package\$($identity)_$($Version)_arm64.msix"
New-Package $files "$work\files.txt" $msix
Test-Package $files $msix "$work\check"
Remove-Item -Recurse -Force "$work\check"
$signed = if ($Certificate) { Add-Signature $msix $Certificate } else { 'not signed' }
"Packed: $msix ($($files.Count) files, $signed)"
