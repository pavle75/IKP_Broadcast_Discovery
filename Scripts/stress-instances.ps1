<#
.SYNOPSIS
  Stress test B (service side): many ServiceApp instances, one discovery port.

.DESCRIPTION
  For every value in -Counts the script
    1. starts that many ServiceApp.exe processes (same service name, ports
       BasePort, BasePort+1, ...) that all share the discovery port,
    2. sends -Rounds discovery broadcasts from a raw UDP socket and counts
       how many distinct instances answered each one,
    3. samples handle count, thread count and working set of the instances
       before and after the rounds (not a proof of leak freedom),
    4. signals every instance to stop and checks its exit code.

  A round is "clean" when every running instance answered exactly once.
  The script exits with code 1 if any round lost or duplicated a response.

  The first run of ServiceApp.exe may trigger a Windows Firewall prompt; allow
  it (private network) or add a rule beforehand, otherwise broadcasts will
  appear to be lost.

.EXAMPLE
  .\Scripts\stress-instances.ps1
  .\Scripts\stress-instances.ps1 -Counts 1,10,50 -Rounds 10 -MaxJitterMs 200
  .\Scripts\stress-instances.ps1 -ExePath .\x64\Release\ServiceApp.exe -CsvPath stress.csv
#>
[CmdletBinding()]
param(
    [string[]]$Counts = @('1', '10', '50', '100'),
    [string]$ExePath = '',
    [string]$ServiceName = 'StressService',
    [int]$BasePort = 20000,
    [int]$DiscoveryPort = 9000,
    [int]$MinJitterMs = 0,
    [int]$MaxJitterMs = 50,
    [int]$Rounds = 5,
    [int]$CollectMs = 1500,
    [string]$AdvertisedHost = '127.0.0.1',
    [string]$BroadcastAddress = '255.255.255.255',
    [string]$CsvPath = '',
    [string]$RoundCsvPath = ''
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'service-process.ps1')

# `powershell -File script.ps1 -Counts 1,10` passes "1,10" as one string (and
# PowerShell would read it as the number 110), so the list is split here.
$countList = @($Counts |
    ForEach-Object { $_ -split '[,; ]+' } |
    Where-Object { $_ -ne '' } |
    ForEach-Object { [int]$_ })
if ($countList.Count -eq 0) {
    throw 'No instance counts given. Example: -Counts 1,10,50'
}
if (($countList | Where-Object { $_ -lt 1 }).Count -gt 0) {
    throw 'Every instance count must be a positive integer.'
}
if ($Rounds -lt 1) { throw 'Rounds must be at least 1.' }
if ($CollectMs -lt 1) { throw 'CollectMs must be at least 1.' }
if ($MinJitterMs -lt 0 -or $MaxJitterMs -lt $MinJitterMs) {
    throw 'Jitter values must satisfy 0 <= MinJitterMs <= MaxJitterMs.'
}
if ($MaxJitterMs -gt 1000) {
    throw 'MaxJitterMs must not exceed 1000.'
}
if ($BasePort -lt 1 -or $DiscoveryPort -lt 1 -or
    $BasePort -gt 65535 -or $DiscoveryPort -gt 65535) {
    throw 'BasePort and DiscoveryPort must be in the range 1 through 65535.'
}
try {
    [void][Net.IPAddress]::Parse($BroadcastAddress)
}
catch {
    throw "BroadcastAddress '$BroadcastAddress' is not a valid IPv4 address."
}

# $PSScriptRoot is empty inside param() on Windows PowerShell, so the default
# path is computed here instead.
$scriptDir = $PSScriptRoot
if ([string]::IsNullOrEmpty($scriptDir)) {
    $scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
}
if ($ExePath -eq '') {
    $ExePath = Join-Path $scriptDir '..\x64\Debug\ServiceApp.exe'
}

if (-not (Test-Path -LiteralPath $ExePath)) {
    throw "ServiceApp.exe not found at '$ExePath'. Build x64 Debug first or pass -ExePath."
}
$ExePath = (Resolve-Path -LiteralPath $ExePath).Path

$maxCount = ($countList | Measure-Object -Maximum).Maximum
if ($BasePort + $maxCount - 1 -gt 65535) {
    throw "BasePort $BasePort + $maxCount instances exceeds port 65535."
}

$script:nextRequestId = [uint32](Get-Random -Minimum 1000 -Maximum 1000000)
$script:startedProcesses = @()
$responsePattern = '^DISCOVER_RESPONSE\|service=([^|]+)\|host=([^|]+)\|port=(\d+)\|requestId=(\d+)$'

function Start-Instances {
    param([int]$Count)

    $started = @()
    for ($i = 0; $i -lt $Count; $i++) {
        $procArgs = [string[]]@(
            $ServiceName,
            [string]($BasePort + $i),
            $AdvertisedHost,
            [string]$DiscoveryPort,
            [string]$MinJitterMs,
            [string]$MaxJitterMs
        )
        $process = Start-DiscoveryServiceProcess -Executable $ExePath -Arguments $procArgs
        $started += $process
        $script:startedProcesses += $process
    }
    return ,$started
}

