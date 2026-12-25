<#
.SYNOPSIS
    Turns the texts of the original Settings app into MUI files.

.DESCRIPTION
    SettingsText.dll has the names of the texts, <language>\SettingsText.dll.mui the texts. LoadString then picks the
    language like for any other Windows program. The setting DLLs read their own texts through the resource manager
    instead, so those go into Handlers.pri with all languages. Search.txt is the index of the search.

    All wording is that of the builds, except for the texts in $own: nothing in the builds says that something is missing.

    CallsSettingsApp.csproj runs this when the texts or the code have changed.
#>
[CmdletBinding()]
param(
    [string]$Modules = "$PSScriptRoot\..\native",
    [Parameter(Mandatory)][string]$Work,
    [Parameter(Mandatory)][string]$Output
)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\..\..\Shared\PhoneCommon\scripts\PhoneBuild.ps1"
Add-Type -AssemblyName System.Xml.Linq
New-Item -ItemType Directory -Force $Work, $Output | Out-Null

$linkHost = if ($env:PROCESSOR_ARCHITECTURE -eq 'ARM64') { 'Hostarm64\arm64' } else { 'Hostx64\arm64' }
$linker = Get-ChildItem "$(Find-VisualStudio)\VC\Tools\MSVC\*\bin\$linkHost\link.exe" | Select-Object -Last 1
$unnamed = [StringComparer]::OrdinalIgnoreCase

