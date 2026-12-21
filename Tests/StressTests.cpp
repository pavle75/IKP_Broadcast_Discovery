#include "..\Networking\WinsockManager.h"
#include "..\Networking\UdpSocket.h"
#include "..\Discovery\DiscoveryClient.h"
#include "..\Service\ServiceInstance.h"
#include "..\Service\DiscoveryListener.h"
#include "..\Common\Logger.h"

#include <psapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#pragma comment(lib, "Psapi.lib")

namespace {
	bool ParsePositive(const char* text, int maximum, int* value) {
		if (!text || !*text || !value) return false;
		for (const char* p = text; *p; ++p) {
			if (*p < '0' || *p > '9') return false;
		}
		char* end = 0;
		const unsigned long number = strtoul(text, &end, 10);
		if (*end || number == 0 || number > static_cast<unsigned long>(maximum)) return false;
		*value = static_cast<int>(number);
		return true;
	}

	bool WriteSample(FILE* output, int iteration, int code, int count, double elapsedMs) {
		DWORD handles = 0;
		PROCESS_MEMORY_COUNTERS_EX memory = {};
		memory.cb = sizeof(memory);
		FILETIME created, exited, kernel, user;
		if (!GetProcessHandleCount(GetCurrentProcess(), &handles) ||
			!GetProcessMemoryInfo(GetCurrentProcess(),
				reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory)) ||
			!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) {
			printf("Could not sample process resources: %lu\n", GetLastError());
			return false;
		}
		ULARGE_INTEGER kernelTime, userTime;
		kernelTime.LowPart = kernel.dwLowDateTime;
		kernelTime.HighPart = kernel.dwHighDateTime;
		userTime.LowPart = user.dwLowDateTime;
		userTime.HighPart = user.dwHighDateTime;
		const double cpuMs = (kernelTime.QuadPart + userTime.QuadPart) / 10000.0;
		return fprintf(output, "%d,%d,%d,%.3f,%lu,%llu,%llu,%.3f\n",
			iteration, code, count, elapsedMs, handles,
			static_cast<unsigned long long>(memory.PrivateUsage),
			static_cast<unsigned long long>(memory.WorkingSetSize), cpuMs) > 0;
	}

	FILE* OpenResults(const char* path) {
		FILE* file = 0;
		if (fopen_s(&file, path, "w") != 0 || !file) {
			printf("Cannot open results file: %s\n", path);
			return 0;
		}
		if (fprintf(file, "iteration,resultCode,instances,elapsedMs,handles,privateBytes,workingSetBytes,cpuMs\n") < 0) {
			fclose(file);
			return 0;
		}
		return file;
	}
}

int RunClientStress(int argc, char** argv) {
	int rounds = 0, timeoutMs = 0, expected = 0, intervalMs = 0;
	if (argc != 9 || !ParsePositive(argv[3], 100000, &rounds) ||
		!ParsePositive(argv[4], 60000, &timeoutMs) ||
		!ParsePositive(argv[6], 10000, &expected) ||
		(strcmp(argv[7], "0") != 0 && !ParsePositive(argv[7], 60000, &intervalMs)) ||
		(strcmp(argv[5], "first") != 0 && strcmp(argv[5], "random") != 0)) {
		printf("Usage: Tests --stress-client name rounds timeout-ms first|random expected interval-ms csv\n");
		return 1;
	}
	const bool first = strcmp(argv[5], "first") == 0;
	if (first && expected != 1) {
		printf("First-response mode requires expected=1\n");
		return 1;
	}
	FILE* output = OpenResults(argv[8]);
	if (!output) return 1;
	WinsockManager winsock;
	UdpSocket socket;
	if (!winsock.IsInitialized() || !socket.OpenClient()) {
		fclose(output);
		return 1;
	}
	SetQuietMode(true);
	DiscoveryClient client;
	LARGE_INTEGER frequency;
	if (!QueryPerformanceFrequency(&frequency)) {
		printf("QueryPerformanceFrequency failed: %lu\n", GetLastError());
		fclose(output);
		return 1;
	}
	int failures = 0;
	for (int i = 1; i <= rounds; ++i) {
		LARGE_INTEGER start, end;
		if (!QueryPerformanceCounter(&start)) {
			printf("QueryPerformanceCounter failed: %lu\n", GetLastError());
			fclose(output);
			return 1;
		}
		const DiscoveryResult result = client.Discover(&socket, argv[2], timeoutMs,
			first ? SelectionPolicy::FirstResponse : SelectionPolicy::Random, !first);
		if (!QueryPerformanceCounter(&end)) {
			printf("QueryPerformanceCounter failed: %lu\n", GetLastError());
			fclose(output);
			return 1;
		}
		const double elapsed = (end.QuadPart - start.QuadPart) * 1000.0 / frequency.QuadPart;
		if (result.code != DiscoveryResultCode::Success || result.instanceCount != expected ||
			!result.hasSelection) ++failures;
		if (!WriteSample(output, i, static_cast<int>(result.code), result.instanceCount, elapsed)) {
			printf("Failed to write or sample results\n");
			fclose(output);
			return 1;
		}
		if (intervalMs > 0) Sleep(static_cast<DWORD>(intervalMs));
	}
	if (fclose(output) != 0) {
		printf("Failed to close results file\n");
		return 1;
	}
	printf("Client stress: %d requests, %d failed, results: %s\n", rounds, failures, argv[8]);
	return failures ? 1 : 0;
}

int RunRestartStress(int argc, char** argv) {
	int cycles = 0;
	if (argc != 4 || !ParsePositive(argv[2], 100000, &cycles)) {
		printf("Usage: Tests --stress-restarts cycles csv\n");
		return 1;
	}
	FILE* output = OpenResults(argv[3]);
	if (!output) return 1;
	WinsockManager winsock;
	ServiceInstance instance;
	DiscoveryListener listener;
	if (!winsock.IsInitialized() || !instance.Initialize("RestartStress", "127.0.0.1", 5001) ||
		!listener.Initialize(&instance, 19002, 0, 0)) {
		printf("Restart stress initialization failed\n");
		fclose(output);
		return 1;
	}
	for (int i = 0; i < 5; ++i) {
		if (!listener.Start()) {
			printf("Restart warm-up failed\n");
			fclose(output);
			return 1;
		}
		listener.Stop();
	}
	if (!WriteSample(output, 0, 0, 0, 0)) {
		fclose(output);
		return 1;
	}
	for (int i = 1; i <= cycles; ++i) {
		const ULONGLONG start = GetTickCount64();
		if (!listener.Start()) {
			printf("Listener start failed at cycle %d\n", i);
			fclose(output);
			return 1;
		}
		listener.Stop();
		if (listener.IsRunning() || !WriteSample(output, i, 0, 0,
			static_cast<double>(GetTickCount64() - start))) {
			printf("Restart cycle or resource sample failed at cycle %d\n", i);
			fclose(output);
			return 1;
		}
	}
	if (fclose(output) != 0) {
		printf("Failed to close results file\n");
		return 1;
	}
	printf("Restart stress: %d cycles completed, results: %s\n", cycles, argv[3]);
	return 0;
}
