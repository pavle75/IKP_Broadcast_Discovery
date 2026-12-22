#include "..\DataStructures\CircularBuffer.h"
#include "..\DataStructures\HashMap.h"
#include "..\Networking\WinsockManager.h"
#include "..\Networking\UdpSocket.h"
#include "..\Service\ServiceInstance.h"

#include <stdio.h>
#include <string.h>

// Defined in ServiceIntegrationTests.cpp; returns the number of failed checks.
int RunServiceIntegrationTests();
int RunProtocolTests();
int RunClientTests();
int RunClientStress(int argc, char** argv);
int RunRestartStress(int argc, char** argv);

namespace {

	int testsPassed = 0;
	int testsFailed = 0;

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

	void TestCircularBuffer() {
		CircularBuffer buffer;
		Check(buffer.Initialize(2, sizeof(int)),
			  "CircularBuffer initialize");

		int value = 10;
		Check(buffer.Push(&value), "CircularBuffer push first");
		value = 20;
		Check(buffer.Push(&value), "CircularBuffer push second");
		Check(buffer.IsFull() && buffer.Size() == 2,
			  "CircularBuffer full state");

		value = 30;
		Check(buffer.Push(&value), "CircularBuffer overwrite oldest");

		int read = 0;
		Check(buffer.Pop(&read) && read == 20,
			  "CircularBuffer pops oldest retained value");
		Check(buffer.Pop(&read) && read == 30,
			  "CircularBuffer wraparound pop");
		Check(buffer.IsEmpty(), "CircularBuffer empty state");
		buffer.Clear();
	}

	void TestHashMap() {
		HashMap map;
		Check(map.Initialize(2), "HashMap initialize");

		int first = 1;
		int second = 2;
		Check(map.Insert("host:1:10", &first),
			  "HashMap insert first");
		Check(map.Insert("host:2:20", &second),
			  "HashMap insert second");
		Check(map.Find("host:1:10") == &first,
			  "HashMap find");
		Check(map.Find("missing") == 0,
			  "HashMap missing key");
		Check(map.Remove("host:1:10"),
			  "HashMap remove");
		Check(map.Find("host:1:10") == 0,
			  "HashMap removed key");
		Check(map.Size() == 1,
			  "HashMap size");
		map.Clear();

		Check(map.Initialize(16), "HashMap initialize for collisions");
		Check(map.Insert("a", &first) && map.Insert("q", &second) &&
			map.Find("a") == &first && map.Find("q") == &second,
			"HashMap retains colliding keys");
		Check(map.Insert("a", &second) && map.Size() == 2 &&
			map.Find("a") == &second, "HashMap replaces duplicate key");
		char key[16];
		for (int i = 0; i < 20; ++i) {
			snprintf(key, sizeof(key), "key%d", i);
			Check(map.Insert(key, &first), "HashMap insert for rehash");
		}
		Check(map.BucketCount() > 16 && map.Find("q") == &second &&
			map.Find("key19") == &first, "HashMap rehash retains entries");
		map.Clear();
		Check(map.Size() == 0 && map.Find("q") == 0, "HashMap clear");
	}

	void TestServiceInstance() {
		ServiceInstance instance;
		Check(instance.Initialize("WeatherService", "127.0.0.1", 5001),
			  "ServiceInstance initialize");
		Check(instance.IsInitialized(),
			  "ServiceInstance initialized state");
		Check(instance.GetServicePort() == 5001,
			  "ServiceInstance service port");

		DiscoverRequest request;
		memset(&request, 0, sizeof(request));
		strcpy_s(request.service, "WeatherService");
		request.requestId = 42;
		Check(instance.Matches(request),
			  "ServiceInstance matching name");

		strcpy_s(request.service, "OtherService");
		Check(!instance.Matches(request),
			  "ServiceInstance mismatching name");

		Check(!instance.Initialize("bad name", "127.0.0.1", 5001),
			  "ServiceInstance rejects invalid name");
	}

	void TestUdpSocket() {
		WinsockManager winsock;
		Check(winsock.IsInitialized(),
			  "WinsockManager initialization");

		UdpSocket socket;
		Check(socket.OpenClient(),
			  "UdpSocket open client");
		socket.Close();
	}

	void TestUdpInvalidDatagrams() {
		WinsockManager winsock;
		UdpSocket receiver;
		UdpSocket sender;
		if (!winsock.IsInitialized() || !receiver.OpenService(19001) ||
			!sender.OpenClient()) {
			Check(false, "UDP invalid datagram test setup");
			return;
		}
		Endpoint destination = {};
		strcpy_s(destination.host, "127.0.0.1");
		destination.port = 19001;
		char oversized[600] = {};
		Check(sender.SendTo(destination, oversized, sizeof(oversized)) ==
			sizeof(oversized), "UDP sends oversized datagram");
		Check(sender.SendTo(destination, "", 0) == 0, "UDP sends empty datagram");
		Check(sender.SendTo(destination, "valid", 5) == 5, "UDP sends valid datagram");
		char received[512];
		Endpoint from = {};
		const int length = receiver.ReceiveFrom(received, sizeof(received), &from, 1000);
		Check(length == 5 && memcmp(received, "valid", 5) == 0,
			"UDP ignores oversized and empty datagrams before valid data");
	}

}

int main(int argc, char** argv) {
	if (argc > 1) {
		if (strcmp(argv[1], "--stress-client") == 0) return RunClientStress(argc, argv);
		if (strcmp(argv[1], "--stress-restarts") == 0) return RunRestartStress(argc, argv);
		printf("Unknown test option: %s\n", argv[1]);
		return 1;
	}
	testsFailed += RunProtocolTests();
	testsFailed += RunClientTests();

	printf("\n--- Core unit checks ---\n");
	TestCircularBuffer();
	TestHashMap();
	TestServiceInstance();
	TestUdpSocket();
	TestUdpInvalidDatagrams();

	printf(
		"\nCore unit checks: %d passed; accumulated failures: %d\n",
		testsPassed,
		testsFailed);

	testsFailed += RunServiceIntegrationTests();

	printf(
		"\nTest suite complete: %d failed\n",
		testsFailed);

	return testsFailed == 0 ? 0 : 1;
}