function Invoke-Linker
{
    $text = & $linker @args 2>&1
    if ($LASTEXITCODE)
    {
        throw "link failed: $($text -join "`n")"
    }
}

function Read-Pri
{
    <#
    .SYNOPSIS
        Returns the texts of a .pri file by their names.
    #>
    param([string]$File)

    $dump = "$Work\dump.xml"
    Invoke-KitTool makepri.exe dump /if $File /of $dump /dt detailed /o
    $texts = [Collections.Generic.Dictionary[string, string]]::new($unnamed)
    foreach ($resource in [Xml.Linq.XDocument]::Load($dump).Descendants('NamedResource'))
    {
        $value = $resource.Descendants('Value') | Select-Object -First 1
        if ($value)
        {
            # ms-resource://map/Resources/<name>
            $texts[$resource.Attribute('uri').Value.Split('/', 5)[4]] = $value.Value
        }
    }
    , $texts
}

function Merge-Text
{
    <#
    .SYNOPSIS
        Joins the texts of the three builds.

    .DESCRIPTION
        19041 comes first; 18362 adds what it lacks and wins where its own DLLs are concerned; 17763 only adds.
    #>
    param([string]$Folder, [string]$Name)

    $all = [Collections.Generic.SortedDictionary[string, string]]::new($unnamed)
    foreach ($build in '19041', '18362', '17763')
    {
        $file = "$Folder\$build\$Name.pri"
        if (!(Test-Path $file))
        {
            continue
        }
        foreach ($text in (Read-Pri $file).GetEnumerator())
        {
            $wins = $build -eq '18362' -and $text.Key -match 'MobileBroadband|Cellular|WiFiCalling|MBB'
            if ($wins -or !$all.ContainsKey($text.Key))
            {
                $all[$text.Key] = $text.Value
            }
        }
    }
    , $all
}

#
# The texts of the pages and of the setting DLLs
#

$languages = @(Get-ChildItem "$Modules\resources" -Directory | Sort-Object { $_.Name -ne 'en-US' }, Name)
if (!$languages -or $languages[0].Name -ne 'en-US')
{
    throw 'The en-US texts are needed; the others fall back to them'
}

$pages = @{}
$handlers = @{}
foreach ($language in $languages)
{
    $page = Merge-Text $language.FullName 'Settings'
    $handler = Merge-Text $language.FullName 'SettingsHandlers'

    # The two settings from 17763 name texts that only the page file has.
    foreach ($text in $page.GetEnumerator())
    {
        if ($text.Key -match 'WiFiCallingPreference|Sim_Import_' -and !$handler.ContainsKey($text.Key))
        {
            $handler[$text.Key] = $text.Value
        }
    }
    $pages[$language.Name] = $page
    $handlers[$language.Name] = $handler
}

$own = @{
    'CallsSettingsApp_RecordingNotAvailable/DisplayName' = "Call recording isn't available on this device."
    'CallsSettingsApp_ChatNotAvailable/DisplayName' = "Chat isn't available because this version of Windows doesn't include the chat service."
}
foreach ($language in $languages.Name)
{
    foreach ($text in $own.GetEnumerator())
    {
        $pages[$language][$text.Key] = $text.Value
    }
}

#
# The search data. The index of each build says which page, setting and group belongs to which text, and the texts are in
# a file of their own. Of the pages that this app has, every entry is taken; if two builds have it, its words are joined.
#

$code = Get-ChildItem "$PSScriptRoot\..\app" -Recurse -Include *.cs, *.xaml | Get-Content -Raw
$places = @{ SettingsPageNetworkMobileBroadband = 'SettingsPageNetworkCellular' }        # the name of 19041
foreach ($match in [regex]::Matches($code, '"(SettingsPage\w+)/DisplayName"'))
{
    $places[$match.Groups[1].Value] = $match.Groups[1].Value
}

$index = [ordered]@{}
foreach ($build in '18362', '19041', '17763')
{
    foreach ($entry in ([xml](Get-Content -Raw -Encoding utf8 "$Modules\search\$build.xml")).PCSettings.SearchableContent)
    {
        $identity = $entry.SettingIdentity
        $page = $places[[string]$identity.PageID]
        if (!$page -or $entry.SettingInformation.Description -notmatch 'SearchResources/(\w+)/Description')
        {
            continue
        }
        $name = $Matches[1]
        $key = "$page|$($identity.SettingID)|$($identity.GroupID)|"
        if (!$index.Contains($key))
        {
            $index[$key] = @{ Glyph = [string]$entry.ApplicationInformation.Glyph; Names = @() }
        }
        if ($name -notin $index[$key].Names)
        {
            $index[$key].Names += $name
        }
    }
}

$searchNames = @($index.Values.Names | Sort-Object -Unique)
$searchLines = $index.GetEnumerator() |
    ForEach-Object { "$($_.Key)$($_.Value.Glyph.Trim())|$($_.Value.Names -join ';')" }
foreach ($language in $languages.Name)
{
    foreach ($text in (Merge-Text "$Modules\resources\$language" 'SettingsSearch').GetEnumerator())
    {
        if ($text.Key.Split('/')[0] -in $searchNames)
        {
            $pages[$language]["SearchResources/$($text.Key)"] = $text.Value
        }
    }
}

#
# Every text the app asks for by a fixed name has to exist. These headings are empty in the builds too, and these settings
# have a name but no text in the pages.
#

$withoutText = 'SettingsPageGroupESimSMDPAddress', 'SettingsPageGroupESimMemoryReset', 'SettingsSIMContacts',
    'SystemSettings_Calls_TextReply_Options', 'SystemSettings_Connections_MobileBroadband_ESim_AuthPreference',
    'SystemSettings_Connections_MobileBroadband_InternetAPN_Collection',
    'SystemSettings_Connections_MobileBroadband_MMSAPN_Collection'
$patterns = @(
    'new\(\s*"(Settings(?:Group|PageGroup|SIM)\w+)",\s*Collapse'
    'new\(\s*"(SettingsPageGroup\w+)",\s*"'
    '"(SettingsPage\w+)/DisplayName"'
    '(?:Name)?Uid="(\w+)"'
    '\bUid: "(\w+)"'
    'Find\(\s*"([\w/]+)"\s*\)'
    '=Format:(\w+)'
)
$wanted = @([regex]::Matches($code, $patterns -join '|') |
        ForEach-Object { ($_.Groups | Select-Object -Skip 1 | Where-Object Success).Value } | Sort-Object -Unique)
if ($wanted.Count -lt 150)
{
    throw "Only $($wanted.Count) names of texts were found in the code"
}

$names = [string[]]@($pages['en-US'].Keys | ForEach-Object { $_; $_.Split('/')[0] })
$known = [Collections.Generic.HashSet[string]]::new($names, $unnamed)
$missing = @($wanted | Where-Object { !$known.Contains($_) -and $_ -notin $withoutText })
if ($missing)
{
    throw "No text in the builds for $($missing -join ', ')"
}

#
# SettingsText.dll and its .mui files
#

$names = @($pages['en-US'].Keys)
[IO.File]::WriteAllBytes("$Work\names.bin", [Text.Encoding]::Unicode.GetBytes(($names -join "`0")))
@'
<?xml version="1.0" encoding="utf-8"?>
<localization><resources><win32Resources fileType="Application">
  <neutralResources><resourceType typeNameId="#10" itemName="#1"/></neutralResources>
  <localizedResources><resourceType typeNameId="#6"/></localizedResources>
</win32Resources></resources></localization>
'@ | Set-Content -Encoding utf8 "$Work\text.rcconfig"

foreach ($language in $languages.Name)
{
    $id = [Globalization.CultureInfo]::GetCultureInfo($language).LCID
    $rc = [Text.StringBuilder]::new("LANGUAGE $($id -band 0x3FF), $($id -shr 10)`r`nSTRINGTABLE`r`nBEGIN`r`n")
    for ($i = 0; $i -lt $names.Count; $i++)
    {
        $value = $pages[$language][$names[$i]]
        if ([string]::IsNullOrEmpty($value))
        {
            $value = $pages['en-US'][$names[$i]]
        }
        if ([string]::IsNullOrEmpty($value))
        {
            continue
        }
        $value = $value.Replace('\', '\\').Replace('"', '""').Replace("`r", '\r').Replace("`n", '\n').Replace("`t", '\t')
        [void]$rc.Append("$($i + 1) L""$value""`r`n")
    }
    [void]$rc.Append("END`r`nLANGUAGE 0, 0`r`n1 RCDATA ""names.bin""`r`n")
    [IO.File]::WriteAllText("$Work\$language.rc", $rc.ToString(), [Text.Encoding]::Unicode)

    Invoke-KitTool rc.exe /nologo /i $Work /fo "$Work\$language.res" "$Work\$language.rc"
    Invoke-Linker /nologo /dll /noentry /machine:arm64 "/out:$Work\$language.dll" "$Work\$language.res"

    New-Item -ItemType Directory -Force "$Output\$language" | Out-Null
    $neutral = if ($language -eq 'en-US') { "$Output\SettingsText.dll" } else { "$Work\unused.dll" }
    $mui = "$Output\$language\SettingsText.dll.mui"
    Invoke-KitTool muirct.exe -q "$Work\text.rcconfig" -v 1 -x ('0x{0:x4}' -f $id) -g 0x0409 "$Work\$language.dll" $neutral $mui
    if ($language -ne 'en-US')
    {
        # All languages have to carry the checksum of the one neutral file.
        Invoke-KitTool muirct.exe -c "$Output\SettingsText.dll" -e $mui
    }
}

#
# Handlers.pri
#

$resx = '<root><resheader name="resmimetype"><value>text/microsoft-resx</value></resheader>' +
    '<resheader name="version"><value>2.0</value></resheader>' +
    '<resheader name="reader"><value>System.Resources.ResXResourceReader, System.Windows.Forms</value></resheader>' +
    '<resheader name="writer"><value>System.Resources.ResXResourceWriter, System.Windows.Forms</value></resheader>'
$source = "$Work\handlers"
if (Test-Path $source)
{
    Remove-Item -Recurse -Force $source
}
foreach ($language in $languages.Name)
{
    New-Item -ItemType Directory -Force "$source\$language" | Out-Null
    $writer = [Text.StringBuilder]::new($resx)
    foreach ($text in $handlers[$language].GetEnumerator())
    {
        $name = [Security.SecurityElement]::Escape($text.Key.Replace('/', '.'))
        $value = [Security.SecurityElement]::Escape($text.Value)
        [void]$writer.Append("<data name=""$name"" xml:space=""preserve""><value>$value</value></data>`r`n")
    }
    [IO.File]::WriteAllText("$source\$language\Resources.resw", $writer.Append('</root>').ToString())
}

Invoke-KitTool makepri.exe createconfig /cf "$Work\handlers.xml" /dq en-US /o
$config = [xml](Get-Content -Raw "$Work\handlers.xml")
if ($config.resources.packaging)
{
    # One file for all languages: with this part makepri would split them.
    [void]$config.resources.RemoveChild($config.resources.packaging)
    $config.Save("$Work\handlers.xml")
}
Invoke-KitTool makepri.exe new /pr $source /cf "$Work\handlers.xml" /in Windows.UI.SettingsHandlers-nt /of "$Output\Handlers.pri" /o

# The last file: the build looks at its date.
[IO.File]::WriteAllLines("$Output\Search.txt", [string[]]$searchLines)
"Texts: $($names.Count) for the pages, $($handlers['en-US'].Count) for the handlers, in $($languages.Name -join ', ')"
