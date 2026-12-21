param([string]$SignalIds = '')

if (-not ('DiscoveryServiceProcess' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;

public static class DiscoveryServiceProcess
{
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    private struct StartupInfo
    {
        public int cb;
        public string reserved, desktop, title;
        public int x, y, xSize, ySize, xChars, yChars, fillAttribute, flags;
        public short showWindow, reserved2;
        public IntPtr reservedPtr, standardInput, standardOutput, standardError;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct ProcessInformation
    {
        public IntPtr process, thread;
        public int processId, threadId;
    }

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern bool CreateProcess(
        string application, StringBuilder commandLine, IntPtr processAttributes,
        IntPtr threadAttributes, bool inheritHandles, uint flags, IntPtr environment,
        string workingDirectory, ref StartupInfo startup, out ProcessInformation information);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool CloseHandle(IntPtr handle);
    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool FreeConsole();
    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool AttachConsole(uint processId);
    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool GenerateConsoleCtrlEvent(uint eventType, uint processGroupId);

    private static string Quote(string value)
    {
        var result = new StringBuilder("\"");
        int slashes = 0;
        foreach (char c in value)
        {
            if (c == '\\') { slashes++; continue; }
            if (c == '"')
            {
                result.Append('\\', slashes * 2 + 1);
                result.Append(c);
            }
            else
            {
                result.Append('\\', slashes);
                result.Append(c);
            }
            slashes = 0;
        }
        result.Append('\\', slashes * 2);
        result.Append('"');
        return result.ToString();
    }

    public static Process Start(string executable, string[] arguments)
    {
        var commandLine = new StringBuilder(Quote(executable));
        foreach (string argument in arguments)
            commandLine.Append(' ').Append(Quote(argument));
        var startup = new StartupInfo();
        startup.cb = Marshal.SizeOf(typeof(StartupInfo));
        startup.flags = 1;
        startup.showWindow = 0;
        ProcessInformation information;
        const uint createNewConsole = 0x00000010;
        const uint createNewProcessGroup = 0x00000200;
        if (!CreateProcess(executable, commandLine, IntPtr.Zero, IntPtr.Zero, false,
                createNewConsole | createNewProcessGroup, IntPtr.Zero, null,
                ref startup, out information))
            throw new Win32Exception(Marshal.GetLastWin32Error(), "Could not start service");
        try
        {
            Process process = Process.GetProcessById(information.processId);
            IntPtr handle = process.Handle;
            return process;
        }
        finally
        {
            CloseHandle(information.thread);
            CloseHandle(information.process);
        }
    }

    public static void Signal(uint processId)
    {
        if (!FreeConsole())
            throw new Win32Exception(Marshal.GetLastWin32Error(), "FreeConsole failed");
        if (!AttachConsole(processId))
            throw new Win32Exception(Marshal.GetLastWin32Error(), "AttachConsole failed");
        try
        {
            const uint ctrlBreakEvent = 1;
            if (!GenerateConsoleCtrlEvent(ctrlBreakEvent, processId))
                throw new Win32Exception(Marshal.GetLastWin32Error(), "GenerateConsoleCtrlEvent failed");
        }
        finally
        {
            FreeConsole();
        }
    }
}
'@
}

function Start-DiscoveryServiceProcess {
    param([string]$Executable, [string[]]$Arguments)
    return [DiscoveryServiceProcess]::Start($Executable, $Arguments)
}

function Wait-DiscoveryServicesReady {
    param(
        [System.Diagnostics.Process[]]$Processes,
        [string]$ServiceName,
        [int]$BasePort,
        [int]$DiscoveryPort = 9000,
        [string]$BroadcastAddress = '255.255.255.255',
        [int]$TimeoutMs = 30000
    )

    $udp = [Net.Sockets.UdpClient]::new()
    try {
        $udp.EnableBroadcast = $true
        $udp.Client.ReceiveBufferSize = 4MB
        $destination = [Net.IPEndPoint]::new([Net.IPAddress]::Parse($BroadcastAddress), $DiscoveryPort)
        $remote = [Net.IPEndPoint]::new([Net.IPAddress]::Any, 0)
        $pattern = '^DISCOVER_RESPONSE\|service=' + [regex]::Escape($ServiceName) +
            '\|host=[^|]+\|port=(\d{1,5})\|requestId=(\d{1,10})$'
        $clock = [Diagnostics.Stopwatch]::StartNew()
        $requestId = [uint32](Get-Random -Minimum 1000 -Maximum 1000000)
        while ($clock.ElapsedMilliseconds -lt $TimeoutMs) {
            foreach ($process in $Processes) {
                if ($process.HasExited) { throw "Service $($process.Id) exited before becoming ready." }
            }
            $requestId++
            $payload = [Text.Encoding]::ASCII.GetBytes(
                "DISCOVER|service=$ServiceName|requestId=$requestId")
            [void]$udp.Send($payload, $payload.Length, $destination)
            $ports = New-Object 'System.Collections.Generic.HashSet[int]'
            $attemptDeadline = [Math]::Min($TimeoutMs, $clock.ElapsedMilliseconds + 1500)
            while ($clock.ElapsedMilliseconds -lt $attemptDeadline) {
                $remaining = [int]($attemptDeadline - $clock.ElapsedMilliseconds)
                $waitMs = [Math]::Min([Math]::Max($remaining, 1), 200)
                if (-not $udp.Client.Poll($waitMs * 1000, [Net.Sockets.SelectMode]::SelectRead)) {
                    continue
                }
                $bytes = $udp.Receive([ref]$remote)
                $response = [Text.Encoding]::ASCII.GetString($bytes)
                $match = [regex]::Match($response, $pattern)
                if ($match.Success -and $match.Groups[2].Value -eq [string]$requestId) {
                    $port = [int]$match.Groups[1].Value
                    if ($port -ge $BasePort -and $port -lt $BasePort + $Processes.Count) {
                        [void]$ports.Add($port)
                    }
                    if ($ports.Count -eq $Processes.Count) { return }
                }
            }
        }
        throw "Only $($ports.Count) of $($Processes.Count) services became ready within $TimeoutMs ms."
    }
    finally {
        $udp.Close()
    }
}

function Stop-DiscoveryServiceProcesses {
    param(
        [AllowEmptyCollection()][System.Diagnostics.Process[]]$Processes,
        [int]$TimeoutMs = 5000
    )

    $running = @($Processes | Where-Object { $_ -and -not $_.HasExited })
    $clean = $true
    if ($running.Count -gt 0) {
        $ids = ($running | ForEach-Object { $_.Id }) -join ','
        $shellPath = (Get-Process -Id $PID).Path
        $helperPath = $PSCommandPath
        try {
            $helper = Start-Process -FilePath $shellPath -ArgumentList @(
                '-NoProfile', '-NonInteractive', '-File', ('"{0}"' -f $helperPath), '-SignalIds', $ids
            ) -NoNewWindow -PassThru
            [void]$helper.Handle
            if (-not $helper.WaitForExit(30000)) {
                Write-Warning 'Console signal helper timed out.'
                Stop-Process -Id $helper.Id -Force -ErrorAction SilentlyContinue
                [void]$helper.WaitForExit(5000)
                $clean = $false
            }
            else {
                $helper.Refresh()
                if ($helper.ExitCode -ne 0) {
                    Write-Warning "Console signal helper failed with exit code $($helper.ExitCode)."
                    $clean = $false
                }
            }
            $helper.Dispose()
        }
        catch {
            Write-Warning "Could not run console signal helper: $_"
            $clean = $false
        }
    }

    $deadline = [Diagnostics.Stopwatch]::StartNew()
    foreach ($process in $Processes) {
        $remaining = [Math]::Max(0, $TimeoutMs - [int]$deadline.ElapsedMilliseconds)
        if (-not $process.WaitForExit($remaining)) {
            Write-Warning "Service $($process.Id) did not shut down gracefully; forcing cleanup."
            Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
            if (-not $process.WaitForExit(5000)) {
                Write-Warning "Service $($process.Id) did not exit after forced cleanup."
            }
            $clean = $false
        }
        if ($process.HasExited -and $process.ExitCode -ne 0) {
            Write-Warning "Service $($process.Id) exited with code $($process.ExitCode)."
            $clean = $false
        }
    }
    return $clean
}

if ($SignalIds -ne '') {
    $failed = $false
    foreach ($id in ($SignalIds -split ',')) {
        try {
            [DiscoveryServiceProcess]::Signal([uint32]$id)
        }
        catch {
            Write-Warning "Could not signal service ${id}: $_"
            $failed = $true
        }
    }
    if ($failed) { exit 1 }
    exit 0
}
