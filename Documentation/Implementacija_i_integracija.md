# Service Implementation and Integration Verification

## Service Side

`WinsockManager` initializes Winsock before network sockets are used and calls
`WSACleanup` when it is destroyed. `UdpSocket` is an RAII wrapper around a UDP
socket: client mode uses an ephemeral port and `SO_BROADCAST`, while service
mode binds to the discovery port with `SO_REUSEADDR`. Receive operations
support a timeout, and the socket is closed exactly once through `Close()` or
the destructor.

`ServiceInstance` stores the service name, advertised IPv4 host, and
application port. It validates its configuration, compares requested names
case-sensitively, and creates a response only for a matching name. If no host
is configured, `DiscoveryListener` determines the local IPv4 address based on
the route to the requester; `0.0.0.0` is never advertised.

`DiscoveryListener` receives and parses discovery datagrams, discards malformed
and oversized messages, checks the service name, and unicasts a response to
the sender's endpoint. Response jitter is configurable. The bounded duplicate
cache uses a `HashMap` for lookups and a `CircularBuffer` with a capacity of
256 to evict the oldest key, formatted as `ip:port:requestId`. The listener
runs on a separate thread; a stop event and joining the thread support
controlled shutdown.

`ServiceApp` runs one service instance. Multiple processes can share the
discovery port, with each process advertising its own application port.
Example:

```text
x64\Debug\ServiceApp.exe WeatherService 5001 127.0.0.1 9000 0 50
```

## Testing and Integration

`Tests.exe` runs protocol, client, data-structure, and service integration
checks. The latest Release x64 run passed 24 protocol, 18 client, 53 core,
and 51 service integration checks, with no failures or skipped service checks.
Real UDP tests include empty and oversized datagrams followed by valid data.

`Scripts/e2e-discovery.ps1` starts three real `ServiceApp` processes and
verifies discovery through `ClientApp`: two instances of the requested
service, one instance with a different name, and the timeout for a missing
service. It also checks client completion when a service process receives
`CTRL_BREAK` during discovery, rediscovery after restart, and timeout after
the services exit successfully.

Run it after building the `Debug|x64` configuration:

```powershell
.\Scripts\e2e-discovery.ps1
```

`Scripts/e2e-invalid-responses.ps1` exercises the real client against a UDP
test responder sending malformed, oversized, mismatched, duplicate, and valid
responses.

`Scripts/test-service-process.ps1` verifies that a signal stops only the
intended service and that an unresponsive process triggers a reported failure
and forced cleanup. Services run in separate consoles and process groups;
the control event is sent from a separate helper process.

## Load and Resource Measurements

The [latest raw results](stress-results/2026-12-21-final/) were collected on
Windows 11, Release x64, with 12 logical processors, using the updated
readiness and graceful-shutdown scripts. Each scenario was run once on one
machine; these results are not a guarantee for other networks or systems.

| Test | Configuration | Result |
|---|---|---|
| Repeated requests | 10 requests, 1 service, random, 150 ms window | 0 failed; median 153.132 ms, p95 166.150 ms |
| Repeated requests | 100 requests, 10 services, random, 150 ms window | 0 failed; median 158.322 ms, p95 165.939 ms |
| Repeated requests | 1,000 requests, 10 services, first response, 500 ms timeout | 0 failed; median 0.565 ms, p95 0.729 ms |
| Repeated requests | 10,000 requests, 1 service, first response, 500 ms timeout | 0 failed; median 0.242 ms, p95 0.304 ms |
| Instance count | 1, 10, 50, 100 services; 10 rounds each | 40/40 rounds clean; zero missing, duplicate, invalid, or unexpected replies |
| Listener restart | 1,000 start/stop cycles after 5 warm-up cycles | All cycles completed; handles stable at 82 and private bytes stable after warm-up |

Repeated-request tests use the real `DiscoveryClient`, a 5 ms sleep between
requests, and service jitter of 0–20 ms for random or 0 ms for first-response
mode. In first-response mode only one response is expected; it does not
verify that every instance replied. Random mode collects for the full window,
so its measured call duration includes that wait. Request CSV files contain
latency and samples of cumulative client CPU time, handles, private bytes,
and working set per request. They do not expose duplicates filtered by the
client.

The instance test uses jitter 0–50 ms and a 1,500 ms collection window.
The slowest final response was 54, 53, 62, and 62 ms for 1, 10, 50, and
100 instances respectively. Its summary CSV records `ShutdownClean=True`
for every instance count, and the per-round CSV contains each measured
request's response count and completion time.

After five warm-up cycles, the restart test recorded 82 handles and 1,056,768
private bytes at every sample through cycle 1,000. Working set varied by
8,192 bytes during that period. These process-level samples do not establish
the absence of leaks and are not UMDH or Windows Performance Counter reports.
The updated stress scripts wait for all services to answer a readiness
broadcast, send `CTRL_BREAK`, and require exit code zero; forced cleanup is
reported as failure. Earlier CSV results that predated this graceful-shutdown
verification have been removed; the raw results linked above contain the
current verified runs.
Cross-machine operation and profiler-based leak detection remain unverified.

To repeat with new output paths:

```powershell
.\Scripts\stress-requests.ps1 -Instances 1 -Rounds 10000 -Policy first -TimeoutMs 500 -MaxJitterMs 0 -ServicePath .\x64\Release\ServiceApp.exe -TestsPath .\x64\Release\Tests.exe -CsvPath requests.csv
.\Scripts\stress-instances.ps1 -Counts 1,10,50,100 -Rounds 10 -ExePath .\x64\Release\ServiceApp.exe -CsvPath instances.csv -RoundCsvPath rounds.csv
.\x64\Release\Tests.exe --stress-restarts 1000 restarts.csv
```

The scripts use UDP broadcast on port 9000. Run them on a suitable network
and ensure discovery port 9000 and test ports 19002 and 19003 are available.

## Custom Data Structure Use

A `LinkedList` is not implemented because no owned service-side operation
requires linked-node traversal or insertion/removal in the middle of a
sequence. The duplicate-request cache is better represented by a `HashMap`
for expected O(1) lookup and a `CircularBuffer` for bounded FIFO eviction
order. `HashMap` uses collision chains and rehashes above a 75% load factor;
`CircularBuffer` overwrites the oldest element when full. `DynamicArray`
provides amortized O(1) append and O(1) indexed access to collected responses.
