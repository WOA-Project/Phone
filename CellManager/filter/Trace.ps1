<#
.SYNOPSIS
    Records what the WWAN service and the driver of the modem say to each other.

.DESCRIPTION
    Needs an administrator and the filter. Start restarts the WWAN service, so that the trace has its beginning.
    Stop writes the trace as a table next to the script.

    The trace has no PINs, passwords, messages or numbers of the SIM or phone.
#>
param([Parameter(Mandatory)][ValidateSet('Start', 'Stop')][string]$Action)

$ErrorActionPreference = 'Stop'
$session = 'CellManagerFilter'
$file = "$PSScriptRoot\CellManagerFilter.etl"

if ($Action -eq 'Start')
{
    logman start $session -ets -p '{112e5eff-aedd-48f3-a6bc-8dfc65f7077c}' -o $file -bs 64 -nb 16 64
    if ($LASTEXITCODE)
    {
        throw 'The trace did not start'
    }
    Restart-Service WwanSvc -Force
    return
}

logman stop $session -ets

$xmlFile = [IO.Path]::ChangeExtension($file, '.xml')
tracerpt $file -of XML -o $xmlFile -y | Out-Null
$xml = [xml]::new()
$xml.Load($xmlFile)
Remove-Item $xmlFile

$xml.Events.Event | Where-Object { $_.EventData } | ForEach-Object {
    $row = [ordered]@{ Time = $_.System.TimeCreated.SystemTime; Event = $_.RenderingInfo.Task }
    foreach ($item in $_.EventData.Data)
    {
        $row[$item.Name] = "$($item.'#text')".Trim()
    }
    [pscustomobject]$row
} | Select-Object Time, Event, Interface, Name, Oid, Code, Type, Id, Length, Status, Start |
    Export-Csv ([IO.Path]::ChangeExtension($file, '.csv')) -NoTypeInformation
"Written to $([IO.Path]::ChangeExtension($file, '.csv'))"