function Get-ResourceSample {
    param($Processes)

    $handles = 0
    $threads = 0
    $workingSet = 0
    $cpuSeconds = 0.0
    $alive = 0
    foreach ($p in $Processes) {
        try {
            $p.Refresh()
            if (-not $p.HasExited) {
                $alive++
                $handles += $p.HandleCount
                $threads += $p.Threads.Count
                $workingSet += $p.WorkingSet64
                $cpuSeconds += $p.TotalProcessorTime.TotalSeconds
            }
        }
        catch {
            # Process vanished between checks.
        }
    }
    return [pscustomobject]@{
        Alive      = $alive
        Handles    = $handles
        Threads    = $threads
        WorkingSet = $workingSet
        CpuSeconds = $cpuSeconds
    }
}

function Invoke-Round {
    param($Udp, [uint32]$RequestId, [int]$ExpectedCount)

    $payload = [Text.Encoding]::ASCII.GetBytes("DISCOVER|service=$ServiceName|requestId=$RequestId")
    $target = [Net.IPEndPoint]::new([Net.IPAddress]::Parse($BroadcastAddress), $DiscoveryPort)
    $remote = [Net.IPEndPoint]::new([Net.IPAddress]::Any, 0)

    $ports = New-Object 'System.Collections.Generic.HashSet[int]'
    $expectedPorts = New-Object 'System.Collections.Generic.HashSet[int]'
    for ($i = 0; $i -lt $ExpectedCount; $i++) {
        [void]$expectedPorts.Add($BasePort + $i)
    }
    $datagrams = 0
    $invalid = 0
    $lastMs = 0
    $completionMs = $null

    $clock = [Diagnostics.Stopwatch]::StartNew()
    [void]$Udp.Send($payload, $payload.Length, $target)

    while ($clock.ElapsedMilliseconds -lt $CollectMs) {
        $remaining = [int]($CollectMs - $clock.ElapsedMilliseconds)
        $waitMs = [Math]::Min([Math]::Max($remaining, 1), 200)
        if (-not $Udp.Client.Poll($waitMs * 1000, [Net.Sockets.SelectMode]::SelectRead)) {
            continue
        }

        try {
            $bytes = $Udp.Receive([ref]$remote)
        }
        catch [Net.Sockets.SocketException] {
            continue
        }

        $text = [Text.Encoding]::ASCII.GetString($bytes)
        $match = [regex]::Match($text, $responsePattern)
        if (-not $match.Success -or
            $match.Groups[1].Value -ne $ServiceName -or
            [uint32]$match.Groups[4].Value -ne $RequestId) {
            $invalid++
            continue
        }

        $datagrams++
        [void]$ports.Add([int]$match.Groups[3].Value)
        $lastMs = [int]$clock.ElapsedMilliseconds
        if ($null -eq $completionMs -and $expectedPorts.IsSubsetOf($ports)) {
            $completionMs = $lastMs
        }
    }

    return [pscustomobject]@{
        Distinct  = $ports.Count
        Datagrams = $datagrams
        Invalid   = $invalid
        LastMs    = $lastMs
        CompletionMs = $completionMs
        Missing   = @($expectedPorts | Where-Object { -not $ports.Contains($_) })
        Unexpected = @($ports | Where-Object { -not $expectedPorts.Contains($_) })
    }
}

$results = @()
$allRounds = @()
$anyProblem = $false

