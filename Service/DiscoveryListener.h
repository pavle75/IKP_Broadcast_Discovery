#ifndef SERVICE_DISCOVERYLISTENER_H
#define SERVICE_DISCOVERYLISTENER_H

#define WIN32_LEAN_AND_MEAN

#include "..\Networking\UdpSocket.h"

#include <windows.h>

#include "ServiceInstance.h"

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

	UdpSocket socket_;
	ServiceInstance* instance_;

	unsigned short discoveryPort_;
	unsigned minJitterMs_;
	unsigned maxJitterMs_;
	unsigned randomState_;

	HANDLE threadHandle_;
	HANDLE stopEvent_;

	bool initialized_;
	bool running_;
};

#endif