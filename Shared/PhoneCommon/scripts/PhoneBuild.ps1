<#
.SYNOPSIS
    What the build and packaging scripts of the phone components share.

.DESCRIPTION
    Load it with:  . "$PSScriptRoot\..\..\Shared\PhoneCommon\scripts\PhoneBuild.ps1"
#>

function Find-Ewdk
{
    <#
    .SYNOPSIS
        Returns the drive with an Enterprise WDK 16299, mounted or copied, or nothing.
    #>
    $tools = 'Program Files\Microsoft Visual Studio\2017\BuildTools\VC\Tools\MSVC\14.13.26128'
    [IO.DriveInfo]::GetDrives() |
        Where-Object { $_.IsReady -and (Test-Path "$($_.Name)$tools") } |
        Select-Object -First 1 -ExpandProperty Name
}

function Find-VisualStudio
{
    <#
    .SYNOPSIS
        Returns the folder of the newest Visual Studio with the ARM64 compiler.
    #>
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $needed = 'Microsoft.VisualStudio.Component.VC.Tools.ARM64'
    $folder = & $vswhere -latest -prerelease -products * -requires $needed -property installationPath
    if (!$folder)
    {
        throw 'No Visual Studio with the ARM64 compiler'
    }
    $folder
}

function Invoke-PhoneBuild
{
    <#
    .SYNOPSIS
        Builds a solution or project of the phone components.

    .PARAMETER EwdkRoot
        Builds with the Enterprise WDK there. Without it the newest Visual Studio is used.
    #>
    param(
        [Parameter(Mandatory)][string]$Project,
        [string]$Configuration = 'Release',
        [string]$Platform = 'ARM64',
        [string]$EwdkRoot,
        [string[]]$Options = @()
    )

    $Project = (Resolve-Path $Project).Path
    $arguments = @(
        $Project
        '/nologo'
        '/m:4'
        '/nr:false'
        '/v:minimal'
        "/p:Configuration=$Configuration"
        "/p:Platform=$Platform"
    ) + $Options

    if ($EwdkRoot)
    {
        $setup = Join-Path $EwdkRoot 'BuildEnv\SetupBuildEnv.cmd'
        if (!(Test-Path $setup))
        {
            throw "No Enterprise WDK in $EwdkRoot"
        }

        # The environment of the kit stays inside this process.
        $line = ($arguments | ForEach-Object { "`"$_`"" }) -join ' '
        $script = [IO.Path]::ChangeExtension([IO.Path]::GetTempFileName(), '.cmd')
        Set-Content $script "@call `"$setup`" >nul", "@msbuild $line"
        try
        {
            & $env:ComSpec /d /c $script | Out-Host
        }
        finally
        {
            Remove-Item $script
        }
    }
    else
    {
        $folder = if ($env:PROCESSOR_ARCHITECTURE -eq 'ARM64') { 'Bin\arm64' } else { 'Bin\amd64' }
        & "$(Find-VisualStudio)\MSBuild\Current\$folder\MSBuild.exe" @arguments | Out-Host
    }

    if ($LASTEXITCODE)
    {
        throw "$(Split-Path $Project -Leaf) ($Configuration, $Platform) does not build"
    }
}

function Invoke-Arm64Build
{
    <#
    .SYNOPSIS
        Runs commands with the ARM64 tools of the newest Visual Studio on the path. The first one that fails ends it.
    #>
    param([string]$Script, [string[]]$Lines)

    $vs = Find-VisualStudio
    $path = $env:Path
    $env:Path += ";${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer"      # vcvarsall.bat looks for vswhere there
    $target = if ($env:PROCESSOR_ARCHITECTURE -eq 'ARM64') { 'arm64' } else { 'x64_arm64' }
    @("@call `"$vs\VC\Auxiliary\Build\vcvarsall.bat`" $target >nul || exit /b 1") +
        ($Lines | ForEach-Object { "$_ || exit /b 1" }) | Set-Content $Script
    try
    {
        cmd /c $Script
    }
    finally
    {
        $env:Path = $path
    }
    if ($LASTEXITCODE)
    {
        throw 'The build failed'
    }
}

function Get-KitTool
{
    <#
    .SYNOPSIS
        Returns the path of a tool of the newest Windows Kit.
    #>
    param([string]$Tool)

    $kit = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\10.*" -Directory |
        Sort-Object { [version]$_.Name } | Select-Object -Last 1
    $folder = if ($env:PROCESSOR_ARCHITECTURE -eq 'ARM64') { 'arm64' } else { 'x64' }
    "$($kit.FullName)\$folder\$Tool"
}

function Invoke-KitTool
{
    <#
    .SYNOPSIS
        Runs a tool of the newest Windows Kit. Its output is only shown if it fails.
    #>
    $name, $rest = $args
    $text = & (Get-KitTool $name) @rest 2>&1
    if ($LASTEXITCODE)
    {
        throw ($text -join "`n")
    }
}

function Read-Signer
{
    <#
    .SYNOPSIS
        Returns the certificate of a .pfx without a password. The certificate stores stay as they are.
    #>
    param([string]$Certificate)

    $loader = [Security.Cryptography.X509Certificates.X509CertificateLoader]
    $signer = $loader::LoadPkcs12FromFile($Certificate, $null, 'EphemeralKeySet')
    if (!$signer.HasPrivateKey)
    {
        throw 'The certificate has no private key'
    }
    $signer
}

function Add-Signature
{
    <#
    .SYNOPSIS
        Signs a package and says how that went. Whether this computer trusts the certificate is another matter.
    #>
    param([string]$Package, [string]$Certificate)

    Invoke-KitTool signtool.exe sign /fd SHA256 /f $Certificate $Package
    $signature = Get-AuthenticodeSignature -LiteralPath $Package
    $wrongSigner = $signature.SignerCertificate.Thumbprint -ne (Read-Signer $Certificate).Thumbprint
    if ($wrongSigner -or $signature.Status -in 'HashMismatch', 'NotSigned')
    {
        throw "Signature: $($signature.StatusMessage)"
    }
    "signed, $($signature.Status)"
}

function New-Package
{
    <#
    .SYNOPSIS
        Packs files (name in the package -> path) into an .msix, which also checks the manifest.
    #>
    param([Collections.IDictionary]$Files, [string]$List, [string]$Package)

    @('[Files]') + ($Files.GetEnumerator() | ForEach-Object { "`"$($_.Value)`" `"$($_.Key)`"" }) |
        Set-Content $List -Encoding utf8
    Invoke-KitTool makeappx.exe pack /o /h SHA256 /f $List /p $Package
}

function Test-Package
{
    <#
    .SYNOPSIS
        Unpacks an .msix again and compares every file.
    #>
    param([Collections.IDictionary]$Files, [string]$Package, [string]$Folder)

    Invoke-KitTool makeappx.exe unpack /o /p $Package /d $Folder
    $different = @($Files.GetEnumerator() | Where-Object {
        $_.Key -ne 'AppxManifest.xml' -and
            (Get-FileHash -LiteralPath $_.Value).Hash -ne (Get-FileHash -LiteralPath "$Folder\$($_.Key)").Hash
    })
    if ($different)
    {
        throw "Different after unpacking: $($different.Key -join ', ')"
    }
}