foreach ($count in $countList) {
    Write-Host ""
    Write-Host "=== $count instance(s) of $ServiceName (discovery port $DiscoveryPort) ==="

    $processes = @()
    $script:startedProcesses = @()
    $udp = $null
    $result = $null
    try {
        $processes = Start-Instances -Count $count

        Wait-DiscoveryServicesReady -Processes $processes -ServiceName $ServiceName `
            -BasePort $BasePort -DiscoveryPort $DiscoveryPort -BroadcastAddress $BroadcastAddress
        $before = Get-ResourceSample -Processes $processes
        $expected = $before.Alive
        if ($expected -ne $count) {
            throw "Only $expected of $count instances are running; the rest exited early."
        }

        $udp = New-Object Net.Sockets.UdpClient
        $udp.EnableBroadcast = $true
        $udp.Client.ReceiveBufferSize = 4MB

        $roundResults = @()
        for ($r = 1; $r -le $Rounds; $r++) {
            $script:nextRequestId++
            $round = Invoke-Round -Udp $udp -RequestId $script:nextRequestId -ExpectedCount $count
            $roundResults += $round
            $allRounds += [pscustomobject]@{
                Instances = $count
                Round = $r
                RequestId = $script:nextRequestId
                Distinct = $round.Distinct
                Datagrams = $round.Datagrams
                Invalid = $round.Invalid
                Missing = ($round.Missing -join ';')
                Unexpected = ($round.Unexpected -join ';')
                LastDatagramMs = $round.LastMs
                CompletionMs = $round.CompletionMs
            }

            $status = 'ok'
            if ($round.Distinct -lt $expected) { $status = 'LOST' }
            elseif ($round.Missing.Count -gt 0) { $status = 'MISSING_PORTS' }
            elseif ($round.Unexpected.Count -gt 0) { $status = 'UNEXPECTED_PORTS' }
            elseif ($round.Datagrams -gt $round.Distinct) { $status = 'DUPLICATES' }
            elseif ($round.Invalid -gt 0) { $status = 'INVALID' }

            Write-Host ("  round {0,2}: {1,3}/{2} instances answered, {3} datagrams, last after {4} ms [{5}]" -f `
                $r, $round.Distinct, $expected, $round.Datagrams, $round.LastMs, $status)
        }

        $after = Get-ResourceSample -Processes $processes

        $minDistinct = ($roundResults | Measure-Object -Property Distinct -Minimum).Minimum
        $worstMs = ($roundResults | Measure-Object -Property LastMs -Maximum).Maximum
        $dupes = ($roundResults | Measure-Object -Property Datagrams -Sum).Sum -
                 ($roundResults | Measure-Object -Property Distinct -Sum).Sum
        $invalidTotal = ($roundResults | Measure-Object -Property Invalid -Sum).Sum
        $missingTotal = ($roundResults | ForEach-Object { $_.Missing.Count } | Measure-Object -Sum).Sum
        $unexpectedTotal = ($roundResults | ForEach-Object { $_.Unexpected.Count } | Measure-Object -Sum).Sum
        $cpuDeltaSeconds = [Math]::Max(0.0, $after.CpuSeconds - $before.CpuSeconds)
        $clean = ($minDistinct -eq $expected) -and ($missingTotal -eq 0) -and
                 ($unexpectedTotal -eq 0) -and ($dupes -eq 0) -and ($invalidTotal -eq 0) -and
                 ($expected -eq $count) -and ($after.Alive -eq $expected)
        if (-not $clean) { $anyProblem = $true }

        Write-Host ("  resources: handles {0} -> {1}, threads {2} -> {3}, working set {4:N0} -> {5:N0} KB, CPU {6:N2} s" -f `
            $before.Handles, $after.Handles, $before.Threads, $after.Threads,
            ($before.WorkingSet / 1KB), ($after.WorkingSet / 1KB), $cpuDeltaSeconds)
        Write-Host ("  response result: {0}" -f $(if ($clean) { 'CLEAN' } else { 'PROBLEM' }))

        $result = [pscustomobject]@{
            Instances       = $count
            Running         = $expected
            Rounds          = $Rounds
            MinAnswered     = $minDistinct
            Duplicates      = $dupes
            InvalidReplies  = $invalidTotal
            MissingReplies  = $missingTotal
            UnexpectedReplies = $unexpectedTotal
            SlowestReplyMs  = $worstMs
            HandlesBefore   = $before.Handles
            HandlesAfter    = $after.Handles
            ThreadsBefore   = $before.Threads
            ThreadsAfter    = $after.Threads
            WorkingSetKbBefore = [int]($before.WorkingSet / 1KB)
            WorkingSetKbAfter  = [int]($after.WorkingSet / 1KB)
            CpuSecondsBefore = [Math]::Round($before.CpuSeconds, 2)
            CpuSecondsAfter  = [Math]::Round($after.CpuSeconds, 2)
            CpuSecondsDelta  = [Math]::Round($cpuDeltaSeconds, 2)
            ShutdownClean   = $false
            Clean           = $clean
        }
        $results += $result
    }
    finally {
        if ($udp -ne $null) { $udp.Close() }
        $shutdownClean = Stop-DiscoveryServiceProcesses -Processes $script:startedProcesses
        if ($null -ne $result) {
            $result.ShutdownClean = $shutdownClean
            if (-not $shutdownClean) { $result.Clean = $false }
        }
        Write-Host ("  graceful shutdown: {0}" -f $(if ($shutdownClean) { 'OK' } else { 'FAILED' }))
        if (-not $shutdownClean) { $anyProblem = $true }
    }
}

Write-Host ""
Write-Host "=== Summary ==="
$results | Format-Table Instances, Running, MinAnswered, Duplicates, InvalidReplies, SlowestReplyMs,
    MissingReplies, UnexpectedReplies, HandlesBefore, HandlesAfter, ThreadsBefore,
    ThreadsAfter, CpuSecondsDelta, ShutdownClean, Clean -AutoSize

if ($CsvPath -ne '') {
    $results | Export-Csv -Path $CsvPath
    Write-Host "Saved $CsvPath"
}
if ($RoundCsvPath -ne '') {
    $allRounds | Export-Csv -Path $RoundCsvPath
    Write-Host "Saved $RoundCsvPath"
}

if ($anyProblem) {
    Write-Host "At least one run had response or shutdown failures." -ForegroundColor Red
    exit 1
}

Write-Host "All runs clean." -ForegroundColor Green
exit 0
