#include "DiscoveryListener.h"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <limits.h>
#include <stdio.h>
#include <string.h>

namespace {

	const unsigned RECEIVE_TIMEOUT_MS = 100;

}

DiscoveryListener::DiscoveryListener()
	: instance_(0),
	discoveryPort_(0),
	minJitterMs_(0),
	maxJitterMs_(50),
	randomState_(0),
	cacheInitialized_(false),
	threadHandle_(0),
	stopEvent_(0),
	initialized_(false),
	running_(false) {
}

DiscoveryListener::~DiscoveryListener() {
	Stop();
}

bool DiscoveryListener::Initialize(
	ServiceInstance* instance,
	unsigned short discoveryPort,
	unsigned minJitterMs,
	unsigned maxJitterMs) {
	if (running_ || instance == 0 || !instance->IsInitialized()) {
		return false;
	}

	if (discoveryPort == 0 ||
		minJitterMs > maxJitterMs) {
		return false;
	}

	instance_ = instance;
	discoveryPort_ = discoveryPort;
	minJitterMs_ = minJitterMs;
	maxJitterMs_ = maxJitterMs;

	randomState_ = GetTickCount();
	if (randomState_ == 0) {
		randomState_ = 0xA341316Cu;
	}

	if (!duplicateRequests_.Initialize(16) ||
		!requestOrder_.Initialize(
			DISCOVERY_CACHE_CAPACITY,
			DISCOVERY_CACHE_KEY_SIZE)) {
		duplicateRequests_.Clear();
		requestOrder_.Clear();
		return false;
	}
	cacheInitialized_ = true;

	initialized_ = true;
	return true;
}

bool DiscoveryListener::Start() {
	if (!initialized_ || running_) {
		return false;
	}

	duplicateRequests_.Clear();
	requestOrder_.Clear();
	if (!duplicateRequests_.Initialize(16) ||
		!requestOrder_.Initialize(
			DISCOVERY_CACHE_CAPACITY,
			DISCOVERY_CACHE_KEY_SIZE)) {
		duplicateRequests_.Clear();
		requestOrder_.Clear();
		cacheInitialized_ = false;
		return false;
	}
	cacheInitialized_ = true;

	if (!socket_.OpenService(discoveryPort_)) {
		return false;
	}

	stopEvent_ = CreateEventA(0, TRUE, FALSE, 0);
	if (stopEvent_ == 0) {
		printf("CreateEvent failed: %lu\n", GetLastError());
		socket_.Close();
		return false;
	}

	threadHandle_ = CreateThread(
		0,
		0,
		&DiscoveryListener::ThreadEntry,
		this,
		0,
		0);

	if (threadHandle_ == 0) {
		printf("CreateThread failed: %lu\n", GetLastError());
		CloseHandle(stopEvent_);
		stopEvent_ = 0;
		socket_.Close();
		return false;
	}

	running_ = true;
	return true;
}

void DiscoveryListener::Stop() {
	if (stopEvent_ != 0) {
		SetEvent(stopEvent_);
	}

	if (threadHandle_ != 0) {
		WaitForSingleObject(threadHandle_, INFINITE);
		CloseHandle(threadHandle_);
		threadHandle_ = 0;
	}

	if (stopEvent_ != 0) {
		CloseHandle(stopEvent_);
		stopEvent_ = 0;
	}

	socket_.Close();
	duplicateRequests_.Clear();
	requestOrder_.Clear();
	cacheInitialized_ = false;
	running_ = false;
}

bool DiscoveryListener::IsRunning() const {
	if (!running_ || threadHandle_ == 0) {
		return false;
	}

	// The worker thread handle is signaled once the thread has exited,
	// so this also turns false if Run() ends on its own.
	return WaitForSingleObject(threadHandle_, 0) == WAIT_TIMEOUT;
}

DWORD WINAPI DiscoveryListener::ThreadEntry(void* parameter) {
	DiscoveryListener* listener =
		static_cast<DiscoveryListener*>(parameter);

	if (listener != 0) {
		listener->Run();
	}

	return 0;
}

