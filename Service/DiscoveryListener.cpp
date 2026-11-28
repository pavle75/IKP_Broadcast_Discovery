#include "DiscoveryListener.h"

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

	initialized_ = true;
	return true;
}

bool DiscoveryListener::Start() {
	if (!initialized_ || running_) {
		return false;
	}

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
	running_ = false;
}

bool DiscoveryListener::IsRunning() const {
	return running_;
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
			printf("ReceiveFrom failed\n");
			continue;
		}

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

		const unsigned jitterRange =
			maxJitterMs_ - minJitterMs_;

		unsigned jitter = minJitterMs_;
		if (jitterRange > 0) {
			jitter += NextRandom() % (jitterRange + 1);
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