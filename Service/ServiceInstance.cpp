#define _WIN32_WINNT 0x0600
#include <winsock2.h>
#include <ws2tcpip.h>

#pragma comment(lib, "ws2_32.lib")  

#include "ServiceInstance.h"

#include <winsock2.h>

#include <stdio.h>
#include <string.h>

namespace {

	bool CopyText(
		const char* source,
		char* destination,
		int destinationCapacity) {
		if (source == 0 || destination == 0 || destinationCapacity <= 0) {
			return false;
		}

		const size_t length = strlen(source);
		if (length >= static_cast<size_t>(destinationCapacity)) {
			return false;
		}

		memcpy(destination, source, length);
		destination[length] = '\0';
		return true;
	}

	bool IsValidIpv4Address(const char* host) {
		if (host == 0) {
			return false;
		}

		in_addr address;
		const int result = inet_pton(AF_INET, host, &address);
		return result == 1;
	}

}

ServiceInstance::ServiceInstance()
	: servicePort_(0),
	initialized_(false) {
	serviceName_[0] = '\0';
	advertisedHost_[0] = '\0';
}

bool ServiceInstance::Initialize(
	const char* serviceName,
	const char* advertisedHost,
	unsigned short servicePort) {
	initialized_ = false;
	serviceName_[0] = '\0';
	advertisedHost_[0] = '\0';
	servicePort_ = 0;

	if (advertisedHost == 0) {
		advertisedHost = "";
	}

	if (!IsValidServiceName(serviceName)) {
		printf("Invalid service name\n");
		return false;
	}

	if (advertisedHost[0] != '\0' &&
		!IsValidIpv4Address(advertisedHost)) {
		printf("Invalid advertised IPv4 host\n");
		return false;
	}

	if (strcmp(advertisedHost, "0.0.0.0") == 0) {
		printf("Advertised host cannot be 0.0.0.0\n");
		return false;
	}

	if (servicePort == 0) {
		printf("Service port must be greater than zero\n");
		return false;
	}

	if (!CopyText(
		serviceName,
		serviceName_,
		MAX_SERVICE_NAME + 1)) {
		return false;
	}

	if (!CopyText(
		advertisedHost,
		advertisedHost_,
		static_cast<int>(sizeof(advertisedHost_)))) {
		return false;
	}

	servicePort_ = servicePort;
	initialized_ = true;
	return true;
}

bool ServiceInstance::Matches(
	const DiscoverRequest& request) const {
	if (!initialized_) {
		return false;
	}

	return strcmp(serviceName_, request.service) == 0;
}

bool ServiceInstance::CreateResponse(
	const DiscoverRequest& request,
	DiscoverResponse* response) const {
	if (!initialized_ || response == 0 || !Matches(request)) {
		return false;
	}

	memset(response, 0, sizeof(DiscoverResponse));

	if (!CopyText(
		serviceName_,
		response->service,
		MAX_SERVICE_NAME + 1)) {
		return false;
	}

	if (!CopyText(
		advertisedHost_,
		response->host,
		static_cast<int>(sizeof(response->host)))) {
		return false;
	}

	response->port = servicePort_;
	response->requestId = request.requestId;
	return true;
}

const char* ServiceInstance::GetServiceName() const {
	return serviceName_;
}

const char* ServiceInstance::GetAdvertisedHost() const {
	return advertisedHost_;
}

bool ServiceInstance::HasAdvertisedHost() const {
	return initialized_ && advertisedHost_[0] != '\0';
}

unsigned short ServiceInstance::GetServicePort() const {
	return servicePort_;
}

bool ServiceInstance::IsInitialized() const {
	return initialized_;
}