<#
.SYNOPSIS
  Runs repeated real DiscoveryClient requests against local service processes.

.DESCRIPTION
  In first mode each request returns after one response. In random mode it
  waits for the collection window and expects all specified instances.
  The CSV contains a row per request and process resource samples.
  Services must exit cleanly after a CTRL_BREAK signal.

.EXAMPLE
  .\Scripts\stress-requests.ps1 -Instances 10 -Rounds 100 -Policy random -CsvPath requests.csv
#>
[CmdletBinding()]
param(
    [int]$Instances = 1,
    [int]$Rounds = 10000,
    [int]$TimeoutMs = 1500,
    [ValidateSet('first', 'random')][string]$Policy = 'first',
    [int]$MaxJitterMs = 50,
    [int]$IntervalMs = 5,
    [int]$BasePort = 30000,
    [string]$ServicePath = '',
    [string]$TestsPath = '',
    [Parameter(Mandatory = $true)][string]$CsvPath
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'service-process.ps1')
if ($Instances -lt 1 -or $Instances -gt 100 -or $Rounds -lt 1 -or $Rounds -gt 100000 -or
    $TimeoutMs -lt 1 -or $TimeoutMs -gt 60000 -or $MaxJitterMs -lt 0 -or
    $MaxJitterMs -gt 1000 -or $IntervalMs -lt 0 -or $IntervalMs -gt 60000 -or
    $BasePort -lt 1 -or $BasePort + $Instances - 1 -gt 65535) {
    throw 'Invalid instance count, rounds, timeout, jitter, or advertised ports.'
}
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
if ($ServicePath -eq '') { $ServicePath = Join-Path $root 'x64\Debug\ServiceApp.exe' }
if ($TestsPath -eq '') { $TestsPath = Join-Path $root 'x64\Debug\Tests.exe' }
if (-not (Test-Path -LiteralPath $ServicePath) -or -not (Test-Path -LiteralPath $TestsPath)) {
    throw 'Build ServiceApp and Tests, or provide both executable paths.'
}
$ServicePath = (Resolve-Path -LiteralPath $ServicePath).Path
$TestsPath = (Resolve-Path -LiteralPath $TestsPath).Path
if (Test-Path -LiteralPath $CsvPath) { throw "Results file already exists: $CsvPath" }

$name = 'StressRequests_{0}_{1}' -f $PID, (Get-Random -Minimum 10000 -Maximum 99999)
$processes = [System.Collections.Generic.List[System.Diagnostics.Process]]::new()
try {
    for ($i = 0; $i -lt $Instances; $i++) {
        $process = Start-DiscoveryServiceProcess -Executable $ServicePath -Arguments @(
            $name, [string]($BasePort + $i), '127.0.0.1', '9000', '0', [string]$MaxJitterMs
        )
        $processes.Add($process)
    }
    Wait-DiscoveryServicesReady -Processes @($processes.ToArray()) -ServiceName $name -BasePort $BasePort
    $expected = if ($Policy -eq 'first') { 1 } else { $Instances }
    & $TestsPath --stress-client $name $Rounds $TimeoutMs $Policy $expected $IntervalMs $CsvPath
    if ($LASTEXITCODE -ne 0) { throw "Client stress failed; inspect $CsvPath." }
    foreach ($process in $processes) {
        $process.Refresh()
        if ($process.HasExited) { throw "Service process $($process.Id) exited during the test." }
    }
}
finally {
    $shutdownClean = Stop-DiscoveryServiceProcesses -Processes @($processes.ToArray())
    foreach ($process in $processes) { $process.Dispose() }
    if (-not $shutdownClean) {
        throw 'One or more service processes failed to shut down gracefully.'
    }
    Write-Host 'All service processes exited gracefully.'
}
