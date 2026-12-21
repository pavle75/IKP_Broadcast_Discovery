#define _WIN32_WINNT 0x0600
#include <winsock2.h>
#include <ws2tcpip.h>

#pragma comment(lib, "ws2_32.lib")  
#include "UdpSocket.h"

#include <stdio.h>
#include <string.h>

namespace {

	const int RECEIVE_BUFFER_SIZE = 256 * 1024;

	bool SetSocketOption(
		SOCKET socket,
		int level,
		int option,
		const void* value,
		int valueSize) {
		const int result = setsockopt(
			socket,
			level,
			option,
			reinterpret_cast<const char*>(value),
			valueSize);

		if (result == SOCKET_ERROR) {
			printf("setsockopt failed: %d\n", WSAGetLastError());
			return false;
		}

		return true;
	}

	bool ConvertEndpointToAddress(
		const Endpoint& endpoint,
		sockaddr_in* address) {
		if (address == 0) {
			return false;
		}

		memset(address, 0, sizeof(sockaddr_in));
		address->sin_family = AF_INET;
		address->sin_port = htons(endpoint.port);

		const int result = inet_pton(
			AF_INET,
			endpoint.host,
			&address->sin_addr);

		if (result != 1) {
			printf("Invalid IPv4 endpoint: %s\n", endpoint.host);
			return false;
		}

		return true;
	}

	bool ConvertAddressToEndpoint(
		const sockaddr_in& address,
		Endpoint* endpoint) {
		if (endpoint == 0) {
			return false;
		}

		const char* result = inet_ntop(
			AF_INET,
			&address.sin_addr,
			endpoint->host,
			sizeof(endpoint->host));

		if (result == 0) {
			printf("inet_ntop failed: %d\n", WSAGetLastError());
			return false;
		}

		endpoint->port = ntohs(address.sin_port);
		return true;
	}

}

UdpSocket::UdpSocket()
	: socket_(INVALID_SOCKET),
	open_(false) {
}

UdpSocket::~UdpSocket() {
	Close();
}

bool UdpSocket::OpenClient() {
	Close();

	socket_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (socket_ == INVALID_SOCKET) {
		printf("socket failed: %d\n", WSAGetLastError());
		return false;
	}

	const BOOL broadcastEnabled = TRUE;
	if (!SetSocketOption(
		socket_,
		SOL_SOCKET,
		SO_BROADCAST,
		&broadcastEnabled,
		sizeof(broadcastEnabled))) {
		Close();
		return false;
	}

	if (!SetSocketOption(
		socket_,
		SOL_SOCKET,
		SO_RCVBUF,
		&RECEIVE_BUFFER_SIZE,
		sizeof(RECEIVE_BUFFER_SIZE))) {
		Close();
		return false;
	}

	sockaddr_in localAddress;
	memset(&localAddress, 0, sizeof(localAddress));
	localAddress.sin_family = AF_INET;
	localAddress.sin_addr.s_addr = htonl(INADDR_ANY);
	localAddress.sin_port = htons(0);

	const int result = bind(
		socket_,
		reinterpret_cast<const sockaddr*>(&localAddress),
		sizeof(localAddress));

	if (result == SOCKET_ERROR) {
		printf("Client bind failed: %d\n", WSAGetLastError());
		Close();
		return false;
	}

	open_ = true;
	return true;
}

bool UdpSocket::OpenService(unsigned short port) {
	Close();

	socket_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (socket_ == INVALID_SOCKET) {
		printf("socket failed: %d\n", WSAGetLastError());
		return false;
	}

	const BOOL reuseEnabled = TRUE;
	if (!SetSocketOption(
		socket_,
		SOL_SOCKET,
		SO_REUSEADDR,
		&reuseEnabled,
		sizeof(reuseEnabled))) {
		Close();
		return false;
	}

	sockaddr_in localAddress;
	memset(&localAddress, 0, sizeof(localAddress));
	localAddress.sin_family = AF_INET;
	localAddress.sin_addr.s_addr = htonl(INADDR_ANY);
	localAddress.sin_port = htons(port);

	const int result = bind(
		socket_,
		reinterpret_cast<const sockaddr*>(&localAddress),
		sizeof(localAddress));

	if (result == SOCKET_ERROR) {
		printf("Service bind failed: %d\n", WSAGetLastError());
		Close();
		return false;
	}

	open_ = true;
	return true;
}

void UdpSocket::Close() {
	if (socket_ != INVALID_SOCKET) {
		closesocket(socket_);
		socket_ = INVALID_SOCKET;
	}

	open_ = false;
}

int UdpSocket::SendTo(
	const Endpoint& endpoint,
	const char* data,
	int length) {
	if (!open_ || socket_ == INVALID_SOCKET ||
		data == 0 || length < 0) {
		return -1;
	}

	sockaddr_in address;
	if (!ConvertEndpointToAddress(endpoint, &address)) {
		return -1;
	}

	const int result = sendto(
		socket_,
		data,
		length,
		0,
		reinterpret_cast<const sockaddr*>(&address),
		sizeof(address));

	if (result == SOCKET_ERROR) {
		printf("sendto failed: %d\n", WSAGetLastError());
		return -1;
	}

	return result;
}

int UdpSocket::ReceiveFrom(
	char* buffer,
	int capacity,
	Endpoint* from,
	unsigned timeoutMs) {
	if (!open_ || socket_ == INVALID_SOCKET ||
		buffer == 0 || capacity <= 0 || from == 0) {
		return -1;
	}

	const ULONGLONG deadline = GetTickCount64() + timeoutMs;
	bool firstPoll = true;
	for (;;) {
		const ULONGLONG now = GetTickCount64();
		if (!firstPoll && now >= deadline) {
			return 0;
		}
		firstPoll = false;
		const unsigned remaining = now < deadline
			? static_cast<unsigned>(deadline - now) : 0;

		fd_set readSet;
		FD_ZERO(&readSet);
		FD_SET(socket_, &readSet);
		timeval timeout;
		timeout.tv_sec = static_cast<long>(remaining / 1000);
		timeout.tv_usec = static_cast<long>((remaining % 1000) * 1000);

		const int selectResult = select(0, &readSet, 0, 0, &timeout);
		if (selectResult == 0) {
			return 0;
		}
		if (selectResult == SOCKET_ERROR) {
			printf("select failed: %d\n", WSAGetLastError());
			return -1;
		}

		sockaddr_in sourceAddress;
		int sourceLength = sizeof(sourceAddress);
		const int received = recvfrom(
			socket_, buffer, capacity, 0,
			reinterpret_cast<sockaddr*>(&sourceAddress), &sourceLength);
		if (received == SOCKET_ERROR) {
			const int error = WSAGetLastError();
			if (error == WSAEMSGSIZE) {
				printf("Ignored oversized UDP datagram\n");
				continue;
			}
			printf("recvfrom failed: %d\n", error);
			return -1;
		}
		if (received == 0) {
			continue;
		}
		if (!ConvertAddressToEndpoint(sourceAddress, from)) {
			return -1;
		}
		return received;
	}
}