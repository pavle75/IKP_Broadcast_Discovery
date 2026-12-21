<#
.SYNOPSIS
  Runs a repeatable end-to-end discovery check with real service and client apps.

.DESCRIPTION
  Starts two instances of one service and one differently named service on
  discovery UDP port 9000, then verifies discovery, process interruption,
  restart, and no-instance behavior using ClientApp. Services receive
  CTRL_BREAK and must exit successfully; forced cleanup is a failure.
  Only child processes started by this script are stopped during cleanup.

.EXAMPLE
  .\Scripts\e2e-discovery.ps1
  .\Scripts\e2e-discovery.ps1 -ClientPath .\x64\Release\ClientApp.exe `
      -ServicePath .\x64\Release\ServiceApp.exe
#>
[CmdletBinding()]
param(
    [string]$ClientPath = '',
    [string]$ServicePath = '',
    [string]$ServiceName = 'E2EWeatherService',
    [string]$OtherServiceName = 'E2EOtherService',
    [int]$BasePort = 43100,
    [int]$TimeoutMs = 1500,
    [int]$StartupWaitMs = 1500,
    [int]$MinJitterMs = 0,
    [int]$MaxJitterMs = 50
)

$ErrorActionPreference = 'Stop'
$DiscoveryPort = 9000
$AdvertisedHost = '127.0.0.1'

if ($ServiceName -notmatch '^[A-Za-z0-9_.-]{1,64}$' -or
    $OtherServiceName -notmatch '^[A-Za-z0-9_.-]{1,64}$' -or
    $ServiceName -eq $OtherServiceName) {
    throw 'Use two different service names containing only letters, digits, _, . or - (1-64 characters).'
}
if ($BasePort -lt 1 -or $BasePort + 2 -gt 65535) {
    throw 'BasePort must leave room for three advertised ports in the range 1 through 65535.'
}
if ($TimeoutMs -lt 1 -or $TimeoutMs -gt 60000) {
    throw 'TimeoutMs must be in the range 1 through 60000.'
}
if ($StartupWaitMs -lt 1) {
    throw 'StartupWaitMs must be positive.'
}
if ($MinJitterMs -lt 0 -or $MaxJitterMs -lt $MinJitterMs -or $MaxJitterMs -gt 1000) {
    throw 'Jitter values must satisfy 0 <= MinJitterMs <= MaxJitterMs <= 1000.'
}

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
if ($ClientPath -eq '') {
    $ClientPath = Join-Path $repoRoot 'x64\Debug\ClientApp.exe'
}
if ($ServicePath -eq '') {
    $ServicePath = Join-Path $repoRoot 'x64\Debug\ServiceApp.exe'
}
if (-not (Test-Path -LiteralPath $ClientPath)) {
    throw "ClientApp.exe not found at '$ClientPath'. Build the solution or pass -ClientPath."
}
if (-not (Test-Path -LiteralPath $ServicePath)) {
    throw "ServiceApp.exe not found at '$ServicePath'. Build the solution or pass -ServicePath."
}
$ClientPath = (Resolve-Path -LiteralPath $ClientPath).Path
$ServicePath = (Resolve-Path -LiteralPath $ServicePath).Path
. (Join-Path $PSScriptRoot 'service-process.ps1')

function Start-ServiceProcess {
    param(
        [string]$Name,
        [int]$Port
    )

    return Start-DiscoveryServiceProcess -Executable $ServicePath -Arguments @(
        $Name,
        [string]$Port,
        $AdvertisedHost,
        [string]$DiscoveryPort,
        [string]$MinJitterMs,
        [string]$MaxJitterMs
    )
}

function Invoke-Client {
    param([string]$Name)

    $output = @(& $ClientPath $Name 'random' ([string]$TimeoutMs) 2>&1)
    $exitCode = $LASTEXITCODE
    $endpoints = @()
    foreach ($line in $output) {
        $match = [regex]::Match(
            [string]$line,
            '\[INFO\] Received instance ([0-9]{1,3}(?:\.[0-9]{1,3}){3}):([0-9]{1,5})')
        if ($match.Success) {
            $endpoints += '{0}:{1}' -f $match.Groups[1].Value, $match.Groups[2].Value
        }
    }

    return [pscustomobject]@{
        ExitCode = $exitCode
        Output = $output
        Endpoints = @($endpoints)
    }
}

function Assert-Endpoints {
    param(
        [string]$TestName,
        $Result,
        [string[]]$Expected
    )

    $actual = @($Result.Endpoints | Sort-Object -Unique)
    $expectedSorted = @($Expected | Sort-Object -Unique)
    $difference = @(Compare-Object -ReferenceObject $expectedSorted -DifferenceObject $actual)
    if ($Result.ExitCode -ne 0 -or $difference.Count -ne 0 -or
        $actual.Count -ne $Result.Endpoints.Count) {
        Write-Host ($Result.Output | Out-String)
        throw "$TestName failed. Exit=$($Result.ExitCode); expected=[$($expectedSorted -join ', ')]; actual=[$($actual -join ', ')]."
    }

    Write-Host "[PASS] ${TestName}: $($actual -join ', ')"
}

$processes = @()
$activeClient = $null
$clientOutputPath = $null
try {
    Write-Host "Starting three service processes on discovery UDP port $DiscoveryPort..."
    $processes += Start-ServiceProcess -Name $ServiceName -Port $BasePort
    $processes += Start-ServiceProcess -Name $ServiceName -Port ($BasePort + 1)
    $processes += Start-ServiceProcess -Name $OtherServiceName -Port ($BasePort + 2)

    Start-Sleep -Milliseconds $StartupWaitMs
    foreach ($process in $processes) {
        $process.Refresh()
        if ($process.HasExited) {
            throw "A service process exited during startup (PID $($process.Id), exit code $($process.ExitCode)). Check port 9000 and firewall settings."
        }
    }

    $matchingResult = Invoke-Client -Name $ServiceName
    Assert-Endpoints `
        -TestName 'discovers both matching instances and excludes the other service' `
        -Result $matchingResult `
        -Expected @(
            "$AdvertisedHost`:$BasePort",
            "$AdvertisedHost`:$($BasePort + 1)"
        )

    $otherResult = Invoke-Client -Name $OtherServiceName
    Assert-Endpoints `
        -TestName 'discovers only the differently named service' `
        -Result $otherResult `
        -Expected @("$AdvertisedHost`:$($BasePort + 2)")

    $missingResult = Invoke-Client -Name 'E2ENoSuchService'
    if ($missingResult.ExitCode -ne 4 -or $missingResult.Endpoints.Count -ne 0) {
        Write-Host ($missingResult.Output | Out-String)
        throw "No-instance timeout check failed. Expected exit code 4 and no responses; got exit code $($missingResult.ExitCode)."
    }
    Write-Host '[PASS] returns no instances for an unknown service'

    $clientOutputPath = [IO.Path]::GetTempFileName()
    $activeClient = Start-Process -FilePath $ClientPath -ArgumentList @(
        $ServiceName, 'random', [string]$TimeoutMs
    ) -RedirectStandardOutput $clientOutputPath -WindowStyle Hidden -PassThru
    [void]$activeClient.Handle
    $duringDiscoveryWaitMs = [Math]::Max(1, [Math]::Min(250, [int]($TimeoutMs / 4)))
    Start-Sleep -Milliseconds $duringDiscoveryWaitMs
    $activeClient.Refresh()
    if ($activeClient.HasExited) { throw 'Client exited before the shutdown-during-discovery check.' }
    if (-not (Stop-DiscoveryServiceProcesses -Processes @($processes[0]))) {
        throw 'Service did not shut down gracefully during discovery.'
    }
    if (-not $activeClient.WaitForExit($TimeoutMs + 5000)) {
        throw 'Client did not finish after a service stopped during discovery.'
    }
    $activeClient.Refresh()
    if ($activeClient.ExitCode -ne 0) {
        Get-Content -LiteralPath $clientOutputPath | Write-Host
        throw "Client failed after a service stopped during discovery: $($activeClient.ExitCode)."
    }
    Write-Host '[PASS] client finishes when one service shuts down gracefully during discovery'

    $remainingResult = Invoke-Client -Name $ServiceName
    Assert-Endpoints -TestName 'discovers remaining instance after stop' -Result $remainingResult `
        -Expected @("$AdvertisedHost`:$($BasePort + 1)")
    $processes += Start-ServiceProcess -Name $ServiceName -Port $BasePort
    Start-Sleep -Milliseconds $StartupWaitMs
    $restartResult = Invoke-Client -Name $ServiceName
    Assert-Endpoints -TestName 'rediscovers the restarted instance' -Result $restartResult `
        -Expected @("$AdvertisedHost`:$BasePort", "$AdvertisedHost`:$($BasePort + 1)")

    if (-not (Stop-DiscoveryServiceProcesses -Processes $processes)) {
        throw 'One or more services failed to shut down gracefully.'
    }
    Write-Host '[PASS] all service processes exited gracefully'
    $noProcessesResult = Invoke-Client -Name $ServiceName
    if ($noProcessesResult.ExitCode -ne 4 -or $noProcessesResult.Endpoints.Count -ne 0) {
        throw 'Expected no instances after stopping all test service processes.'
    }
    Write-Host '[PASS] no instances after all test services stop'
    Write-Host 'End-to-end discovery checks passed.'
}
finally {
    if ($null -ne $activeClient) {
        $activeClient.Refresh()
        if (-not $activeClient.HasExited) {
            Stop-Process -Id $activeClient.Id -Force -ErrorAction SilentlyContinue
            [void]$activeClient.WaitForExit(5000)
        }
    }
    if ($null -ne $clientOutputPath) {
        Remove-Item -LiteralPath $clientOutputPath -ErrorAction SilentlyContinue
    }
    if (-not (Stop-DiscoveryServiceProcesses -Processes $processes)) {
        throw 'Service cleanup was not graceful.'
    }
}
