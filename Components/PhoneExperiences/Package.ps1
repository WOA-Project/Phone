<#
.SYNOPSIS
    Packs each app of the native folder into an .msix, then unpacks it again and compares every file.

.DESCRIPTION
    Take the executables, pages and localized resources directly from the original packages.
    Adapt the manifest for desktop activation and add the voicemail libraries. Run Build.ps1 first.

.PARAMETER PhoneOm
    The PhoneOm.dll for the voicemail wizard, by default the one that Shared\PhoneOm built. LineFactoryShim.dll of
    the line packages on the device has to be built from the same source.

.PARAMETER Certificate
    A .pfx without a password that signs the packages. Its subject becomes the publisher. The certificate stores stay as
    they are.
#>
[CmdletBinding()]
param(
    [string]$PhoneOm = "$PSScriptRoot\..\..\Shared\PhoneOm\build\ARM64\Release\PhoneOm.dll",
    [string]$Certificate,
    [string]$Publisher = 'CN=Placeholder',
    [version]$Version = '1.0.6.3',
    [string]$Modules = "$PSScriptRoot\native",
    [string]$Destination = "$PSScriptRoot\build\package",
    [string]$Configuration = 'Release'
)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\..\Shared\PhoneCommon\scripts\PhoneBuild.ps1"

function Edit-Bytes
{
    <#
    .SYNOPSIS
        Replaces bytes, written in hexadecimal, that have to be there the given number of times.
    #>
    param([string]$Data, [string]$Old, [string]$New, [int]$Count = 1)

    $found = [regex]::Matches($Data, "(?<=^(?:..)*)$Old")
    if ($found.Count -ne $Count)
    {
        throw 'This is not the known page'
    }
    for ($i = $Count - 1; $i -ge 0; $i--)
    {
        $Data = $Data.Remove($found[$i].Index, $Old.Length).Insert($found[$i].Index, $New)
    }
    $Data
}

function Repair-DialerPage
{
    <#
    .SYNOPSIS
        Puts the call buttons of the emergency dialer in a row of their own, and lets them fill it.

    .DESCRIPTION
        The page has both buttons in a panel. It gives the row below the keypad to the buttons, where that has no effect,
        instead of to the panel, so they lay on top of Cancel, no wider than their text. Now the panel is a grid in that
        row: the RTT button is as wide as its text, and Call takes the rest.

        The compiled page has to keep its size. The room comes from names that only the designer used.
    #>
    param([string]$Source, [string]$Target)

    $bytes = [IO.File]::ReadAllBytes($Source)
    $start = [Convert]::ToHexString($bytes).IndexOf('58424600') / 2
    $size = 12 + [BitConverter]::ToInt32($bytes, $start + 4) + [BitConverter]::ToInt32($bytes, $start + 8)
    $page = [Convert]::ToHexString($bytes, $start, $size)

    $row = '1A5C830404000000'
    $first = '138882' + '140100' + '0E051D00' + '0C0403000000'     # the list of buttons, and the RTT button
    $second = '140100' + '0E052200' + '0C0404000000'               # Call
    $columns = '135A83' + '142C80' + '1A5F8007000000000000803F' + '2108' + '142C80' + '2108' + '02'

    $page = Edit-Bytes $page ('14E181' + '1AC2830B810201000000' + $first + $row) ('14BA81' + $row + $columns + $first)
    $page = Edit-Bytes $page ($second + $row) ($second + '1A59830401000000')
    $page = Edit-Bytes $page '030300010000006400' ''                # xmlns:d
    $page = Edit-Bytes $page '030400020000006D006300' ''            # xmlns:mc

    # The code is now four bytes shorter, so the address of xmlns:d, which nothing uses any more, gets two characters.
    $address = 'http://schemas.microsoft.com/expression/blend/2008'
    $old, $new = foreach ($text in $address, "$address--")
    {
        [Convert]::ToHexString([BitConverter]::GetBytes($text.Length) + [Text.Encoding]::Unicode.GetBytes($text))
    }
    $page = [Convert]::FromHexString((Edit-Bytes $page $old $new))

    $names = [BitConverter]::ToInt32($page, 4) + 4
    [BitConverter]::GetBytes($names).CopyTo($page, 4)
    [BitConverter]::GetBytes([BitConverter]::ToInt32($page, 8) - 4).CopyTo($page, 8)
    foreach ($table in 1..5)
    {
        [BitConverter]::GetBytes([BitConverter]::ToInt32($page, 20 + 8 * $table) + 4).CopyTo($page, 20 + 8 * $table)
    }
    $end = 12 + $names + 8
    [BitConverter]::GetBytes([BitConverter]::ToInt32($page, $end) - 4).CopyTo($page, $end)

    if ($page.Length -ne $size)
    {
        throw 'The page changed its size'
    }
    $page.CopyTo($bytes, $start)
    [IO.File]::WriteAllBytes($Target, $bytes)
}

