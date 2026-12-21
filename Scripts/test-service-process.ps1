param(
    [switch]$IgnoreSignal,
    [string]$ReadyFile = '',
    [string]$ServicePath = ''
)

$ErrorActionPreference = 'Stop'
if ($IgnoreSignal) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class IgnoreConsoleBreak
{
    private delegate bool Handler(uint eventType);
    private static readonly Handler handler = Handle;
    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool SetConsoleCtrlHandler(Handler callback, bool add);
    private static bool Handle(uint eventType) { return eventType == 1; }
    public static void Install()
    {
        if (!SetConsoleCtrlHandler(handler, true))
            throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
    }
}
'@
    [IgnoreConsoleBreak]::Install()
    [IO.File]::WriteAllText($ReadyFile, 'ready')
    Start-Sleep -Seconds 30
    exit 1
}

. (Join-Path $PSScriptRoot 'service-process.ps1')
if ($ServicePath -eq '') {
    $ServicePath = Join-Path (Join-Path $PSScriptRoot '..') 'x64\Debug\ServiceApp.exe'
}
$ServicePath = (Resolve-Path -LiteralPath $ServicePath).Path
$processes = [System.Collections.Generic.List[System.Diagnostics.Process]]::new()
$readyFile = [IO.Path]::GetTempFileName()
Remove-Item -LiteralPath $readyFile
try {
    $first = Start-DiscoveryServiceProcess -Executable $ServicePath -Arguments @(
        'ShutdownTest', '45101', '127.0.0.1', '19003', '0', '0'
    )
    $processes.Add($first)
    $second = Start-DiscoveryServiceProcess -Executable $ServicePath -Arguments @(
        'ShutdownTest', '45102', '127.0.0.1', '19003', '0', '0'
    )
    $processes.Add($second)
    Wait-DiscoveryServicesReady -Processes @($first, $second) -ServiceName 'ShutdownTest' `
        -BasePort 45101 -DiscoveryPort 19003
    if (-not (Stop-DiscoveryServiceProcesses -Processes @($first)) -or $second.HasExited) {
        throw 'Graceful shutdown failed or affected the other service.'
    }
    if (-not (Stop-DiscoveryServiceProcesses -Processes @($second))) {
        throw 'Second service did not shut down gracefully.'
    }
    Write-Host '[PASS] targeted graceful shutdown leaves the other service running'

    $shellPath = (Get-Process -Id $PID).Path
    $stubborn = Start-DiscoveryServiceProcess -Executable $shellPath -Arguments @(
        '-NoProfile', '-NonInteractive', '-File', $PSCommandPath, '-IgnoreSignal', '-ReadyFile', $readyFile
    )
    $processes.Add($stubborn)
    $clock = [Diagnostics.Stopwatch]::StartNew()
    while (-not (Test-Path -LiteralPath $readyFile) -and $clock.ElapsedMilliseconds -lt 10000) {
        if ($stubborn.HasExited) { throw 'Signal-ignoring test process exited before setup.' }
        Start-Sleep -Milliseconds 50
    }
    if (-not (Test-Path -LiteralPath $readyFile)) { throw 'Signal-ignoring process did not become ready.' }
    if ((Stop-DiscoveryServiceProcesses -Processes @($stubborn) -TimeoutMs 250) -or
        -not $stubborn.HasExited) {
        throw 'A shutdown timeout must force cleanup and report failure.'
    }
    Write-Host '[PASS] shutdown timeout is reported and the process is forcibly cleaned up'
}
finally {
    foreach ($process in $processes) {
        if (-not $process.HasExited) {
            Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
            [void]$process.WaitForExit(5000)
        }
        $process.Dispose()
    }
    if (Test-Path -LiteralPath $readyFile) { Remove-Item -LiteralPath $readyFile }
}
