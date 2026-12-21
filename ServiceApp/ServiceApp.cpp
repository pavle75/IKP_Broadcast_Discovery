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

	bool ParseJitter(const char* text, unsigned* result) {
		if (text == 0 || text[0] == '\0' || result == 0) {
			return false;
		}
		for (const char* p = text; *p != '\0'; ++p) {
			if (*p < '0' || *p > '9') {
				return false;
			}
		}
		char* end = 0;
		const unsigned long value = strtoul(text, &end, 10);
		if (*end != '\0' || value > 60000) {
			return false;
		}
		*result = static_cast<unsigned>(value);
		return true;
	}

	// Console control events arrive on a separate OS thread, so the handler
	// only signals; the main thread does the actual shutdown.
	HANDLE shutdownRequested = 0;
	HANDLE cleanupDone = 0;

	BOOL WINAPI ConsoleHandler(DWORD controlType) {
		switch (controlType) {
		case CTRL_C_EVENT:
		case CTRL_BREAK_EVENT:
			SetEvent(shutdownRequested);
			return TRUE;

		case CTRL_CLOSE_EVENT:
		case CTRL_LOGOFF_EVENT:
		case CTRL_SHUTDOWN_EVENT:
			// Windows terminates the process once the handler returns,
			// so give the main thread a chance to finish cleanup first.
			SetEvent(shutdownRequested);
			WaitForSingleObject(cleanupDone, 5000);
			return TRUE;

		default:
			return FALSE;
		}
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

	unsigned minJitterMs = DEFAULT_MIN_JITTER_MS;
	unsigned maxJitterMs = DEFAULT_MAX_JITTER_MS;
	if ((argc >= 6 && !ParseJitter(argv[5], &minJitterMs)) ||
		(argc >= 7 && !ParseJitter(argv[6], &maxJitterMs))) {
		printf("Invalid jitter: expected a number from 0 to 60000 ms\n");
		return 1;
	}
	if (minJitterMs > maxJitterMs) {
		printf("Invalid jitter range: min must not exceed max\n");
		return 1;
	}

	shutdownRequested = CreateEventA(0, TRUE, FALSE, 0);
	cleanupDone = CreateEventA(0, TRUE, FALSE, 0);
	if (shutdownRequested == 0 || cleanupDone == 0) {
		printf("CreateEvent failed: %lu\n", GetLastError());
		if (shutdownRequested != 0) {
			CloseHandle(shutdownRequested);
			shutdownRequested = 0;
		}
		if (cleanupDone != 0) {
			CloseHandle(cleanupDone);
			cleanupDone = 0;
		}
		return 1;
	}

	if (!SetConsoleCtrlHandler(ConsoleHandler, TRUE)) {
		printf("SetConsoleCtrlHandler failed: %lu\n", GetLastError());
		CloseHandle(shutdownRequested);
		CloseHandle(cleanupDone);
		shutdownRequested = 0;
		cleanupDone = 0;
		return 1;
	}

	WinsockManager winsock;
	if (!winsock.IsInitialized()) {
		SetConsoleCtrlHandler(ConsoleHandler, FALSE);
		CloseHandle(shutdownRequested);
		CloseHandle(cleanupDone);
		shutdownRequested = 0;
		cleanupDone = 0;
		return 1;
	}

	ServiceInstance instance;
	if (!instance.Initialize(
			argv[1],
			advertisedHost,
			servicePort)) {
		SetConsoleCtrlHandler(ConsoleHandler, FALSE);
		CloseHandle(shutdownRequested);
		CloseHandle(cleanupDone);
		shutdownRequested = 0;
		cleanupDone = 0;
		return 1;
	}

	DiscoveryListener listener;
	if (!listener.Initialize(
			&instance,
			discoveryPort,
			minJitterMs,
			maxJitterMs)) {
		SetConsoleCtrlHandler(ConsoleHandler, FALSE);
		CloseHandle(shutdownRequested);
		CloseHandle(cleanupDone);
		shutdownRequested = 0;
		cleanupDone = 0;
		return 1;
	}

	if (!listener.Start()) {
		SetConsoleCtrlHandler(ConsoleHandler, FALSE);
		CloseHandle(shutdownRequested);
		CloseHandle(cleanupDone);
		shutdownRequested = 0;
		cleanupDone = 0;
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

	bool stoppedByUser = false;
	while (listener.IsRunning()) {
		if (WaitForSingleObject(shutdownRequested, 250) == WAIT_OBJECT_0) {
			stoppedByUser = true;
			break;
		}
	}

	if (stoppedByUser) {
		printf("[INFO] Shutdown requested, stopping listener\n");
	}
	else {
		printf("[WARN] Listener thread ended unexpectedly\n");
	}

	listener.Stop();
	printf("[INFO] Service %s stopped\n", argv[1]);

	SetEvent(cleanupDone);
	SetConsoleCtrlHandler(ConsoleHandler, FALSE);
	CloseHandle(shutdownRequested);
	CloseHandle(cleanupDone);
	shutdownRequested = 0;
	cleanupDone = 0;
	return stoppedByUser ? 0 : 1;
}
