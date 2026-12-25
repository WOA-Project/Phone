<#
.SYNOPSIS
    Packs what Build.ps1 made into an .msixbundle, then unpacks it again and compares every file.

.DESCRIPTION
    Nothing is installed.

.PARAMETER Certificate
    A .pfx without a password that signs the bundle. Its subject becomes the publisher. The certificate stores stay as
    they are.

.PARAMETER Publisher
    Without a certificate. Has to be the subject of the one that will sign the bundle later, letter by letter.
#>
[CmdletBinding()]
param(
    [string]$Certificate,
    [string]$Publisher = 'CN=Placeholder',
    [version]$Version = '1.0.0.0',
    [string]$Configuration = 'Release',
    [string]$Destination = "$PSScriptRoot\build\package"
)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\..\Shared\PhoneCommon\scripts\PhoneBuild.ps1"

if ($Version.Revision -lt 0)
{
    throw 'The version needs four parts'
}
$app = "$PSScriptRoot\build\ARM64\$Configuration"
if ($Certificate)
{
    $Certificate = (Resolve-Path $Certificate).Path
    $Publisher = (Read-Signer $Certificate).Subject
}
if (!(Test-Path "$app\modules\CallsSettings.dll") -or !(Test-Path "$app\resources.pri"))
{
    throw 'Run Build.ps1 first'
}

$work = "$PSScriptRoot\build\obj\package"
foreach ($folder in $work, $Destination)
{
    New-Item -ItemType Directory -Force $folder | Out-Null
}
foreach ($folder in "$work\Assets", "$work\bundle", "$work\check")
{
    if (Test-Path $folder)
    {
        Remove-Item -Recurse -Force $folder
    }
    New-Item -ItemType Directory $folder | Out-Null
}

$manifest = [xml]::new()
$manifest.PreserveWhitespace = $true
$manifest.Load("$PSScriptRoot\package\AppxManifest.xml")
$manifest.Package.Identity.SetAttribute('Publisher', $Publisher)
$manifest.Package.Identity.SetAttribute('Version', $Version.ToString())
$manifest.Save("$work\AppxManifest.xml")

# The logos: the symbol of the Phone page.
Add-Type -AssemblyName System.Drawing
$logos = @(
    @{ Name = 'Square44x44Logo'; Size = 44 }
    @{ Name = 'Square150x150Logo'; Size = 150 }
    @{ Name = 'StoreLogo'; Size = 50 }
)
foreach ($logo in $logos)
{
    $bitmap = [Drawing.Bitmap]::new($logo.Size, $logo.Size)
    $graphics = [Drawing.Graphics]::FromImage($bitmap)
    $graphics.Clear([Drawing.Color]::FromArgb(0, 95, 184))
    $graphics.TextRenderingHint = 'AntiAlias'
    $font = [Drawing.Font]::new('Segoe MDL2 Assets', [float]($logo.Size * 0.5), [Drawing.GraphicsUnit]::Pixel)
    $format = [Drawing.StringFormat]::new()
    $format.Alignment = $format.LineAlignment = 'Center'
    $area = [Drawing.RectangleF]::new(0, 0, $logo.Size, $logo.Size)
    $graphics.DrawString([string][char]0xE717, $font, [Drawing.Brushes]::White, $area, $format)
    $bitmap.Save("$work\Assets\$($logo.Name).png")
    $graphics.Dispose()
    $bitmap.Dispose()
}

# Packed from where the files are, to save the space of a copy.
$files = [ordered]@{ 'AppxManifest.xml' = "$work\AppxManifest.xml" }
Get-ChildItem "$work\Assets" -File | ForEach-Object { $files["Assets\$($_.Name)"] = $_.FullName }
foreach ($file in Get-ChildItem $app -Recurse -File)
{
    $name = $file.FullName.Substring($app.Length + 1)
    if ($file.Extension -ne '.pdb')
    {
        $files[$name] = $file.FullName
    }
}
$name = "$($manifest.Package.Identity.Name)_$($Version)_arm64"
New-Package $files "$work\files.txt" "$work\bundle\$name.msix"
$bundle = "$Destination\$($manifest.Package.Identity.Name)_$Version.msixbundle"
Invoke-KitTool makeappx.exe bundle /o /bv $Version.ToString() /d "$work\bundle" /p $bundle

# The way back.
Invoke-KitTool makeappx.exe unbundle /o /p $bundle /d "$work\check\bundle"
Test-Package $files "$work\check\bundle\$name.msix" "$work\check\app"
$packed = [xml](Get-Content -Raw "$work\check\app\AppxManifest.xml")
if ($packed.Package.Identity.Publisher -ne $Publisher -or $packed.Package.Identity.Version -ne $Version.ToString())
{
    throw 'The manifest in the package is a different one'
}
Remove-Item -Recurse -Force "$work\check", "$work\bundle"

$signed = if ($Certificate) { Add-Signature $bundle $Certificate } else { 'not signed' }
"Packed: $bundle ($([math]::Round((Get-Item $bundle).Length / 1MB)) MB, $($files.Count) files, $signed)"
