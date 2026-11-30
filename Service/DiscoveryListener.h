#ifndef SERVICE_DISCOVERYLISTENER_H
#define SERVICE_DISCOVERYLISTENER_H

#define WIN32_LEAN_AND_MEAN

#include "..\DataStructures\CircularBuffer.h"
#include "..\DataStructures\HashMap.h"
#include "..\Networking\UdpSocket.h"

#include <windows.h>

#include "ServiceInstance.h"

const int DISCOVERY_CACHE_CAPACITY = 256;
const int DISCOVERY_CACHE_KEY_SIZE = 96;

struct DiscoveryCacheKey {
	char value[DISCOVERY_CACHE_KEY_SIZE];
};

class DiscoveryListener {
public:
	DiscoveryListener();
	~DiscoveryListener();

	bool Initialize(
		ServiceInstance* instance,
		unsigned short discoveryPort,
		unsigned minJitterMs,
		unsigned maxJitterMs);

	bool Start();
	void Stop();

	bool IsRunning() const;

	DiscoveryListener(const DiscoveryListener&) = delete;
	DiscoveryListener& operator=(const DiscoveryListener&) = delete;

private:
	static DWORD WINAPI ThreadEntry(void* parameter);

	void Run();
	bool WaitForJitter(unsigned delayMs);
	unsigned NextRandom();

	bool IsDuplicate(
		const Endpoint& sender,
		unsigned long requestId);

	bool RememberRequest(
		const Endpoint& sender,
		unsigned long requestId);

	bool BuildRequestKey(
		const Endpoint& sender,
		unsigned long requestId,
		char* key,
		int capacity) const;

	static bool ResolveAdvertisedHost(
		const Endpoint& requester,
		char* host,
		int capacity);

	UdpSocket socket_;
	ServiceInstance* instance_;

	unsigned short discoveryPort_;
	unsigned minJitterMs_;
	unsigned maxJitterMs_;
	unsigned randomState_;

	HashMap duplicateRequests_;
	CircularBuffer requestOrder_;
	bool cacheInitialized_;

	HANDLE threadHandle_;
	HANDLE stopEvent_;

	bool initialized_;
	bool running_;
};

#endif