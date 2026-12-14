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

}

int main() {
	testsFailed += RunProtocolTests();

	TestCircularBuffer();
	TestHashMap();
	TestServiceInstance();
	TestUdpSocket();

	printf(
		"\nUnit tests complete: %d passed, %d failed\n",
		testsPassed,
		testsFailed);

	testsFailed += RunServiceIntegrationTests();

	printf(
		"\nTests complete: %d passed, %d failed\n",
		testsPassed,
		testsFailed);

	return testsFailed == 0 ? 0 : 1;
}