function Repair-ToolkitPage
{
    <#
    .SYNOPSIS
        Takes the height limit from the input boxes of SIM Toolkit.

    .DESCRIPTION
        The page allows 10 pixels, so only the upper edge of the box could be seen.
    #>
    param([string]$Source, [string]$Target)

    $page = [Convert]::ToHexString([IO.File]::ReadAllBytes($Source))
    $page = Edit-Bytes $page '1A8E810300002041' '1A8E81030000807F' 2
    [IO.File]::WriteAllBytes($Target, [Convert]::FromHexString($page))
}

function Convert-Manifest
{
    <#
    .SYNOPSIS
        Writes the manifest of an app the way desktop Windows installs it.
    #>
    param([string]$App, [string]$Source, [string]$Target)

    $manifest = [xml]::new()
    $manifest.PreserveWhitespace = $true
    $manifest.Load($Source)
    $package = $manifest.Package

    # The name has to stay: the pages load their parts from ms-appx://<name>.
    if ($package.Identity.Name -ne $App)
    {
        throw "The manifest is that of $($package.Identity.Name)"
    }
    $package.Identity.SetAttribute('Publisher', $Publisher)
    $package.Identity.SetAttribute('Version', $Version.ToString())
    $package.Identity.SetAttribute('ProcessorArchitecture', 'arm64')
    $package.Identity.RemoveAttribute('ResourceId')
    [void]$package.RemoveChild($package.PhoneIdentity)

    $family = $package.Dependencies.TargetDeviceFamily
    $family.SetAttribute('MinVersion', '10.0.18362.0')
    $family.SetAttribute('MaxVersionTested', '10.0.18362.0')

    $application = $package.Applications.Application
    switch ($App)
    {
        'SimSecUX'
        {
            # ms-oobenetwork belongs to the network page of Windows setup on desktop. The page does not read the address
            # anyway, only the arguments of a normal start. ShellHost starts it that way.
            [void]$application.RemoveChild($application.Extensions)
        }
        'EmergencyDialerApp'
        {
            # Nothing on desktop Windows opens the dialer, so it gets an entry in Start. The wizard gets none: it ends
            # at once without an address.
            $application.VisualElements.SetAttribute('AppListEntry', 'default')
        }
        'VisualVoicemailWizard'
        {
            # Desktop Windows does not install a package with this capability, and the wizard does not use it.
            $capability = $package.Capabilities.ChildNodes | Where-Object {
                $_.NodeType -eq 'Element' -and $_.GetAttribute('Name') -eq 'userDataAccountSetup'
            }
            [void]$package.Capabilities.RemoveChild($capability)
        }
    }
    $manifest.Save($Target)
}

if ($Version.Revision -lt 0)
{
    throw 'The version needs four parts'
}
if ($Certificate)
{
    $Certificate = (Resolve-Path $Certificate).Path
    $Publisher = (Read-Signer $Certificate).Subject
}

$work = "$PSScriptRoot\build\obj\package"
New-Item -ItemType Directory -Force $work, $Destination | Out-Null

foreach ($app in 'SimSecUX', 'SimToolkit', 'VisualVoicemailWizard', 'EmergencyDialerApp')
{
    $source = (Resolve-Path "$Modules\$app").Path
    Convert-Manifest $app "$source\AppxManifest.xml" "$work\$app.xml"

    $files = [ordered]@{ 'AppxManifest.xml' = "$work\$app.xml" }
    foreach ($file in Get-ChildItem $source -Recurse -File | Where-Object Name -ne 'AppxManifest.xml')
    {
        $files[$file.FullName.Substring($source.Length + 1)] = $file.FullName
    }

    if ($app -eq 'VisualVoicemailWizard')
    {
        # Found before that of Windows, which has lost the voicemail functions.
        $files['PhoneOm.dll'] = (Resolve-Path $PhoneOm).Path
        # See src\PhoneUtil.cpp.
        $files['PhoneUtil.dll'] = (Resolve-Path "$PSScriptRoot\build\ARM64\$Configuration\PhoneUtil.dll").Path
    }

    if ($app -eq 'EmergencyDialerApp')
    {
        Repair-DialerPage $files['resources.pri'] "$work\$app.pri"
        $files['resources.pri'] = "$work\$app.pri"
    }
    if ($app -eq 'SimToolkit')
    {
        Repair-ToolkitPage $files['resources.pri'] "$work\$app.pri"
        $files['resources.pri'] = "$work\$app.pri"
    }

    $output = "$Destination\$($app)_$($Version)_arm64.msix"
    New-Package $files "$work\$app.txt" $output

    $check = "$work\check"
    if (Test-Path $check)
    {
        Remove-Item -Recurse -Force $check
    }
    Test-Package $files $output $check
    Remove-Item -Recurse -Force $check

    $signed = if ($Certificate) { Add-Signature $output $Certificate } else { 'not signed' }
    "Packed: $output ($($files.Count) files, $signed)"
}
