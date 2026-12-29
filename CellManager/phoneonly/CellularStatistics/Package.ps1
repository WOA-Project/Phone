<#
.SYNOPSIS
    Packs the cellular statistics app of Phone 19041 into an .msix, then unpacks it again and compares every file.

.DESCRIPTION
    Nothing is installed or signed. Windows only installs the package once it is signed, by the owner of the certificate
    whose subject is the publisher.

.PARAMETER Publisher
    Has to be the subject of the certificate that will sign the package, letter by letter.
#>
[CmdletBinding()]
param([Parameter(Mandatory)][string]$Publisher, [string]$Destination = "$PSScriptRoot\build\package")

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\..\..\Phone\Shared\PhoneCommon\scripts\PhoneBuild.ps1"

$app = "$PSScriptRoot\app"
$work = "$PSScriptRoot\build\obj"
New-Item -ItemType Directory -Force $work, $Destination | Out-Null
$Destination = (Resolve-Path -LiteralPath $Destination).Path

$manifest = [xml]::new()
$manifest.PreserveWhitespace = $true
$manifest.Load("$app\AppxManifest.xml")
$identity = $manifest.Package.Identity
if ($identity.ProcessorArchitecture -cne 'arm64')
{
    throw 'The statistics executable requires an ARM64 package'
}
$identity.SetAttribute('Publisher', $Publisher)
$manifest.Save("$work\AppxManifest.xml")

# Keep the MakeAppx mapping portable. Its directory and the working directory agree.
$files = [ordered]@{ 'AppxManifest.xml' = 'AppxManifest.xml' }
foreach ($file in Get-ChildItem -LiteralPath $app -Recurse -File)
{
    $name = [IO.Path]::GetRelativePath($app, $file.FullName)
    if ($name -ne 'AppxManifest.xml')
    {
        $files[$name] = [IO.Path]::GetRelativePath($work, $file.FullName)
    }
}
if ($files.Count -ne 56)
{
    throw "Expected 56 files from Phone 19041, found $($files.Count)"
}

$name = "$($identity.Name)_$($identity.Version)_arm64.msix"
$package = Join-Path $Destination $name
$scratch = (New-Item -ItemType Directory -Path (Join-Path $work ([IO.Path]::GetRandomFileName()))).FullName
Push-Location -LiteralPath $work
try
{
    New-Package $files "$work\files.txt" "$scratch\$name"
    Test-Package $files "$scratch\$name" "$scratch\check"

    # Test-Package checks the other 55 files. Ignore XML formatting changes only.
    $expected = [xml]::new()
    $expected.Load("$work\AppxManifest.xml")
    $packed = [xml]::new()
    $packed.Load("$scratch\check\AppxManifest.xml")
    if ($packed.DocumentElement.OuterXml -cne $expected.DocumentElement.OuterXml)
    {
        throw 'The manifest changed during packaging'
    }
    Copy-Item -LiteralPath "$scratch\$name" -Destination $package -Force
}
finally
{
    Pop-Location
    Remove-Item -LiteralPath $scratch -Recurse -Force
}
"Packed: $package ($($files.Count) files, not signed)"
