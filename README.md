# Broadcast and Multicast Service Discovery

A Windows-based C++ system that lets clients discover service instances over
UDP broadcast without relying on a central registry. Matching service
instances respond directly to the client with their advertised IPv4 address
and application port.

## Project Information

| Item | Details |
|---|---|
| Course | Industrial Communication Protocols in Electric Power Systems |
| Academic Year | 2026/27 |
| Team | Two-person student team |
| Project Topic | UDP Broadcast Service Discovery |
| Status | In Development and Testing |
| Documentation | [Implementation and Integration](Documentation/Implementacija_i_integracija.md) |

## Team Members

| Student ID | First Name | Last Name |
|---|---|---|
| PR 19/2023 | Aleksandar | Petrović |
| PR 32/2023 | Pavle | Stanković |

## Project Overview

The client broadcasts a `DISCOVER` datagram containing a service name and
request ID. Each service instance listens on the discovery UDP port (default
`9000`), validates the request, and responds only when the service name
matches. Responses are unicast to the requesting client and contain the
service name, advertised host, application port, and request ID. Multiple
instances of the same service can answer the same discovery request.

## Main Features

- Service discovery over UDP broadcast, with no central registry.
- Service-side name matching and unicast discovery responses.
- Support for discovering multiple instances of the same service.
- Text protocol serialization, parsing, and validation.
- Response collection, endpoint de-duplication, and first/random selection.
- Bounded service-side duplicate-request cache using custom data structures.
- Configurable response jitter and listener shutdown signaling.
- Service and client console applications.
- Service integration tests, end-to-end verification, and a service stress-test script.

## Technology Stack

| Component | Technologies |
|---|---|
| Language | C++ |
| Platform | Windows |
| Networking | Winsock2, UDP |
| Build | Visual Studio, MSBuild |
| Data Structures | Custom `DynamicArray`, `HashMap`, `CircularBuffer` |
| Testing and Utilities | C++ test executable, PowerShell scripts |

## Architecture

The protocol module handles message validation and serialization separately
from network I/O. `UdpSocket` implements `IDatagramTransport`; the client uses
it to broadcast requests and collect responses. On the service side,
`DiscoveryListener` receives requests, checks them against `ServiceInstance`,
and unicasts valid responses. The service duplicate cache combines a
`HashMap` for lookup with a `CircularBuffer` for bounded eviction.

## Build and Run

Build `BroadcastDiscovery.slnx` in Visual Studio using `Debug|x64`, or build it
with MSBuild. Then run the repeatable end-to-end check:

```powershell
.\Scripts\e2e-discovery.ps1
.\Scripts\e2e-invalid-responses.ps1
.\Scripts\test-service-process.ps1
```

The discovery script verifies matching, restart, graceful service shutdown,
and no-instance timeouts through `ClientApp`. Forced service cleanup is used
only as a reported failure fallback.

For manual testing, start a service in one terminal:

```powershell
.\x64\Debug\ServiceApp.exe WeatherService 5001 127.0.0.1 9000 0 50
```

Start another instance with a different application port, then run the client:

```powershell
.\x64\Debug\ClientApp.exe WeatherService random 1500
```

Append `--quiet` to suppress informational client logs while retaining warnings
and errors.

Run the unit and service integration tests with:

```powershell
.\x64\Debug\Tests.exe
```

For load tests, commands, results, and measurement limitations, see
[Implementation and Integration](Documentation/Implementacija_i_integracija.md#load-and-resource-measurements).