void DiscoveryListener::Run() {
	char buffer[MAX_DATAGRAM + 1];
	int consecutiveReceiveErrors = 0;

	while (stopEvent_ != 0) {
		const DWORD stopResult =
			WaitForSingleObject(stopEvent_, 0);

		if (stopResult == WAIT_OBJECT_0) {
			break;
		}

		Endpoint sender;
		const int received = socket_.ReceiveFrom(
			buffer,
			MAX_DATAGRAM + 1,
			&sender,
			RECEIVE_TIMEOUT_MS);

		if (received == 0) {
			continue;
		}

		if (received < 0) {
			const int error = WSAGetLastError();
			if (error == WSAEMSGSIZE) {
				printf("Ignored oversized datagram\n");
				consecutiveReceiveErrors = 0;
				continue;
			}

			++consecutiveReceiveErrors;
			printf("ReceiveFrom failed: %d\n", error);
			Sleep(10);
			if (consecutiveReceiveErrors >= 5) {
				printf("Stopping listener after repeated receive failures\n");
				break;
			}
			continue;
		}

		consecutiveReceiveErrors = 0;

		if (received > MAX_DATAGRAM) {
			printf("Ignored oversized datagram: %d bytes\n", received);
			continue;
		}

		buffer[received] = '\0';

		DiscoverRequest request;
		const ParseStatus parseStatus =
			ParseDiscoverRequest(
				buffer,
				received,
				&request);

		if (parseStatus != ParseStatus::Ok) {
			printf("Ignored invalid discovery request\n");
			continue;
		}

		if (!instance_->Matches(request)) {
			continue;
		}

		if (IsDuplicate(sender, request.requestId)) {
			continue;
		}

		if (!RememberRequest(sender, request.requestId)) {
			continue;
		}

		const unsigned jitterRange =
			maxJitterMs_ - minJitterMs_;

		unsigned jitter = minJitterMs_;
		if (jitterRange > 0) {
			if (jitterRange == UINT_MAX) {
				jitter = NextRandom();
			}
			else {
				jitter += NextRandom() % (jitterRange + 1);
			}
		}

		if (!WaitForJitter(jitter)) {
			break;
		}

		DiscoverResponse response;
		if (!instance_->CreateResponse(
			request,
			&response)) {
			continue;
		}

		if (!instance_->HasAdvertisedHost()) {
			if (!ResolveAdvertisedHost(
					sender,
					response.host,
					sizeof(response.host))) {
				printf("Could not resolve advertised host\n");
				continue;
			}
		}

		char responseBuffer[MAX_DATAGRAM];
		const int responseLength =
			SerializeDiscoverResponse(
				response,
				responseBuffer,
				sizeof(responseBuffer));

		if (responseLength < 0) {
			printf("Could not serialize discovery response\n");
			continue;
		}

		const int sent = socket_.SendTo(
			sender,
			responseBuffer,
			responseLength);

		if (sent < 0) {
			printf("Could not send discovery response\n");
		}
	}
}

bool DiscoveryListener::WaitForJitter(unsigned delayMs) {
	if (stopEvent_ == 0) {
		return false;
	}

	const DWORD result =
		WaitForSingleObject(stopEvent_, delayMs);

	return result != WAIT_OBJECT_0;
}

unsigned DiscoveryListener::NextRandom() {
	unsigned value = randomState_;

	if (value == 0) {
		value = 0xA341316Cu;
	}

	value ^= value << 13;
	value ^= value >> 17;
	value ^= value << 5;

	randomState_ = value;
	return value;
}

bool DiscoveryListener::BuildRequestKey(
	const Endpoint& sender,
	unsigned long requestId,
	char* key,
	int capacity) const {
	if (key == 0 || capacity <= 0) {
		return false;
	}

	const int written = snprintf(
		key,
		capacity,
		"%s:%u:%lu",
		sender.host,
		sender.port,
		requestId);

	return written >= 0 && written < capacity;
}

bool DiscoveryListener::IsDuplicate(
	const Endpoint& sender,
	unsigned long requestId) {
	if (!cacheInitialized_) {
		return false;
	}

	char key[DISCOVERY_CACHE_KEY_SIZE];
	if (!BuildRequestKey(sender, requestId, key, sizeof(key))) {
		return false;
	}

	return duplicateRequests_.Find(key) != 0;
}

bool DiscoveryListener::RememberRequest(
	const Endpoint& sender,
	unsigned long requestId) {
	if (!cacheInitialized_) {
		return false;
	}

	char key[DISCOVERY_CACHE_KEY_SIZE];
	if (!BuildRequestKey(sender, requestId, key, sizeof(key))) {
		return false;
	}

	if (duplicateRequests_.Find(key) != 0) {
		return true;
	}

	if (requestOrder_.IsFull()) {
		char oldest[DISCOVERY_CACHE_KEY_SIZE];
		if (requestOrder_.Pop(oldest)) {
			duplicateRequests_.Remove(oldest);
		}
	}

	if (!duplicateRequests_.Insert(key, reinterpret_cast<void*>(1))) {
		return false;
	}

	if (!requestOrder_.Push(key)) {
		duplicateRequests_.Remove(key);
		return false;
	}

	return true;
}

bool DiscoveryListener::ResolveAdvertisedHost(
	const Endpoint& requester,
	char* host,
	int capacity) {
	if (host == 0 || capacity < 16) {
		return false;
	}

	SOCKET routeSocket =
		socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (routeSocket == INVALID_SOCKET) {
		printf("Host resolution socket failed: %d\n", WSAGetLastError());
		return false;
	}

	sockaddr_in requesterAddress;
	memset(&requesterAddress, 0, sizeof(requesterAddress));
	requesterAddress.sin_family = AF_INET;
	requesterAddress.sin_port = htons(requester.port);

	if (inet_pton(
			AF_INET,
			requester.host,
			&requesterAddress.sin_addr) != 1) {
		closesocket(routeSocket);
		return false;
	}

	if (connect(
			routeSocket,
			reinterpret_cast<const sockaddr*>(&requesterAddress),
			sizeof(requesterAddress)) == SOCKET_ERROR) {
		printf("Host resolution connect failed: %d\n", WSAGetLastError());
		closesocket(routeSocket);
		return false;
	}

	sockaddr_in localAddress;
	int localAddressLength = sizeof(localAddress);
	memset(&localAddress, 0, sizeof(localAddress));

	if (getsockname(
			routeSocket,
			reinterpret_cast<sockaddr*>(&localAddress),
			&localAddressLength) == SOCKET_ERROR) {
		printf("Host resolution getsockname failed: %d\n", WSAGetLastError());
		closesocket(routeSocket);
		return false;
	}

	closesocket(routeSocket);

	const char* result = inet_ntop(
		AF_INET,
		&localAddress.sin_addr,
		host,
		capacity);

	return result != 0 &&
		strcmp(host, "0.0.0.0") != 0;
}