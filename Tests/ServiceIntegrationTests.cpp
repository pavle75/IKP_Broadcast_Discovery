// Service-side integration tests (Person A).
//
// A real DiscoveryListener runs on this machine and is driven through a real
// UdpSocket, so these tests exercise socket + protocol + listener together.
// They use a private discovery port (TEST_PORT) so they do not collide with a
// ServiceApp that is already running on the default port 9000.

#include "..\Networking\WinsockManager.h"
#include "..\Networking\UdpSocket.h"
#include "..\Protocol\Protocol.h"
#include "..\Service\ServiceInstance.h"
#include "..\Service\DiscoveryListener.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

	const unsigned short TEST_PORT = 19000;
	const unsigned REPLY_TIMEOUT_MS = 1000;
	const unsigned SILENCE_TIMEOUT_MS = 300;

	int testsPassed = 0;
	int testsFailed = 0;
	int testsSkipped = 0;

	void Check(bool condition, const char* name) {
		if (condition) {
			++testsPassed;
			printf("[PASS] %s\n", name);
		}
		else {
			++testsFailed;
			printf("[FAIL] %s\n", name);
		}
	}

	void Skip(const char* name, const char* reason) {
		++testsSkipped;
		printf("[SKIP] %s (%s)\n", name, reason);
	}

	Endpoint MakeEndpoint(const char* host, unsigned short port) {
		Endpoint endpoint;
		memset(&endpoint, 0, sizeof(endpoint));
		snprintf(endpoint.host, sizeof(endpoint.host), "%s", host);
		endpoint.port = port;
		return endpoint;
	}

	bool SendRequest(
		UdpSocket& client,
		const Endpoint& to,
		const char* service,
		uint32_t requestId) {
		DiscoverRequest request;
		memset(&request, 0, sizeof(request));
		snprintf(request.service, sizeof(request.service), "%s", service);
		request.requestId = requestId;

		char buffer[MAX_DATAGRAM];
		const int length =
			SerializeDiscoverRequest(request, buffer, sizeof(buffer));

		return length > 0 && client.SendTo(to, buffer, length) == length;
	}

	bool SendRaw(UdpSocket& client, const Endpoint& to, const char* text) {
		const int length = static_cast<int>(strlen(text));
		return client.SendTo(to, text, length) == length;
	}

	// Returns bytes received, 0 on timeout, -1 on error. Always leaves
	// `buffer` null-terminated.
	int Receive(
		UdpSocket& client,
		char* buffer,
		int capacity,
		unsigned timeoutMs,
		Endpoint* from) {
		Endpoint ignored;
		const int received = client.ReceiveFrom(
			buffer,
			capacity - 1,
			from != 0 ? from : &ignored,
			timeoutMs);

		buffer[received > 0 ? received : 0] = '\0';
		return received;
	}

	// True if `message` contains the exact `|field` token, e.g. "port=5001".
	bool HasField(const char* message, const char* field) {
		char token[160];
		snprintf(token, sizeof(token), "|%s", field);
		const size_t length = strlen(token);

		const char* position = message;
		while ((position = strstr(position, token)) != 0) {
			if (position[length] == '|' || position[length] == '\0') {
				return true;
			}
			++position;
		}

		return false;
	}

	unsigned ExtractPort(const char* message) {
		const char* position = strstr(message, "|port=");
		if (position == 0) {
			return 0;
		}

		return static_cast<unsigned>(strtoul(position + 6, 0, 10));
	}

	// instance_ is declared first so it outlives the listener that uses it.
	struct TestService {
		ServiceInstance instance;
		DiscoveryListener listener;

		bool Start(
			const char* name,
			const char* advertisedHost,
			unsigned short servicePort,
			unsigned short discoveryPort,
			unsigned minJitterMs,
			unsigned maxJitterMs) {
			return instance.Initialize(name, advertisedHost, servicePort) &&
				listener.Initialize(
					&instance,
					discoveryPort,
					minJitterMs,
					maxJitterMs) &&
				listener.Start();
		}
	};

	// Sends a request and reports whether a reply arrived in time.
	bool RoundTrip(
		UdpSocket& client,
		const Endpoint& server,
		const char* service,
		uint32_t requestId,
		char* reply,
		int replyCapacity) {
		if (!SendRequest(client, server, service, requestId)) {
			return false;
		}

		return Receive(
			client, reply, replyCapacity, REPLY_TIMEOUT_MS, 0) > 0;
	}

	void TestListenerInitializationRules() {
		ServiceInstance instance;
		instance.Initialize("WeatherService", "127.0.0.1", 5001);

		DiscoveryListener listener;
		Check(!listener.Start(),
			"listener refuses Start before Initialize");
		Check(!listener.Initialize(&instance, 0, 0, 0),
			"listener rejects discovery port 0");
		Check(!listener.Initialize(&instance, TEST_PORT, 10, 5),
			"listener rejects min jitter above max jitter");
		Check(!listener.Initialize(0, TEST_PORT, 0, 0),
			"listener rejects null instance");

		Check(listener.Initialize(&instance, TEST_PORT, 0, 0),
			"listener initializes with valid arguments");
		Check(listener.Start() && listener.IsRunning(),
			"listener starts and reports running");
		Check(!listener.Start(),
			"listener refuses a second Start while running");
		listener.Stop();
		Check(!listener.IsRunning(),
			"listener reports not running after Stop");
	}

	void TestRespondsToMatchingName() {
		TestService service;
		if (!service.Start("WeatherService", "127.0.0.1", 5001, TEST_PORT, 0, 0)) {
			Check(false, "matching name: listener starts");
			return;
		}

		UdpSocket client;
		Check(client.OpenClient(), "matching name: client opens");
		const Endpoint server = MakeEndpoint("127.0.0.1", TEST_PORT);

		char reply[MAX_DATAGRAM + 1];
		Endpoint from;
		Check(SendRequest(client, server, "WeatherService", 42),
			"matching name: request sent");
		const int received =
			Receive(client, reply, sizeof(reply), REPLY_TIMEOUT_MS, &from);

		Check(received > 0, "responds to matching service name");
		Check(strncmp(reply, "DISCOVER_RESPONSE|", 18) == 0,
			"response has the DISCOVER_RESPONSE type");
		Check(HasField(reply, "service=WeatherService"),
			"response carries the service name");
		Check(HasField(reply, "host=127.0.0.1"),
			"response carries the advertised host");
		Check(HasField(reply, "port=5001"),
			"response carries the service port");
		Check(HasField(reply, "requestId=42"),
			"response echoes the requestId");
		Check(strcmp(from.host, "127.0.0.1") == 0 && from.port == TEST_PORT,
			"response is a unicast from the discovery port");
	}

	void TestIgnoresWrongName() {
		TestService service;
		if (!service.Start("WeatherService", "127.0.0.1", 5001, TEST_PORT, 0, 0)) {
			Check(false, "wrong name: listener starts");
			return;
		}

		UdpSocket client;
		client.OpenClient();
		const Endpoint server = MakeEndpoint("127.0.0.1", TEST_PORT);
		char reply[MAX_DATAGRAM + 1];

		Check(SendRequest(client, server, "OtherService", 1),
			"wrong name: request sent");
		Check(Receive(client, reply, sizeof(reply), SILENCE_TIMEOUT_MS, 0) == 0,
			"no response for a different service name");

		Check(RoundTrip(client, server, "WeatherService", 2,
				reply, sizeof(reply)),
			"listener still answers after a non-matching request");
	}

	void TestIgnoresMalformedDatagrams() {
		TestService service;
		if (!service.Start("WeatherService", "127.0.0.1", 5001, TEST_PORT, 0, 0)) {
			Check(false, "malformed: listener starts");
			return;
		}

		UdpSocket client;
		client.OpenClient();
		const Endpoint server = MakeEndpoint("127.0.0.1", TEST_PORT);
		char reply[MAX_DATAGRAM + 1];

		Check(SendRaw(client, server, "hello"),
			"malformed: garbage sent");
		Check(SendRaw(client, server,
				"DISCOVER|service=Weather Service|requestId=1"),
			"malformed: invalid service name sent");
		Check(SendRaw(client, server,
				"DISCOVER_RESPONSE|service=WeatherService|host=1.2.3.4|port=1|requestId=9"),
			"malformed: wrong message type sent");
		Check(SendRaw(client, server, "DISCOVER|service=WeatherService"),
			"malformed: missing requestId sent");
		char oversized[600];
		memset(oversized, 'A', sizeof(oversized) - 1);
		oversized[sizeof(oversized) - 1] = '\0';
		Check(SendRaw(client, server, oversized),
			"malformed: oversized datagram sent");

		Check(Receive(client, reply, sizeof(reply), SILENCE_TIMEOUT_MS, 0) == 0,
			"no response to garbage, bad name, wrong type, missing field or oversized datagram");

		Check(RoundTrip(client, server, "WeatherService", 3,
				reply, sizeof(reply)),
			"listener survives malformed input and still answers");
	}

	void TestDuplicateSuppression() {
		TestService service;
		if (!service.Start("WeatherService", "127.0.0.1", 5001, TEST_PORT, 0, 0)) {
			Check(false, "duplicates: listener starts");
			return;
		}

		UdpSocket first;
		UdpSocket second;
		first.OpenClient();
		second.OpenClient();
		const Endpoint server = MakeEndpoint("127.0.0.1", TEST_PORT);
		char reply[MAX_DATAGRAM + 1];

		Check(RoundTrip(first, server, "WeatherService", 7,
				reply, sizeof(reply)),
			"first request is answered");

		Check(SendRequest(first, server, "WeatherService", 7),
			"duplicates: repeat sent");
		Check(Receive(first, reply, sizeof(reply), SILENCE_TIMEOUT_MS, 0) == 0,
			"identical (sender, requestId) is suppressed");

		Check(RoundTrip(first, server, "WeatherService", 8,
				reply, sizeof(reply)),
			"same sender with a new requestId is answered");

		Check(RoundTrip(second, server, "WeatherService", 7,
				reply, sizeof(reply)),
			"same requestId from another sender port is answered");
	}

	void TestResolvesAdvertisedHostFromRoute() {
		TestService service;
		// Empty advertised host: the listener must work it out per requester.
		if (!service.Start("WeatherService", "", 5001, TEST_PORT, 0, 0)) {
			Check(false, "host resolution: listener starts");
			return;
		}

		UdpSocket client;
		client.OpenClient();
		const Endpoint server = MakeEndpoint("127.0.0.1", TEST_PORT);
		char reply[MAX_DATAGRAM + 1];

		Check(RoundTrip(client, server, "WeatherService", 11,
				reply, sizeof(reply)),
			"auto host: request answered");
		Check(HasField(reply, "host=127.0.0.1"),
			"auto host resolves to the loopback address for a loopback requester");
		Check(!HasField(reply, "host=0.0.0.0"),
			"auto host never advertises 0.0.0.0");
	}

	void TestMultipleInstancesAnswerBroadcast() {
		TestService first;
		TestService second;
		if (!first.Start("WeatherService", "127.0.0.1", 5001, TEST_PORT, 0, 20) ||
			!second.Start("WeatherService", "127.0.0.1", 5002, TEST_PORT, 0, 20)) {
			Check(false, "multi-instance: two listeners share one discovery port");
			return;
		}
		Check(true, "multi-instance: two listeners share one discovery port");

		UdpSocket client;
		client.OpenClient();
		const Endpoint broadcast = MakeEndpoint("255.255.255.255", TEST_PORT);

		if (!SendRequest(client, broadcast, "WeatherService", 21)) {
			Skip("multi-instance: both instances answer one broadcast",
				"broadcast send failed, no usable network interface?");
			return;
		}

		bool seen5001 = false;
		bool seen5002 = false;
		int responses = 0;
		char reply[MAX_DATAGRAM + 1];

		while (Receive(client, reply, sizeof(reply), SILENCE_TIMEOUT_MS, 0) > 0) {
			++responses;
			const unsigned port = ExtractPort(reply);
			seen5001 = seen5001 || port == 5001;
			seen5002 = seen5002 || port == 5002;
		}

		if (responses == 0) {
			Skip("multi-instance: both instances answer one broadcast",
				"broadcast was not delivered on this machine");
			return;
		}

		Check(seen5001 && seen5002,
			"multi-instance: both instances answer one broadcast");
		Check(responses == 2,
			"multi-instance: exactly one response per instance");
	}

	void TestRestart() {
		const Endpoint server = MakeEndpoint("127.0.0.1", TEST_PORT);
		char reply[MAX_DATAGRAM + 1];

		{
			TestService service;
			if (!service.Start("WeatherService", "127.0.0.1", 5001, TEST_PORT, 0, 0)) {
				Check(false, "restart: listener starts");
				return;
			}

			UdpSocket client;
			client.OpenClient();
			Check(RoundTrip(client, server, "WeatherService", 31,
					reply, sizeof(reply)),
				"restart: answers before Stop");

			service.listener.Stop();
			Check(!service.listener.IsRunning(),
				"restart: not running after Stop");
			Check(service.listener.Start(),
				"restart: same listener starts again");
			Check(RoundTrip(client, server, "WeatherService", 32,
					reply, sizeof(reply)),
				"restart: answers after Stop + Start");
			Check(RoundTrip(client, server, "WeatherService", 31,
					reply, sizeof(reply)),
				"restart: duplicate cache is cleared after Stop");
		}

		// The previous instance is destroyed; a new one must be able to
		// take over the same discovery port.
		TestService replacement;
		if (!replacement.Start("WeatherService", "127.0.0.1", 5003, TEST_PORT, 0, 0)) {
			Check(false, "restart: replacement instance binds the same port");
			return;
		}

		UdpSocket client;
		client.OpenClient();
		Check(RoundTrip(client, server, "WeatherService", 33,
				reply, sizeof(reply)),
			"restart: replacement instance answers");
		Check(HasField(reply, "port=5003"),
			"restart: reply comes from the replacement instance");
	}

	void TestShutdown() {
		const Endpoint server = MakeEndpoint("127.0.0.1", TEST_PORT);
		char reply[MAX_DATAGRAM + 1];

		{
			TestService service;
			if (!service.Start("WeatherService", "127.0.0.1", 5001, TEST_PORT, 0, 0)) {
				Check(false, "shutdown: listener starts");
				return;
			}

			const DWORD begin = GetTickCount();
			service.listener.Stop();
			const DWORD elapsed = GetTickCount() - begin;

			Check(elapsed < 1000, "Stop returns promptly when idle");
			Check(!service.listener.IsRunning(),
				"not running after Stop");

			service.listener.Stop();
			Check(true, "Stop is safe to call twice");
		}

		// Stop must not wait for a pending jitter delay.
		TestService service;
		if (!service.Start("WeatherService", "127.0.0.1", 5001, TEST_PORT, 3000, 3000)) {
			Check(false, "shutdown during jitter: listener starts");
			return;
		}

		UdpSocket client;
		client.OpenClient();
		Check(SendRequest(client, server, "WeatherService", 41),
			"shutdown during jitter: request sent");
		Sleep(200);

		const DWORD begin = GetTickCount();
		service.listener.Stop();
		const DWORD elapsed = GetTickCount() - begin;

		Check(elapsed < 1000,
			"Stop interrupts a pending jitter delay");
		Check(Receive(client, reply, sizeof(reply), SILENCE_TIMEOUT_MS, 0) == 0,
			"no response is sent for a request interrupted by Stop");
	}

}

// Returns the number of failed checks.
int RunServiceIntegrationTests() {
	printf("\n--- Service integration tests (discovery port %u) ---\n",
		static_cast<unsigned>(TEST_PORT));

	WinsockManager winsock;
	if (!winsock.IsInitialized()) {
		printf("[FAIL] WinsockManager initialization\n");
		return 1;
	}

	TestListenerInitializationRules();
	TestRespondsToMatchingName();
	TestIgnoresWrongName();
	TestIgnoresMalformedDatagrams();
	TestDuplicateSuppression();
	TestResolvesAdvertisedHostFromRoute();
	TestMultipleInstancesAnswerBroadcast();
	TestRestart();
	TestShutdown();

	printf(
		"\nService integration tests: %d passed, %d failed, %d skipped\n",
		testsPassed,
		testsFailed,
		testsSkipped);

	return testsFailed;
}
