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

`Tests.exe` includes data-structure checks and service integration tests using
real UDP sockets. The latest run passed 24 unit checks and 51 service
integration checks, with no failures.

`Scripts/e2e-discovery.ps1` starts three real `ServiceApp` processes and
verifies discovery through `ClientApp`: two instances of the requested
service, one instance with a different name, and the timeout for a missing
service. The script fails if the expected endpoints or exit codes are not
observed.

Run it after building the `Debug|x64` configuration:

```powershell
.\Scripts\e2e-discovery.ps1
```

`Scripts/stress-instances.ps1` is a service-side stress-testing utility for
varying numbers of instances and repeated discovery requests. It checks
expected ports and missing, unexpected, or duplicate responses, and records
response time, CPU time, handle and thread counts, and working set. A smoke
test with 1, 10, 50, and 100 instances, two rounds each, passed. Slowest
response times were 36 ms, 58 ms, 56 ms, and 58 ms respectively. No instance
reported missed, duplicate, or unexpected responses.

## Custom Data Structure Use

A `LinkedList` is not implemented because no owned service-side operation
requires linked-node traversal or insertion/removal in the middle of a
sequence. The duplicate-request cache is better represented by a `HashMap`
for expected O(1) lookup and a `CircularBuffer` for bounded FIFO eviction
order. `HashMap` uses collision chains and rehashes above a 75% load factor;
`CircularBuffer` overwrites the oldest element when full. `DynamicArray`
belongs to the response collection side and is not a duplicate list.
