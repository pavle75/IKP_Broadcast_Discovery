#define _WIN32_WINNT 0x0600
#include <winsock2.h>
#include <ws2tcpip.h>

#include "..\Networking\WinsockManager.h"
#include "..\Networking\UdpSocket.h"
#include "..\Service\ServiceInstance.h"
#include "..\Service\DiscoveryListener.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

	const unsigned short DEFAULT_DISCOVERY_PORT = 9000;
	const unsigned short DEFAULT_SERVICE_PORT = 5001;
	const unsigned DEFAULT_MIN_JITTER_MS = 0;
	const unsigned DEFAULT_MAX_JITTER_MS = 50;

	unsigned short ParsePort(const char* text) {
		if (text == 0 || text[0] == '\0') {
			return 0;
		}

		char* end = 0;
		const unsigned long value = strtoul(text, &end, 10);
		if (*end != '\0' || value < 1 || value > 65535) {
			return 0;
		}

		return static_cast<unsigned short>(value);
	}

	unsigned ParseUnsigned(const char* text, unsigned fallback) {
		if (text == 0 || text[0] == '\0') {
			return fallback;
		}

		char* end = 0;
		const unsigned long value = strtoul(text, &end, 10);
		if (*end != '\0' || value > 1000) {
			return fallback;
		}

		return static_cast<unsigned>(value);
	}

	void PrintUsage(const char* programName) {
		printf(
			"Usage: %s <serviceName> <servicePort> [advertisedHost] "
			"[discoveryPort] [minJitterMs] [maxJitterMs]\n",
			programName);
	}

}

int main(int argc, char** argv) {
	if (argc < 3) {
		PrintUsage(argv[0]);
		return 1;
	}

	const unsigned short servicePort = ParsePort(argv[2]);
	if (servicePort == 0) {
		printf("Invalid service port: %s\n", argv[2]);
		return 1;
	}

	const char* advertisedHost =
		(argc >= 4 && argv[3][0] != '\0') ? argv[3] : "";

	const unsigned short discoveryPort =
		argc >= 5 ? ParsePort(argv[4]) : DEFAULT_DISCOVERY_PORT;
	if (discoveryPort == 0) {
		printf("Invalid discovery port: %s\n", argv[4]);
		return 1;
	}

	const unsigned minJitterMs =
		argc >= 6 ? ParseUnsigned(argv[5], DEFAULT_MIN_JITTER_MS)
				  : DEFAULT_MIN_JITTER_MS;
	const unsigned maxJitterMs =
		argc >= 7 ? ParseUnsigned(argv[6], DEFAULT_MAX_JITTER_MS)
				  : DEFAULT_MAX_JITTER_MS;
	if (minJitterMs > maxJitterMs) {
		printf("Invalid jitter range: min must not exceed max\n");
		return 1;
	}

	WinsockManager winsock;
	if (!winsock.IsInitialized()) {
		return 1;
	}

	ServiceInstance instance;
	if (!instance.Initialize(
			argv[1],
			advertisedHost,
			servicePort)) {
		return 1;
	}

	DiscoveryListener listener;
	if (!listener.Initialize(
			&instance,
			discoveryPort,
			minJitterMs,
			maxJitterMs)) {
		return 1;
	}

	if (!listener.Start()) {
		return 1;
	}

	printf(
		"[INFO] Service %s listening for discovery on UDP port %u\n",
		argv[1],
		discoveryPort);
	printf(
		"[INFO] Advertising service port %u (host: %s)\n",
		servicePort,
		advertisedHost[0] == '\0'
			? "local IPv4 resolved from requester"
			: advertisedHost);
	printf("[INFO] Press Ctrl+C to stop\n");

	while (listener.IsRunning()) {
		Sleep(250);
	}

	listener.Stop();
	return 0;
}
