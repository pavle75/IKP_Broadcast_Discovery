# IKP_Multicast-Broadcast_Discovery

## Person A - Phase 1

The service side is implemented in `Networking/`, `DataStructures/`,
`Service/`, and `ServiceApp/`.

Build with Visual Studio 2022 (`BroadcastDiscovery.slnx`, x64 Debug).

Run a service instance:

```text
x64\Debug\ServiceApp.exe <serviceName> <servicePort> [advertisedHost] [discoveryPort] [minJitterMs] [maxJitterMs]
```

Example:

```text
x64\Debug\ServiceApp.exe WeatherService 5001 127.0.0.1 9000 0 50
```

If `advertisedHost` is omitted, the listener resolves the local IPv4 address
from the route to the discovery requester. It never advertises `0.0.0.0`.

The listener suppresses duplicate requests using a 256-entry
`CircularBuffer` for eviction order and a `HashMap` for keyed lookup. The
cache key is `ip:port:requestId`.

Run `x64\Debug\Tests.exe` for the Person A unit and data-structure checks.

Verified locally on Windows with two separate `ServiceApp` processes:
`WeatherService` instances on ports 5001 and 5002 both received the same
discovery broadcast and returned distinct unicast responses. The mismatched
`OtherService` request produced no response, and a repeated identical request
was suppressed by the service-side duplicate cache.