<#
.SYNOPSIS
  Verifies real ClientApp filtering against a UDP test responder.

.DESCRIPTION
  The responder receives a real broadcast and unicasts malformed, oversized,
  mismatched, duplicate, and valid responses to the client's ephemeral port.
  Run only when the discovery port is available for this test.
#>
[CmdletBinding()]
param(
    [string]$ClientPath = '',
    [int]$TimeoutMs = 2000
)

$ErrorActionPreference = 'Stop'
if ($TimeoutMs -lt 500 -or $TimeoutMs -gt 60000) {
    throw 'TimeoutMs must be between 500 and 60000.'
}
if ($ClientPath -eq '') {
    $ClientPath = Join-Path (Join-Path $PSScriptRoot '..') 'x64\Debug\ClientApp.exe'
}
if (-not (Test-Path -LiteralPath $ClientPath)) { throw "Client not found: $ClientPath" }
$ClientPath = (Resolve-Path -LiteralPath $ClientPath).Path
$name = 'InvalidResponse_{0}_{1}' -f $PID, (Get-Random -Minimum 10000 -Maximum 99999)
$udp = [Net.Sockets.UdpClient]::new()
$client = $null
$outputPath = $null
try {
    $udp.ExclusiveAddressUse = $false
    $udp.Client.SetSocketOption(
        [Net.Sockets.SocketOptionLevel]::Socket,
        [Net.Sockets.SocketOptionName]::ReuseAddress, $true)
    $udp.Client.Bind([Net.IPEndPoint]::new([Net.IPAddress]::Any, 9000))
    $outputPath = [IO.Path]::GetTempFileName()
    $client = Start-Process -FilePath $ClientPath -ArgumentList @(
        $name, 'random', [string]$TimeoutMs
    ) -RedirectStandardOutput $outputPath -WindowStyle Hidden -PassThru
    [void]$client.Handle
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $requestId = $null
    $remote = [Net.IPEndPoint]::new([Net.IPAddress]::Any, 0)
    while ($clock.ElapsedMilliseconds -lt ($TimeoutMs - 200)) {
        if (-not $udp.Client.Poll(100000, [Net.Sockets.SelectMode]::SelectRead)) { continue }
        $data = $udp.Receive([ref]$remote)
        $request = [Text.Encoding]::ASCII.GetString($data)
        $match = [regex]::Match($request,
            '^DISCOVER\|service=' + [regex]::Escape($name) + '\|requestId=(\d+)$')
        if ($match.Success) {
            $requestId = [uint32]$match.Groups[1].Value
            break
        }
    }
    if ($null -eq $requestId) { throw 'Did not receive the client discovery broadcast.' }
    $wrongId = [uint32](([uint64]$requestId + 1) % 4294967296)
    $messages = @(
        'invalid response',
        ('X' * 600),
        "DISCOVER_RESPONSE|service=$name|host=127.0.0.1|port=5001|requestId=$wrongId",
        "DISCOVER_RESPONSE|service=OtherService|host=127.0.0.1|port=5001|requestId=$requestId",
        "DISCOVER_RESPONSE|service=$name|host=999.0.0.1|port=5001|requestId=$requestId",
        "DISCOVER_RESPONSE|service=$name|host=127.0.0.1|port=5001|requestId=$requestId",
        "DISCOVER_RESPONSE|service=$name|host=127.0.0.1|port=5001|requestId=$requestId",
        "DISCOVER_RESPONSE|service=$name|host=127.0.0.1|port=5002|requestId=$requestId"
    )
    foreach ($message in $messages) {
        $bytes = [Text.Encoding]::ASCII.GetBytes($message)
        if ($udp.Send($bytes, $bytes.Length, $remote) -ne $bytes.Length) {
            throw 'Could not send test response.'
        }
    }
    if (-not $client.WaitForExit($TimeoutMs + 5000)) { throw 'Client did not exit in time.' }
    $client.Refresh()
    $output = @(Get-Content -LiteralPath $outputPath)
    $endpoints = @($output | ForEach-Object {
        if ($_ -match '\[INFO\] Received instance (127\.0\.0\.1:\d+)') { $Matches[1] }
    })
    $difference = @(Compare-Object @('127.0.0.1:5001', '127.0.0.1:5002') @($endpoints | Sort-Object))
    if ($client.ExitCode -ne 0 -or $endpoints.Count -ne 2 -or $difference.Count -ne 0) {
        $output | Write-Host
        throw "Client filtering failed; exit code $($client.ExitCode)."
    }
    Write-Host '[PASS] real client ignores invalid, oversized, mismatched and duplicate responses'
}
finally {
    $udp.Close()
    if ($null -ne $client) {
        $client.Refresh()
        if (-not $client.HasExited) {
            Stop-Process -Id $client.Id -Force -ErrorAction SilentlyContinue
            [void]$client.WaitForExit(5000)
        }
        $client.Dispose()
    }
    if ($null -ne $outputPath) { Remove-Item -LiteralPath $outputPath -ErrorAction SilentlyContinue }
}
